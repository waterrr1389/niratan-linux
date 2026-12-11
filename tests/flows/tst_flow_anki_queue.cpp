// SPDX-License-Identifier: GPL-3.0-or-later
//
// Flow 2, offline: mine from the reader popup while AnkiConnect is down, then
// send the queued card when Anki is back and the application becomes active.
//
// Follows Hoshi Reader 3faf24c: Core/Anki/AnkiManager.swift
// (addNoteAnkiConnect queueing and its ping, pingAnkiConnect,
// sendQueuedNotes, send(_:), checkDuplicates), Core/Anki/AnkiQueue.swift
// (AnkiQueue.shared) and App/HoshiReader.swift (the scenePhase .active ping),
// with Niratan's handleAppBecameActive as the trigger. The reader, popup and
// bridge are driven as tst_flow_reader_mining.cpp drives them; main's start of
// the queue owner is mirrored by calling AnkiQueueBackend::start.

#include "viewmodels/anki/anki_queue_backend.h"
#include "viewmodels/anki/mining_view_model.h"
#include "viewmodels/dictionary/dictionary_popup_model.h"
#include "viewmodels/reader/reader_view_model.h"

#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QtGui/qpa/qwindowsysteminterface.h>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <exception>
#include <filesystem>
#include <memory>
#include <string>

#include "anki_stub.h"
#include "data_root.h"
#include "epub_fixture.h"
#include "yomitan_fixture.h"

#include "services/anki/anki_config.h"
#include "services/anki/duplicate_lookup.h"
#include "services/anki/note_queue.h"
#include "services/books/book_storage.h"
#include "services/dictionary/dictionary_store.h"
#include "services/profiles/profile_repository.h"
#include "services/storage/app_paths.h"

using niratan::anki::AnkiConfigStore;
using niratan::books::BookStorage;
using niratan::dictionary::DictionaryStore;
using niratan::profiles::ProfileRepository;
using niratan::test::AnkiStub;
using niratan::test::minimal_index;
using niratan::test::write_stored_zip;
using niratan::viewmodels::AnkiQueueBackend;
using niratan::viewmodels::DictionaryPopupModel;
using niratan::viewmodels::MiningViewModel;
using niratan::viewmodels::ReaderViewModel;

namespace {

const QString kTitle = QStringLiteral("読書の本");
const QString kSentence = QStringLiteral("今日は学校に行きます。");
const QString kWord = QStringLiteral("学校");
const QString kDictionaryTitle = QStringLiteral("Probe");
const QString kWaiting = QStringLiteral("Waiting to send to Anki.");
const QByteArray kCover = QByteArray("cover\0bytes", 11);
const QByteArray kAudio = QByteArray("ID3-audio-bytes");

QString sha1(const QByteArray& bytes) {
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex());
}

QString revision(const ReaderViewModel& reader) {
    return QUrlQuery(QUrl(reader.chapter_url())).queryItemValue(QStringLiteral("v"));
}

