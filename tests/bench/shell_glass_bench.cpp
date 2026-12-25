// SPDX-License-Identifier: GPL-3.0-or-later
//
// Compares a library's toolbar, cover size popover and menu solid and as glass
// on the real main window over a seeded demo library: images, or GPU and
// render thread time per frame while the covers scroll, and the frames drawn
// at rest. Needs a windowing system with OpenGL and a data root of its own;
// run it inside a headless compositor (kwin_wayland --virtual).
//
//     shell_glass_bench shots OUTPUT_DIR THEME windowed|maximized books|videos
//     shell_glass_bench time THEME windowed|maximized books|videos SECONDS ROUNDS

#include "support/qml_test_app.h"
#include "support/test_paths.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>
#include <QUrl>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <deque>
#include <map>
#include <mutex>
#include <vector>

namespace {

constexpr GLenum kTimestamp = 0x8E28;
using QueryCounter = void(QOPENGLF_APIENTRYP)(GLuint, GLenum);
using QueryResult = void(QOPENGLF_APIENTRYP)(GLuint, GLenum, quint64*);

struct Samples {
    std::vector<double> gpu;
    std::vector<double> cpu;
    int frames = 0;
    double seconds = 0;
};

// Times everything the scene graph draws in a frame, layers and glass passes
// included; the results are read frames later.
class FrameTimer : public QObject {
   public:
    explicit FrameTimer(QQuickWindow* window) : window_(window) {
        const auto direct = Qt::DirectConnection;
        connect(
            window, &QQuickWindow::beforeRendering, this,
            [this] {
                clock_.start();
                stamp(0);
            },
            direct);
        connect(
            window, &QQuickWindow::afterRendering, this,
            [this] {
                const double cpu = static_cast<double>(clock_.nsecsElapsed()) / 1e6;
                stamp(1);
                finish(cpu);
                keep_busy();
            },
            direct);
    }

    void collect(Samples* samples) {
        const std::lock_guard lock(mutex_);
        samples_ = samples;
    }

   private:
    struct Frame {
        std::array<GLuint, 2> queries = {};
        Samples* samples = nullptr;
    };

    void stamp(size_t index) {
        window_->beginExternalCommands();
        auto* context = QOpenGLContext::currentContext();
        if (counter_ == nullptr) {
            counter_ = reinterpret_cast<QueryCounter>(context->getProcAddress("glQueryCounter"));
            result_ =
                reinterpret_cast<QueryResult>(context->getProcAddress("glGetQueryObjectui64v"));
            std::printf("renderer: %s\n", context->functions()->glGetString(GL_RENDERER));
        }
        context->extraFunctions()->glGenQueries(1, &current_.queries[index]);
        counter_(current_.queries[index], kTimestamp);
        window_->endExternalCommands();
    }

    // Copies between two images outside the timed part of the frame, so that the
    // GPU keeps its clock up and light frames compare with heavy ones.
    void keep_busy() {
        static const int copies = qEnvironmentVariableIntValue("GLASS_BENCH_COPIES");
        if (copies == 0) {
            return;
        }
        constexpr int kSide = 2048;
        window_->beginExternalCommands();
        QOpenGLExtraFunctions* gl = QOpenGLContext::currentContext()->extraFunctions();
        GLint previous = 0;
        gl->glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);
        if (load_frames_[0] == 0) {
            std::array<GLuint, 2> images = {};
            gl->glGenTextures(2, images.data());
            gl->glGenFramebuffers(2, load_frames_.data());
            for (size_t i = 0; i < 2; ++i) {
                gl->glBindTexture(GL_TEXTURE_2D, images[i]);
                gl->glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kSide, kSide);
                gl->glBindFramebuffer(GL_FRAMEBUFFER, load_frames_[i]);
                gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                           images[i], 0);
            }
        }
        for (int i = 0; i < copies; ++i) {
            gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, load_frames_[i % 2]);
            gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, load_frames_[1 - i % 2]);
            gl->glBlitFramebuffer(0, 0, kSide, kSide, 0, 0, kSide, kSide, GL_COLOR_BUFFER_BIT,
                                  GL_NEAREST);
        }
        gl->glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previous));
        window_->endExternalCommands();
    }

    void finish(double cpu) {
        const std::lock_guard lock(mutex_);
        current_.samples = samples_;
        if (samples_ != nullptr) {
            samples_->cpu.push_back(cpu);
            ++samples_->frames;
        }
        pending_.push_back(current_);
        while (pending_.size() > 5) {
            const Frame frame = pending_.front();
            pending_.pop_front();
            std::array<quint64, 2> at = {};
            for (size_t i = 0; i < at.size(); ++i) {
                result_(frame.queries[i], GL_QUERY_RESULT, &at[i]);
            }
            QOpenGLContext::currentContext()->extraFunctions()->glDeleteQueries(
                2, frame.queries.data());
            if (frame.samples != nullptr) {
                frame.samples->gpu.push_back(static_cast<double>(at[1] - at[0]) / 1e6);
            }
        }
    }

    QQuickWindow* window_;
    QueryCounter counter_ = nullptr;
    QueryResult result_ = nullptr;
    Frame current_;
    std::array<GLuint, 2> load_frames_ = {};
    std::deque<Frame> pending_;
    std::mutex mutex_;
    Samples* samples_ = nullptr;
    QElapsedTimer clock_;
};

