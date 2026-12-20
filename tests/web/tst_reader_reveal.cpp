// SPDX-License-Identifier: GPL-3.0-or-later
//
// Runs the chapter document services/reader/reader_shell generates in Chromium
// and watches how each reader reveals a Sasayaki cue.

#include "services/reader/reader_shell.h"

#include <QApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QUrl>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <QTest>

#include <string>
#include <utility>

#include "../viewmodels/data_root.h"
#include "reader_web_page.h"

using niratan::test::evaluate;

namespace {

niratan::reader::ShellInput shell_input(const std::string& restore_expression) {
    niratan::reader::ShellInput shell;
    shell.appearance.vertical_writing = true;
    shell.page = niratan::reader::PageSize{800, 600};
    shell.colors = niratan::reader::Colors{"#111111", "#FAFAFA", "#222222", "#EEEEEE"};
    shell.restore_token = "token-reveal";
    shell.initial_restore_expression = restore_expression;
    return shell;
}

}  // namespace

// Records what the page's hoshiSend delivers through the web channel.
class RecordingBridge : public QObject {
    Q_OBJECT

   public:
    QList<std::pair<QString, QJsonObject>> messages;

    Q_INVOKABLE void message(const QString& name, const QString& payload) {
        messages.append({name, QJsonDocument::fromJson(payload.toUtf8()).object()});
    }

    // The messages that end a restore; page tracking posts pageChanged beside
    // them.
    QList<std::pair<QString, QJsonObject>> restores() const {
        QList<std::pair<QString, QJsonObject>> found;
        for (const auto& entry : messages) {
            if (entry.first == QStringLiteral("restoreCompleted") ||
                entry.first == QStringLiteral("restoreFailed")) {
                found.append(entry);
            }
        }
        return found;
    }
};

class ReaderRevealTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void a_sasayaki_cue_is_revealed_by_each_reader_data();
    void a_sasayaki_cue_is_revealed_by_each_reader();

   private:
    bool load(const std::string& chapter, const niratan::reader::ShellInput& shell);

    QWebEngineView view_;
    QWebChannel channel_{view_.page()};
    RecordingBridge bridge_;
    niratan::reader::ReaderScripts scripts_;
};

void ReaderRevealTest::initTestCase() {
    niratan::test::show_reader_view(view_, channel_, bridge_, 800, 600);
    scripts_ = niratan::reader::load_reader_scripts();
    QVERIFY(!scripts_.reader.empty());
    QVERIFY(!scripts_.webchannel.empty());
}

bool ReaderRevealTest::load(const std::string& chapter, const niratan::reader::ShellInput& shell) {
    bridge_.messages.clear();
    return niratan::test::load_reader_html(
        view_, niratan::reader::reader_document(chapter, shell, scripts_));
}

// reader.js and scrollreader.js highlightSasayakiCue: the cue is marked active
// whether or not it is revealed; a reveal that scrolls reports the new
// progress, one that finds the cue already in view reports nothing, and an
// unknown cue only clears the active one.
void ReaderRevealTest::a_sasayaki_cue_is_revealed_by_each_reader_data() {
    QTest::addColumn<bool>("continuous");
    QTest::newRow("paged") << false;
    QTest::newRow("scroll") << true;
}

void ReaderRevealTest::a_sasayaki_cue_is_revealed_by_each_reader() {
    QFETCH(bool, continuous);
    // Forty paragraphs of 100 matchable characters each, then the last cue's
    // paragraph: several pages in either mode.
    std::string body;
    for (int index = 0; index < 40; ++index) {
        std::string paragraph;
        for (int repeat = 0; repeat < 10; ++repeat) {
            paragraph += "あいうえおかきくけこ";
        }
        body += "<p>" + paragraph + "</p>";
    }
    body += "<p>最後の段落です</p>";
    auto shell = shell_input("window.hoshiReader.restoreProgress(0)");
    shell.appearance.vertical_writing = false;
    shell.appearance.continuous = continuous;
    QVERIFY(load("<!doctype html><html><body>" + body + "</body></html>", shell));
    QTRY_VERIFY_WITH_TIMEOUT(!bridge_.restores().isEmpty(), 4000);
    QCOMPARE(bridge_.restores().first().first, QStringLiteral("restoreCompleted"));
    const auto js = [this](const QString& script) { return evaluate(*view_.page(), script); };
    const auto cue = [&js](const QString& id, bool reveal) {
        return js(QStringLiteral("window.hoshiReader.highlightSasayakiCue('%1', %2)")
                      .arg(id, reveal ? QStringLiteral("true") : QStringLiteral("false")));
    };
    // Two animation frames, so a scroll the reveal starts has been applied and
    // its scroll event dispatched.
    const auto two_frames = [&js] {
        js(QStringLiteral("window.settled = 0; requestAnimationFrame(() => "
                          "requestAnimationFrame(() => { window.settled = 1; })); true"));
        return QTest::qWaitFor(
            [&js] { return js(QStringLiteral("window.settled === 1")).toBool(); });
    };
    const QString offset = QStringLiteral(
        "[document.body.scrollLeft, document.body.scrollTop, "
        "document.scrollingElement.scrollLeft, document.scrollingElement.scrollTop].join()");
    const QString active =
        QStringLiteral("Array.from(document.querySelectorAll('.hoshi-sasayaki-active'), "
                       "element => element.textContent).join('|')");
    QCOMPARE(js(QStringLiteral("window.hoshiReader.applySasayakiCues(["
                               "{id: 'first', start: 0, length: 5},"
                               "{id: 'last', start: 4000, length: 7}]); true"))
                 .toBool(),
             true);
    const QString start = js(offset).toString();

    const QVariant hidden = cue(QStringLiteral("last"), false);
    QVERIFY(!hidden.isValid() || hidden.isNull());
    QCOMPARE(js(active).toString(), QStringLiteral("最後の段落です"));
    QCOMPARE(js(QStringLiteral("window.hoshiReader.activeCueId")).toString(),
             QStringLiteral("last"));
    QVERIFY(two_frames());
    QCOMPARE(js(offset).toString(), start);

    const QVariant revealed = cue(QStringLiteral("last"), true);
    QVERIFY(revealed.isValid() && !revealed.isNull());
    QVERIFY(revealed.toDouble() > 0.0 && revealed.toDouble() <= 1.0);
    QVERIFY(js(offset).toString() != start);

    QVERIFY(two_frames());
    js(QStringLiteral("document.body.scrollLeft = 0; document.body.scrollTop = 0; "
                      "document.scrollingElement.scrollLeft = 0; "
                      "document.scrollingElement.scrollTop = 0; true"));
    QTRY_COMPARE(js(offset).toString(), start);
    const QVariant in_view = cue(QStringLiteral("first"), true);
    QVERIFY(!in_view.isValid() || in_view.isNull());
    QCOMPARE(js(active).toString(), QStringLiteral("あいうえお"));

    const QVariant missing = cue(QStringLiteral("missing"), true);
    QVERIFY(!missing.isValid() || missing.isNull());
    QCOMPARE(js(active).toString(), QString());
}

int main(int argc, char* argv[]) {
    niratan::test::TempDataRoot data_root;
    if (!data_root.isValid()) {
        return 1;
    }
    QApplication app(argc, argv);
    ReaderRevealTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_reader_reveal.moc"