void send(ReaderViewModel& reader, const QString& name, const QJsonObject& data) {
    reader.message(name, QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
}

bool install_dictionary(const std::filesystem::path& data_root) {
    const auto zip = data_root / "queue_dictionary.zip";
    try {
        write_stored_zip(zip,
                         {{"index.json", minimal_index(kDictionaryTitle)},
                          {"term_bank_1.json",
                           QByteArrayLiteral(R"([["学校","がっこう","","",0,["school"],1,""]])")}});
    } catch (const std::exception&) {
        return false;
    }
    const auto imported = DictionaryStore(niratan::storage::dictionaries_root()).import_zip(zip);
    if (!imported.ok) {
        qWarning("dictionary import failed: %s", imported.error.c_str());
    }
    return imported.ok;
}

bool install_cover(const QString& data_root, const QString& folder) {
    const BookStorage storage(data_root.toStdString());
    const auto directory = storage.book_directory(folder.toStdString());
    if (!directory) {
        return false;
    }
    QFile cover(QString::fromStdString((*directory / "cover.png").string()));
    if (!cover.open(QIODevice::WriteOnly) || cover.write(kCover) != kCover.size()) {
        return false;
    }
    cover.close();
    auto metadata = storage.load_metadata(folder.toStdString());
    if (!metadata) {
        return false;
    }
    metadata->cover = "Books/" + folder.toStdString() + "/cover.png";
    return storage.save_metadata(*metadata);
}

QString evaluate(QWebEnginePage& page, const QString& script) {
    QString result;
    bool finished = false;
    QEventLoop loop;
    page.runJavaScript(script, [&](const QVariant& value) {
        result = value.toString();
        finished = true;
        loop.quit();
    });
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    return finished ? result : QString();
}

QByteArray read_file(const std::filesystem::path& path) {
    QFile file(QString::fromStdString(path.string()));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

// A web audio host: every GET answers the same bytes.
struct AudioServer {
    QTcpServer server;

    AudioServer() {
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
            while (server.hasPendingConnections()) {
                auto* socket = server.nextPendingConnection();
                QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket] {
                    if (!socket->readAll().contains("\r\n\r\n")) {
                        return;
                    }
                    socket->write(
                        "HTTP/1.1 200 OK\r\nContent-Type: audio/mpeg\r\nContent-Length: " +
                        QByteArray::number(kAudio.size()) + "\r\nConnection: close\r\n\r\n" +
                        kAudio);
                    socket->disconnectFromHost();
                });
            }
        });
        server.listen(QHostAddress::LocalHost, 0);
    }

    QString url() const {
        return QStringLiteral("http://127.0.0.1:%1/word.mp3").arg(server.serverPort());
    }
};

}  // namespace

class MiningBridgeProbe : public QObject {
    Q_OBJECT

   public slots:
    void mineEntry(int id, const QVariant& data) { emit mineReceived(id, data); }
    void duplicateCheck(int id, const QVariant& word) { emit duplicateReceived(id, word); }
    void openAnkiNote(const QVariant& ids) { emit openReceived(ids); }
    void miningFeedback(const QVariant& data) { emit feedbackReceived(data); }

   signals:
    void mineReceived(int id, const QVariant& data);
    void duplicateReceived(int id, const QVariant& word);
    void openReceived(const QVariant& ids);
    void feedbackReceived(const QVariant& data);
    void replyReady(int id, const QVariant& payload);
};

class FlowAnkiQueueTest : public QObject {
    Q_OBJECT

   private slots:
    void mine_offline_then_send_when_anki_is_back();
};