double quantile(std::vector<double> values, double q) {
    if (values.empty()) {
        return 0;
    }
    std::ranges::sort(values);
    return values[std::min(values.size() - 1, static_cast<size_t>(q * values.size()))];
}

template <typename Match> QQuickItem* find_item(QQuickItem* root, const Match& match) {
    if (match(root)) {
        return root;
    }
    for (QQuickItem* child : root->childItems()) {
        if (QQuickItem* found = find_item(child, match)) {
            return found;
        }
    }
    return nullptr;
}

struct Stage {
    QQuickWindow* window;
    QObject* choice;
    QQuickItem* grid;
    QQuickItem* size_button;
    QObject* popover;
    QObject* menu;

    double top() const {
        return grid->property("originY").toDouble() - grid->property("topMargin").toDouble();
    }
    double travel() const {
        return grid->property("originY").toDouble() + grid->property("contentHeight").toDouble() +
            grid->property("bottomMargin").toDouble() - grid->height() - top();
    }
    // `share` of the way from the top to the end.
    void scroll(double share) const { grid->setProperty("contentY", top() + share * travel()); }
    void glass(bool on) const { choice->setProperty("style", on ? 1 : 0); }
    void open_popover() const { QMetaObject::invokeMethod(popover, "open"); }
    void open_menu() const {
        const QQuickItem* anchor = size_button;
        const QPointF at = qobject_cast<QQuickItem*>(menu->property("parent").value<QObject*>())
                               ->mapFromItem(anchor, QPointF(-120, anchor->height() + 90));
        menu->setProperty("x", at.x());
        menu->setProperty("y", at.y());
        QMetaObject::invokeMethod(menu, "open");
    }
    void close_menu() const {
        QMetaObject::invokeMethod(menu, "close");
        QTest::qWait(400);
    }
    void close_popover() const {
        QMetaObject::invokeMethod(popover, "close");
        QTest::qWait(400);
    }
};

void take_shots(const Stage& stage, const QString& prefix) {
    const auto save = [&](const QString& name) {
        stage.window->grabWindow().save(prefix + name + QStringLiteral(".png"));
    };
    // As the page opens, before anything scrolled it.
    save(QStringLiteral("glass-fresh"));
    for (const bool glass : {false, true}) {
        const QString kind = glass ? QStringLiteral("glass") : QStringLiteral("solid");
        stage.glass(glass);
        QTest::qWait(500);
        stage.scroll(0);
        QTest::qWait(300);
        save(kind + QStringLiteral("-top"));
        // Covers behind the toolbar row, then card titles and gaps.
        stage.grid->setProperty("contentY", stage.top() + 150);
        QTest::qWait(300);
        save(kind + QStringLiteral("-covers"));
        stage.grid->setProperty("contentY", stage.top() + 300);
        QTest::qWait(300);
        save(kind + QStringLiteral("-titles"));
        stage.open_popover();
        QTest::qWait(700);
        save(kind + QStringLiteral("-popover"));
        stage.close_popover();
        stage.open_menu();
        QTest::qWait(500);
        save(kind + QStringLiteral("-menu"));
        stage.close_menu();
    }
}

