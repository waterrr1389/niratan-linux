// SPDX-License-Identifier: GPL-3.0-or-later
//
// Runs publisher CSS, sanitized as services/reader/css_sanitizer serves it,
// inside the document services/reader/reader_shell generates, and reads the
// computed styles in Chromium. Follows Hoshi Reader 6403ae3 (CSSSanitizer
// contentLimit with ReaderWebView's --hoshi-content-width/height and the paged
// max-width/max-height reset) and 22333aa (transparent html, body backgrounds).

#include "services/reader/css_sanitizer.h"
#include "services/reader/reader_shell.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTimer>
#include <QUrl>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <QTest>

#include <string>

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

// The publisher stylesheet goes through sanitize_css, as BookSession serves it.
std::string chapter_html(const std::string& publisher_css) {
    return "<!doctype html><html><head><style>" + niratan::reader::sanitize_css(publisher_css) +
        "</style></head><body>"
        "<div class=\"box\" id=\"box\">横書きの箱</div>"
        "<div class=\"v\" id=\"v\">縦書きの箱</div>"
        "<p>吾輩は猫である。名前はまだ無い。どこで生れたかとんと見当がつかぬ。</p>"
        "</body></html>";
}

niratan::reader::ShellInput shell_input(bool vertical, bool continuous) {
    niratan::reader::ShellInput shell;
    shell.appearance.vertical_writing = vertical;
    shell.appearance.continuous = continuous;
    shell.appearance.horizontal_padding = 10;
    shell.appearance.vertical_padding = 10;
    shell.page = niratan::reader::PageSize{800, 600};
    shell.colors = niratan::reader::Colors{"#111111", "#FAFAFA", "#222222", "#EEEEEE"};
    shell.restore_token = "token-publisher-css";
    shell.initial_restore_expression = "window.hoshiReader.restoreProgress(0)";
    return shell;
}

QJsonObject computed(QWebEnginePage& page) {
    return QJsonDocument::fromJson(evaluate(page, QStringLiteral(R"JS(
        (function() {
            var html = getComputedStyle(document.documentElement);
            var body = getComputedStyle(document.body);
            return JSON.stringify({
                innerWidth: window.innerWidth,
                innerHeight: window.innerHeight,
                boxMaxWidth: parseFloat(getComputedStyle(document.getElementById('box')).maxWidth),
                vMaxHeight: parseFloat(getComputedStyle(document.getElementById('v')).maxHeight),
                htmlBackground: html.backgroundColor,
                bodyBackground: body.backgroundColor,
                bodyMaxWidth: body.maxWidth,
                bodyMaxHeight: body.maxHeight
            });
        })()
    )JS"))
                                       .toString()
                                       .toUtf8())
        .object();
}

const std::string kBoxes =
    ".box{writing-mode:horizontal-tb;width:50%}\n.v{writing-mode:vertical-rl;height:100%}\n";
const std::string kPaintedRoot =
    "html{background-color:#123456} body{background:#abcdef; max-width:30em; max-height:50%}\n";

}  // namespace

class ReaderPublisherCssTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void a_horizontal_box_in_vertical_pages_fits_the_content_width();
    void a_vertical_box_in_horizontal_pages_fits_the_content_height();
    void publisher_root_backgrounds_and_paged_max_sizes_are_reset_data();
    void publisher_root_backgrounds_and_paged_max_sizes_are_reset();

   private:
    bool load(const std::string& publisher_css, bool vertical, bool continuous);

    QWebEngineView view_;
    QWebChannel channel_{view_.page()};
    QObject bridge_;
    niratan::reader::ReaderScripts scripts_;
};

void ReaderPublisherCssTest::initTestCase() {
    view_.resize(800, 600);
    view_.show();
    channel_.registerObject(QStringLiteral("readerBridge"), &bridge_);
    view_.page()->setWebChannel(&channel_);
    scripts_ = niratan::reader::load_reader_scripts();
    QVERIFY(!scripts_.reader.empty());
}

bool ReaderPublisherCssTest::load(const std::string& publisher_css, bool vertical,
                                  bool continuous) {
    QSignalSpy loaded(view_.page(), &QWebEnginePage::loadFinished);
    view_.setHtml(QString::fromStdString(niratan::reader::reader_document(
                      chapter_html(publisher_css), shell_input(vertical, continuous), scripts_)),
                  QUrl(QStringLiteral("https://reader.test/chapter.xhtml")));
    return loaded.wait(15000) && loaded.last().value(0).toBool() &&
        wait_for(*view_.page(), QStringLiteral("document.readyState === 'complete'"), 5000);
}

// B8: --hoshi-content-width is the page width less the 10vw padding.
void ReaderPublisherCssTest::a_horizontal_box_in_vertical_pages_fits_the_content_width() {
    QVERIFY(load(kBoxes, true, false));
    const QJsonObject state = computed(*view_.page());
    const QByteArray dump = QJsonDocument(state).toJson(QJsonDocument::Compact);
    const double expected = (800 - state.value("innerWidth").toDouble() * 0.10) * 0.5;
    const double actual = state.value("boxMaxWidth").toDouble(-1);
    QVERIFY2(qAbs(actual - expected) <= 0.5,
             qPrintable(QStringLiteral("expected %1\n%2").arg(expected).arg(dump)));
}

// B8: --hoshi-content-height is the paged image cap, 90vh with 10 padding.
void ReaderPublisherCssTest::a_vertical_box_in_horizontal_pages_fits_the_content_height() {
    QVERIFY(load(kBoxes, false, false));
    const QJsonObject state = computed(*view_.page());
    const QByteArray dump = QJsonDocument(state).toJson(QJsonDocument::Compact);
    const double expected = state.value("innerHeight").toDouble() * 0.90;
    const double actual = state.value("vMaxHeight").toDouble(-1);
    QVERIFY2(qAbs(actual - expected) <= 0.5,
             qPrintable(QStringLiteral("expected %1\n%2").arg(expected).arg(dump)));
}

void ReaderPublisherCssTest::publisher_root_backgrounds_and_paged_max_sizes_are_reset_data() {
    QTest::addColumn<bool>("continuous");
    QTest::newRow("B9-paged") << false;
    QTest::newRow("B9-continuous") << true;
}

// B9: html, body backgrounds are transparent in both modes; paged pages also
// drop the publisher's max sizes on the root boxes.
void ReaderPublisherCssTest::publisher_root_backgrounds_and_paged_max_sizes_are_reset() {
    QFETCH(bool, continuous);
    QVERIFY(load(kPaintedRoot, true, continuous));
    const QJsonObject state = computed(*view_.page());
    QCOMPARE(state.value("htmlBackground").toString(), QStringLiteral("rgba(0, 0, 0, 0)"));
    QCOMPARE(state.value("bodyBackground").toString(), QStringLiteral("rgba(0, 0, 0, 0)"));
    if (!continuous) {
        QCOMPARE(state.value("bodyMaxWidth").toString(), QStringLiteral("none"));
        QCOMPARE(state.value("bodyMaxHeight").toString(), QStringLiteral("none"));
    }
}

int main(int argc, char* argv[]) {
    niratan::test::TempDataRoot data_root;
    if (!data_root.isValid()) {
        return 1;
    }
    QApplication app(argc, argv);
    ReaderPublisherCssTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_reader_publisher_css.moc"