// B8: the queued card, its media and its send. B9: the second offline mine
// is a queue duplicate. B4: the application becoming active pings.
void FlowAnkiQueueTest::mine_offline_then_send_when_anki_is_back() {
    const std::filesystem::path data_root = niratan::storage::data_root();
    QVERIFY(!data_root.empty());
    QVERIFY(QDir().mkpath(QString::fromStdString(data_root.string())));
    QVERIFY(install_dictionary(data_root));
    const auto epub = data_root / "queue.epub";
    QVERIFY(niratan::test::write_epub(epub, kTitle.toStdString(), kSentence.toStdString(),
                                      "二章目です。"));

    AnkiStub anki;
    QVERIFY(anki.server.isListening());
    anki.responses["version"] = {{"result", 6}};
    anki.responses["multi"] = {
        {"result",
         QJsonArray{QJsonObject{{"result", QJsonValue::Null}, {"error", QJsonValue::Null}},
                    QJsonObject{{"result", QJsonValue::Null}, {"error", QJsonValue::Null}},
                    QJsonObject{{"result", 1234}, {"error", QJsonValue::Null}}}}};
    const quint16 port = anki.server.serverPort();
    AudioServer audio;
    QVERIFY(audio.server.isListening());

    ProfileRepository profiles{data_root};
    {
        AnkiConfigStore store{data_root, profiles};
        auto& settings = store.settings();
        settings.transport->url = anki.url();
        settings.selected_deck = "Mining";
        settings.selected_note_type = "Lapis";
        settings.available_decks = {"Mining"};
        settings.available_note_types = {{"Lapis", {"Front", "Glossary", "Audio", "Picture"}}};
        settings.field_mappings = {{"Front", "{expression}"},
                                   {"Glossary", "{glossary-first}"},
                                   {"Audio", "{audio}"},
                                   {"Picture", "{book-cover}"}};
        settings.tags = "queued 読書";
        QVERIFY(store.save().ok);
    }

    // main: the queue owner lives for the whole run and starts with it.
    const auto owner = AnkiQueueBackend::shared();
    QVERIFY(owner);
    owner->start();

    // Anki is down: the stub's port refuses connections.
    anki.server.close();

    ReaderViewModel* reader = ReaderViewModel::instance(0);
    const QUrl source = QUrl::fromLocalFile(QString::fromStdString(epub.string()));
    QVERIFY(reader->importAndOpen(source));
    const QString folder = reader->book_folder();
    QVERIFY(!folder.isEmpty());
    reader->closeBook();
    QVERIFY(install_cover(QString::fromStdString(data_root.string()), folder));
    QVERIFY(reader->openBook(folder));
    reader->setReaderActive(true);
    send(*reader, QStringLiteral("restoreCompleted"), {{"token", revision(*reader)}});
    QVERIFY(!reader->restoring());
    const QString cover_path = reader->cover_path();
    QVERIFY(QFile::exists(cover_path));

    MiningViewModel mining;
    DictionaryPopupModel popup;
    MiningBridgeProbe probe;
    mining.setContext(kSentence, reader->document_title(), reader->cover_url(), cover_path);
    popup.lookup(kWord);
    QVERIFY(popup.has_results());

    QWebEnginePage page;
    QWebChannel channel(&page);
    channel.registerObject(QStringLiteral("dictionaryBridge"), &probe);
    page.setWebChannel(&channel);
    connect(&probe, &MiningBridgeProbe::mineReceived, &mining,
            [&mining](int id, const QVariant& data) { mining.mineEntry(id, data); });
    connect(&probe, &MiningBridgeProbe::duplicateReceived, &mining,
            [&mining](int id, const QVariant& word) { mining.duplicateCheck(id, word); });
    connect(&probe, &MiningBridgeProbe::feedbackReceived, &mining,
            [&mining](const QVariant& data) { mining.miningFeedback(data); });
    connect(&mining, &MiningViewModel::replyReady, &probe, &MiningBridgeProbe::replyReady);
    QList<QVariantMap> results;
    connect(&mining, &MiningViewModel::replyReady, this, [&results](int, const QVariant& payload) {
        const auto map = payload.toMap();
        if (map.contains(QStringLiteral("status"))) {
            results.append(map);
        }
    });
    QSignalSpy posted(&probe, &MiningBridgeProbe::mineReceived);
    QSignalSpy duplicates(&probe, &MiningBridgeProbe::duplicateReceived);

    QSignalSpy loaded(&page, &QWebEnginePage::loadFinished);
    page.setHtml(popup.html());
    QVERIFY(loaded.wait(15000));
    QVERIFY(loaded.last().at(0).toBool());
    const auto options = QString::fromUtf8(
        QJsonDocument::fromVariant(mining.popupMiningOptions()).toJson(QJsonDocument::Compact));
    evaluate(page,
             QStringLiteral("window.hoshiMiningRequestBase = 0; window.hoshiMiningOptions = ") +
                 options + QStringLiteral(";\n") + popup.bridge_script());
    QElapsedTimer timer;
    timer.start();
    while (evaluate(page, QStringLiteral("typeof window.webkit?.messageHandlers?.mineEntry")) !=
               QStringLiteral("object") &&
           timer.elapsed() < 10000) {
        QTest::qWait(50);
    }
    QTRY_COMPARE_WITH_TIMEOUT(duplicates.size(), 1, 5000);
    // The word audio a configured audio source would have found.
    evaluate(page, QStringLiteral("audioUrls[0] = '%1'; 'set';").arg(audio.url()));

    // Mine 1, offline: queued, answered without a note ID.
    QCOMPARE(evaluate(page, QStringLiteral("mineEntryAtIndex(0); 'sent';")),
             QStringLiteral("sent"));
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), 1, 10000);
    QCOMPARE(results.first(),
             (QVariantMap{{"status", QStringLiteral("added")}, {"message", kWaiting}}));
    QCOMPARE(posted.size(), 1);
    const QVariantMap content = posted.first().at(1).toMap();
    const QString glossary_first = content.value(QStringLiteral("glossaryFirst")).toString();
    QVERIFY(glossary_first.contains(QStringLiteral("school")));

    const auto queue_file = niratan::anki::note_queue_path(data_root);
    const QJsonArray stored = QJsonDocument::fromJson(read_file(queue_file)).array();
    QCOMPARE(stored.size(), 1);
    const QString audio_name = QStringLiteral("hoshi_audio_%1.mp3").arg(sha1(kAudio));
    const QString cover_name = QStringLiteral("hoshi_cover_%1.png").arg(sha1(kCover));
    const auto media_dir = niratan::anki::queue_media_directory(data_root);
    QCOMPARE(read_file(media_dir / audio_name.toStdString()), kAudio);
    QCOMPARE(read_file(media_dir / cover_name.toStdString()), kCover);
    QVERIFY(QFile::remove(cover_path));

    // B9: the same word again while offline is a duplicate of the queued note.
    QTRY_COMPARE_WITH_TIMEOUT(duplicates.size(), 2, 5000);
    QCOMPARE(evaluate(page, QStringLiteral("mineEntryAtIndex(0); 'sent';")),
             QStringLiteral("sent"));
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), 2, 10000);
    QCOMPARE(results.at(1),
             (QVariantMap{{"status", QStringLiteral("duplicate")},
                          {"message", QStringLiteral("Already exists in Anki.")}}));
    QCOMPARE(QJsonDocument::fromJson(read_file(queue_file)).array().size(), 1);
    QVERIFY(anki.requests.isEmpty());

    // Anki is back on the same port; the application becomes active (B4).
    QVERIFY(anki.server.listen(QHostAddress::LocalHost, port));
    QWindowSystemInterface::handleApplicationStateChanged<
        QWindowSystemInterface::SynchronousDelivery>(Qt::ApplicationInactive);
    QWindowSystemInterface::handleApplicationStateChanged<
        QWindowSystemInterface::SynchronousDelivery>(Qt::ApplicationActive);
    QTRY_COMPARE_WITH_TIMEOUT(anki.actions(), (QStringList{"version", "multi"}), 10000);

    const QJsonArray actions = anki.params(QStringLiteral("multi")).value("actions").toArray();
    QCOMPARE(actions.size(), 3);
    QCOMPARE(actions.at(0).toObject(),
             (QJsonObject{{"action", "storeMediaFile"},
                          {"version", 6},
                          {"params",
                           QJsonObject{{"filename", audio_name},
                                       {"data", QString::fromLatin1(kAudio.toBase64())}}}}));
    QCOMPARE(actions.at(1).toObject(),
             (QJsonObject{{"action", "storeMediaFile"},
                          {"version", 6},
                          {"params",
                           QJsonObject{{"filename", cover_name},
                                       {"data", QString::fromLatin1(kCover.toBase64())}}}}));
    const QJsonObject note{
        {"deckName", "Mining"},
        {"modelName", "Lapis"},
        {"fields",
         QJsonObject{{"Front", kWord},
                     {"Glossary", glossary_first},
                     {"Audio", "[sound:" + audio_name + "]"},
                     {"Picture", "<img src=\"" + cover_name + "\">"}}},
        {"options", QJsonObject{{"allowDuplicate", false}, {"duplicateScope", "collection"}}},
        {"tags", QJsonArray{"queued", "読書"}}};
    QCOMPARE(actions.at(2).toObject(),
             (QJsonObject{
                 {"action", "addNote"}, {"version", 6}, {"params", QJsonObject{{"note", note}}}}));

    QTRY_COMPARE_WITH_TIMEOUT(QJsonDocument::fromJson(read_file(queue_file)).array(), QJsonArray{},
                              5000);
    QVERIFY(QJsonDocument::fromJson(read_file(queue_file)).isArray());
    QCOMPARE(QDir(QString::fromStdString(media_dir.string())).entryList(QDir::Files),
             QStringList{});
    QVERIFY(niratan::anki::load_saved_words(data_root).contains(kWord.toStdString()));

    reader->closeBook();
}

int main(int argc, char* argv[]) {
    QtWebEngineQuick::initialize();
    niratan::test::TempDataRoot data_root;
    if (!data_root.isValid()) {
        return 1;
    }
    QGuiApplication app(argc, argv);
    FlowAnkiQueueTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_flow_anki_queue.moc"
