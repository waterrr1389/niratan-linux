// SPDX-License-Identifier: GPL-3.0-or-later
//
// Runs the chapter document services/reader/reader_shell generates in
// Chromium and watches how it hides and reveals itself. Follows
// NativeMac/NativeReaderView.swift injectReader: the web view stays hidden
// until the restore reports, restoreFallback reports after 2500 ms, and the
// restore chain still runs once the fonts and images are ready.

#include "services/reader/reader_shell.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QSignalSpy>
#include <QTimer>
#include <QUrl>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <QTest>

#include <string>
#include <utility>

#include "../viewmodels/data_root.h"

namespace {

QVariant evaluate(QWebEnginePage& page, const QString& script) {
    QVariant result;
    QEventLoop loop;
    page.runJavaScript(script, [&loop, &result](const QVariant& value) {
        result = value;
        loop.quit();
    });
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    return result;
}

bool wait_for(QWebEnginePage& page, const QString& expression, int timeout_ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeout_ms) {
        if (evaluate(page, expression).toBool()) {
            return true;
        }
        QTest::qWait(50);
    }
    return false;
}

const QString kRootOpacity = QStringLiteral("getComputedStyle(document.documentElement).opacity");
const QString kRestoredAttribute =
    QStringLiteral("document.documentElement.hasAttribute('data-niratan-restored')");
const std::string kPendingRestore = "new Promise(() => {})";
const std::string kImportantOpacity = "html{opacity:1 !important}:root{opacity:1 !important}";

std::string chapter_html(const std::string& head_css, const std::string& body_prefix = {}) {
    return "<!doctype html><html><head><style>" + head_css + "</style></head><body>" + body_prefix +
        "<p>吾輩は猫である。名前はまだ無い。</p></body></html>";
}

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

    qsizetype count(const QString& name) const {
        qsizetype found = 0;
        for (const auto& entry : messages) {
            found += entry.first == name ? 1 : 0;
        }
        return found;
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
    void a_pending_restore_keeps_the_chapter_hidden();
    void a_completed_restore_reveals_the_chapter();
    void a_timed_out_restore_reveals_the_chapter();
    void a_late_restore_still_positions_the_chapter();
    void a_sasayaki_cue_is_revealed_by_each_reader_data();
    void a_sasayaki_cue_is_revealed_by_each_reader();

   private:
    bool load(const std::string& chapter, const std::string& restore_expression);
    bool load(const std::string& chapter, const niratan::reader::ShellInput& shell);

    QWebEngineView view_;
    QWebChannel channel_{view_.page()};
    RecordingBridge bridge_;
    niratan::reader::ReaderScripts scripts_;
};

void ReaderRevealTest::initTestCase() {
    view_.resize(800, 600);
    view_.show();
    channel_.registerObject(QStringLiteral("readerBridge"), &bridge_);
    view_.page()->setWebChannel(&channel_);
    scripts_ = niratan::reader::load_reader_scripts();
    QVERIFY(!scripts_.reader.empty());
    QVERIFY(!scripts_.webchannel.empty());
}

bool ReaderRevealTest::load(const std::string& chapter, const std::string& restore_expression) {
    return load(chapter, shell_input(restore_expression));
}

bool ReaderRevealTest::load(const std::string& chapter, const niratan::reader::ShellInput& shell) {
    QSignalSpy loaded(view_.page(), &QWebEnginePage::loadFinished);
    bridge_.messages.clear();
    view_.setHtml(
        QString::fromStdString(niratan::reader::reader_document(chapter, shell, scripts_)),
        QUrl(QStringLiteral("https://reader.test/chapter.xhtml")));
    return loaded.wait(15000) && loaded.last().value(0).toBool();
}

// The hide rule wins over the publisher's own !important root opacity, and
// nothing reveals the chapter while the restore is pending.
void ReaderRevealTest::a_pending_restore_keeps_the_chapter_hidden() {
    QVERIFY(load(chapter_html(kImportantOpacity), kPendingRestore));
    QTest::qWait(300);
    QCOMPARE(evaluate(*view_.page(), kRootOpacity).toString(), QStringLiteral("0"));
    QCOMPARE(evaluate(*view_.page(), kRestoredAttribute).toBool(), false);
    QCOMPARE(bridge_.messages.size(), 0);
}

void ReaderRevealTest::a_completed_restore_reveals_the_chapter() {
    QVERIFY(load(chapter_html(kImportantOpacity), "window.hoshiReader.restoreProgress(0)"));
    QTRY_VERIFY_WITH_TIMEOUT(!bridge_.restores().isEmpty(), 2000);
    QCOMPARE(evaluate(*view_.page(), kRootOpacity).toString(), QStringLiteral("1"));
    QCOMPARE(evaluate(*view_.page(), kRestoredAttribute).toBool(), true);
    QTest::qWait(300);
    const auto restores = bridge_.restores();
    QCOMPARE(restores.size(), 1);
    QCOMPARE(restores.first().first, QStringLiteral("restoreCompleted"));
    QCOMPARE(restores.first().second.value(QStringLiteral("token")).toString(),
             QStringLiteral("token-reveal"));
}

// restoreFallback: after 2500 ms the page reveals itself and reports the
// failure with the address the view model matches against its chapter.
void ReaderRevealTest::a_timed_out_restore_reveals_the_chapter() {
    QVERIFY(load(chapter_html(kImportantOpacity), kPendingRestore));
    QTRY_VERIFY_WITH_TIMEOUT(!bridge_.restores().isEmpty(), 4000);
    QCOMPARE(evaluate(*view_.page(), kRootOpacity).toString(), QStringLiteral("1"));
    const auto restores = bridge_.restores();
    QCOMPARE(restores.size(), 1);
    QCOMPARE(restores.first().first, QStringLiteral("restoreFailed"));
    const QJsonObject failure = restores.first().second;
    QCOMPARE(failure.value(QStringLiteral("token")).toString(), QStringLiteral("token-reveal"));
    QCOMPARE(failure.value(QStringLiteral("url")).toString(),
             evaluate(*view_.page(), QStringLiteral("location.href")).toString());
}

// injectReader's chain has no guard after restoreFallback: fonts that become
// ready late still run the restore, so the page reaches its position.
void ReaderRevealTest::a_late_restore_still_positions_the_chapter() {
    const std::string late_fonts =
        "<script>Object.defineProperty(document.fonts, 'ready', { value: new Promise(resolve => "
        "setTimeout(resolve, 3200)) });</script>";
    QVERIFY(load(chapter_html(std::string(), late_fonts),
                 "(window.lateRestoreRan = true, window.hoshiReader.restoreProgress(0))"));
    QVERIFY(wait_for(*view_.page(), QStringLiteral("window.lateRestoreRan === true"), 6000));
    QTRY_COMPARE_WITH_TIMEOUT(bridge_.count(QStringLiteral("restoreFailed")), 2, 2000);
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
    QTest::qWait(100);
    QCOMPARE(js(offset).toString(), start);

    const QVariant revealed = cue(QStringLiteral("last"), true);
    QVERIFY(revealed.isValid() && !revealed.isNull());
    QVERIFY(revealed.toDouble() > 0.0 && revealed.toDouble() <= 1.0);
    QVERIFY(js(offset).toString() != start);

    QTest::qWait(100);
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