void measure(FrameTimer& timer, const Stage& stage, int seconds, int rounds) {
    std::map<QString, Samples> results;
    const auto run = [&](const QString& name, bool scrolling) {
        QElapsedTimer clock;
        clock.start();
        // Down and up again every three seconds.
        const auto scroller =
            QObject::connect(stage.window, &QQuickWindow::afterAnimating, stage.window, [&] {
                if (scrolling) {
                    const double t = static_cast<double>(clock.elapsed()) / 3000.0;
                    stage.scroll(0.5 - 0.5 * std::cos(2 * M_PI * t));
                    // This frame still takes the new place; ask for the next.
                    stage.window->requestUpdate();
                }
            });
        if (scrolling) {
            stage.scroll(0.01);
        }
        QTest::qWait(500);
        Samples& samples = results[name];
        timer.collect(&samples);
        QElapsedTimer spent;
        spent.start();
        QTest::qWait(scrolling ? seconds * 1000 : 2000);
        timer.collect(nullptr);
        samples.seconds += static_cast<double>(spent.elapsed()) / 1000;
        QObject::disconnect(scroller);
        QTest::qWait(300);
    };
    for (int round = 0; round < rounds; ++round) {
        for (const bool glass : {round % 2 == 0, round % 2 != 0}) {
            const QString kind = glass ? QStringLiteral("glass") : QStringLiteral("solid");
            stage.glass(glass);
            QTest::qWait(500);
            run(kind + QStringLiteral(" scroll"), true);
            run(kind + QStringLiteral(" rest"), false);
            stage.open_popover();
            QTest::qWait(700);
            run(kind + QStringLiteral(" popover scroll"), true);
            run(kind + QStringLiteral(" popover rest"), false);
            stage.close_popover();
        }
    }
    std::printf("%-22s %7s %7s %8s %8s %8s %8s\n", "state", "frames", "fps", "gpu50", "gpu95",
                "cpu50", "cpu95");
    for (const auto& [name, samples] : results) {
        std::printf("%-22s %7d %7.1f %8.3f %8.3f %8.3f %8.3f\n", qPrintable(name), samples.frames,
                    samples.frames / samples.seconds, quantile(samples.gpu, 0.5),
                    quantile(samples.gpu, 0.95), quantile(samples.cpu, 0.5),
                    quantile(samples.cpu, 0.95));
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    const niratan::test::SessionPaths session = niratan::test::session_paths();
    if (!session.data_home_set || !session.data_home.contains("glass-bench")) {
        qFatal("set XDG_DATA_HOME to a scratch directory named glass-bench");
    }
    qputenv("QSG_RHI_BACKEND", "opengl");
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    QQuickWindow::setDefaultAlphaBuffer(true);
    niratan::test::configure_qml_test_app();
    const QStringList arguments = app.arguments();
    if (arguments.size() < 6) {
        return 2;
    }
    const bool shots = arguments[1] == QStringLiteral("shots");
    qputenv("NIRATAN_THEME", arguments[shots ? 3 : 2].toUtf8());

    QQmlApplicationEngine engine;
    engine.setInitialProperties(
        {{QStringLiteral("warmsUp"), false}, {QStringLiteral("sectionIndex"), 1}});
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/MainWindow.qml")));
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    FrameTimer timer(window);
    if (arguments[shots ? 4 : 3] == QStringLiteral("maximized")) {
        window->showMaximized();
    }
    if (!QTest::qWaitForWindowExposed(window)) {
        return 1;
    }
    QTest::qWait(2500);
    const bool videos = arguments[shots ? 5 : 4] == QStringLiteral("videos");
    if (videos) {
        window->setProperty("sectionIndex", 3);
        QTest::qWait(1500);
    }
    const auto of_class = [&](const char* name) -> QObject* {
        for (QObject* object : window->findChildren<QObject*>()) {
            if (QLatin1StringView(object->metaObject()->className())
                    .contains(QLatin1StringView(name))) {
                return object;
            }
        }
        return nullptr;
    };
    const QString view =
        videos ? QStringLiteral("videoLibraryPosterList") : QStringLiteral("libraryBookGrid");
    const Stage stage = {
        .window = window,
        .choice = engine.singletonInstance<QObject*>("Niratan", "InterfaceGlass"),
        .grid = find_item(window->contentItem(),
                          [&](const QQuickItem* item) { return item->objectName() == view; }),
        .size_button = find_item(window->contentItem(),
                                 [](const QQuickItem* item) {
                                     return item->property("symbol") ==
                                         QStringLiteral("square.resize");
                                 }),
        .popover = of_class("CoverSizePopup"),
        .menu = of_class("GlassMenu"),
    };
    if (stage.menu == nullptr || stage.popover == nullptr || stage.choice == nullptr ||
        stage.grid == nullptr || stage.size_button == nullptr) {
        qCritical("the bookshelf did not load");
        return 1;
    }
    std::printf("window %dx%d at %.2f, travel %.0f, starts %.1f from the top\n", window->width(),
                window->height(), window->effectiveDevicePixelRatio(), stage.travel(),
                stage.grid->property("contentY").toDouble() - stage.top());
    if (shots) {
        take_shots(stage,
                   arguments[2] + QLatin1Char('/') + arguments[3] + QLatin1Char('-') +
                       arguments[4] + QLatin1Char('-') + arguments[5] + QLatin1Char('-'));
    } else {
        measure(timer, stage, arguments[5].toInt(), arguments[6].toInt());
    }
    std::fflush(stdout);
    // Ending the process here keeps the web engine's teardown out.
    std::_Exit(0);
}
