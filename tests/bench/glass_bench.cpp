// SPDX-License-Identifier: GPL-3.0-or-later
//
// Compares the floating playback bar hidden, plain and as glass on the real
// video window: images of paused frames, or GPU time and frame pacing while a
// clip plays. Needs a windowing system with OpenGL and a data root of its own;
// run it inside a headless compositor (kwin_wayland --virtual).
//
//     glass_bench shots VIDEO OUTPUT_DIR THEME SECOND=NAME...
//     glass_bench time VIDEO SECONDS_PER_MODE ROUNDS
//     glass_bench panels VIDEO OUTPUT_DIR THEME SECOND=NAME...
//     glass_bench page FILE.qml IMAGE THEME STYLE TINT
//
// The GPU time is split where MpvItem has drawn its frame: `video` before,
// `scene` after it, which holds the glass passes and the window's own pass.

#include "support/qml_test_app.h"
#include "support/test_paths.h"

#include <QDateTime>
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
#include <cstdio>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <vector>

namespace {

constexpr GLenum kTimestamp = 0x8E28;
using QueryCounter = void(QOPENGLF_APIENTRYP)(GLuint, GLenum);
using QueryResult = void(QOPENGLF_APIENTRYP)(GLuint, GLenum, quint64*);

struct Samples {
    std::vector<double> video;
    std::vector<double> scene;
    std::vector<double> interval;
    double seconds = 0;
};

// Timestamps around the two halves of each frame, read back frames later.
class FrameTimer : public QObject {
   public:
    explicit FrameTimer(QQuickWindow* window) : window_(window) {
        connect(
            window, &QQuickWindow::beforeRendering, this, [this] { stamp(0); },
            Qt::DirectConnection);
    }

    // Slots run in the order they were connected: the constructor's before
    // MpvItem's, which exists once the video shows, and these after it.
    void start() {
        const auto direct = Qt::DirectConnection;
        connect(window_, &QQuickWindow::beforeRendering, this, [this] { stamp(1); }, direct);
        connect(
            window_, &QQuickWindow::afterRendering, this,
            [this] {
                stamp(2);
                finish();
            },
            direct);
        connect(window_, &QQuickWindow::frameSwapped, this, [this] { swapped(); }, direct);
    }

    // Collects into `samples` until the next call; null pauses.
    void collect(Samples* samples) {
        const std::lock_guard lock(mutex_);
        samples_ = samples;
        clock_.invalidate();
    }

   private:
    struct Frame {
        std::array<GLuint, 3> queries = {};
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

    void finish() {
        {
            const std::lock_guard lock(mutex_);
            current_.samples = samples_;
        }
        pending_.push_back(current_);
        while (pending_.size() > 5) {
            const Frame frame = pending_.front();
            pending_.pop_front();
            std::array<quint64, 3> at = {};
            for (size_t i = 0; i < at.size(); ++i) {
                result_(frame.queries[i], GL_QUERY_RESULT, &at[i]);
            }
            QOpenGLContext::currentContext()->extraFunctions()->glDeleteQueries(
                3, frame.queries.data());
            const std::lock_guard lock(mutex_);
            if (frame.samples != nullptr) {
                frame.samples->video.push_back(static_cast<double>(at[1] - at[0]) / 1e6);
                frame.samples->scene.push_back(static_cast<double>(at[2] - at[1]) / 1e6);
            }
        }
    }

    void swapped() {
        const std::lock_guard lock(mutex_);
        if (samples_ != nullptr && clock_.isValid()) {
            samples_->interval.push_back(static_cast<double>(clock_.nsecsElapsed()) / 1e6);
        }
        clock_.start();
    }

    QQuickWindow* window_;
    QueryCounter counter_ = nullptr;
    QueryResult result_ = nullptr;
    Frame current_;
    std::deque<Frame> pending_;
    std::mutex mutex_;
    Samples* samples_ = nullptr;
    QElapsedTimer clock_;
};

QQuickItem* find_type(QQuickItem* root, QLatin1StringView type) {
    if (QLatin1StringView(root->metaObject()->className()).contains(type)) {
        return root;
    }
    for (QQuickItem* child : root->childItems()) {
        if (QQuickItem* found = find_type(child, type)) {
            return found;
        }
    }
    return nullptr;
}

double quantile(std::vector<double> values, double q) {
    if (values.empty()) {
        return 0;
    }
    std::ranges::sort(values);
    return values[std::min(values.size() - 1, static_cast<size_t>(q * values.size()))];
}

struct Stage {
    QQuickWindow* window;
    QQuickItem* page;
    QQuickItem* mpv;
    QQuickItem* bar;
    QObject* choice;

    void show(const QString& mode) const {
        const bool shown = mode != QStringLiteral("hidden");
        // "plain", or "pane" or "drop" and the slider's place: "pane25";
        // a final + opens the panels.
        const bool drop = mode.startsWith(QStringLiteral("drop"));
        const bool pane = mode.startsWith(QStringLiteral("pane"));
        choice->setProperty("style", drop ? 2 : pane ? 1 : 0);
        if (drop || pane) {
            choice->setProperty("tint", mode.sliced(4).remove(QLatin1Char('+')).toDouble() / 100);
        }
        const bool panels = mode.endsWith(QLatin1Char('+'));
        page->setProperty("inspectorOpen", panels);
        page->setProperty("speedPanelOpen", panels);
        page->setProperty("barHovered", shown);
        page->setProperty("chromeVisible", shown);
    }
};

void take_shots(const Stage& stage, const QString& directory, const QString& theme,
                const QStringList& scenes) {
    stage.mpv->setProperty("paused", true);
    for (const QString& scene : scenes) {
        const QStringList parts = scene.split(QLatin1Char('='));
        QMetaObject::invokeMethod(stage.mpv, "seek", Q_ARG(double, parts[0].toDouble()));
        QTest::qWait(900);
        for (const auto* mode :
             {"pane0", "pane25", "pane50", "pane75", "pane100", "drop0", "drop100"}) {
            stage.show(QLatin1StringView(mode));
            QTest::qWait(1200);
            const QImage image = stage.window->grabWindow();
            const double ratio = image.devicePixelRatio();
            const QRectF bar =
                stage.bar->mapRectToScene(QRectF(0, 0, stage.bar->width(), stage.bar->height()));
            const QRectF area = bar.adjusted(-24, -44, 24, 14);
            image.copy(QRectF(area.topLeft() * ratio, area.size() * ratio).toRect())
                .save(QStringLiteral("%1/%2-%3-%4.png")
                          .arg(directory, theme, parts[1], QLatin1StringView(mode)));
        }
    }
}

// Images while the bar appears and while its play button is held down.
void take_motion(const Stage& stage, const QString& directory) {
    auto* glass = stage.bar->findChild<QQuickItem*>(QStringLiteral("liquidGlass"));
    auto* play = stage.bar->findChild<QQuickItem*>(QStringLiteral("playButton"));
    QMetaObject::invokeMethod(stage.mpv, "seek", Q_ARG(double, 1.5));
    const auto save = [&](const QString& name) {
        const QImage image = stage.window->grabWindow();
        const double ratio = image.devicePixelRatio();
        const QRectF bar =
            stage.bar->mapRectToScene(QRectF(0, 0, stage.bar->width(), stage.bar->height()));
        const QRectF area = bar.adjusted(-24, -44, 24, 14);
        std::printf("%s: form %.3f press %.3f\n", qPrintable(name),
                    glass->property("form").toDouble(),
                    glass->property("pressStrength").toDouble());
        image.copy(QRectF(area.topLeft() * ratio, area.size() * ratio).toRect())
            .save(directory + QStringLiteral("/motion-") + name + QStringLiteral(".png"));
    };
    stage.mpv->setProperty("paused", false);
    stage.show(QStringLiteral("hidden"));
    QTest::qWait(1500);
    stage.show(QStringLiteral("pane50"));
    for (int i = 0; i < 5; ++i) {
        QTest::qWait(16);
        save(QStringLiteral("appear%1").arg(i));
    }
    QTest::qWait(1200);
    const QPoint at = play->mapToScene(QPointF(play->width() / 2, play->height() / 2)).toPoint();
    QTest::mousePress(stage.window, Qt::LeftButton, Qt::NoModifier, at);
    QTest::qWait(400);
    save(QStringLiteral("press"));
    QTest::mouseRelease(stage.window, Qt::LeftButton, Qt::NoModifier, at);
    QTest::qWait(900);
    save(QStringLiteral("released"));
    stage.mpv->setProperty("paused", true);
}

// An image of a QML file's window with the glass set to `style` and `tint`.
int take_page(const QStringList& arguments) {
    QQmlApplicationEngine engine;
    auto* choice = engine.singletonInstance<QObject*>(QStringLiteral("Niratan"),
                                                      QStringLiteral("InterfaceGlass"));
    choice->setProperty("style", arguments[5].toInt());
    choice->setProperty("tint", arguments[6].toDouble());
    engine.load(QUrl::fromLocalFile(arguments[2]));
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    if (!QTest::qWaitForWindowExposed(window)) {
        return 1;
    }
    QTest::qWait(2000);
    int frames = 0;
    QObject::connect(window, &QQuickWindow::frameSwapped, window, [&frames] { ++frames; });
    QTest::qWait(1000);
    std::printf("frames drawn in a second at rest: %d\n", frames);
    std::fflush(stdout);
    std::_Exit(window->grabWindow().save(arguments[3]) ? 0 : 1);
}

// The whole window with the speed panel, the Inspector and a message.
void take_panels(const Stage& stage, const QString& directory, const QString& theme,
                 const QStringList& scenes) {
    stage.mpv->setProperty("paused", true);
    for (const QString& scene : scenes) {
        const QStringList parts = scene.split(QLatin1Char('='));
        QMetaObject::invokeMethod(stage.mpv, "seek", Q_ARG(double, parts[0].toDouble()));
        for (const auto* mode : {"plain+", "pane50+", "pane0+"}) {
            stage.show(QLatin1StringView(mode));
            QTest::qWait(1200);
            QMetaObject::invokeMethod(stage.page, "showOSD", Q_ARG(QVariant, "Volume"),
                                      Q_ARG(QVariant, "70%"), Q_ARG(QVariant, 0.7));
            QTest::qWait(700);
            stage.window->grabWindow().save(
                QStringLiteral("%1/panels-%2-%3-%4.png")
                    .arg(directory, theme, parts[1], QLatin1StringView(mode)));
        }
    }
}

void measure(FrameTimer& timer, const Stage& stage, int seconds, int rounds) {
    timer.start();
    std::map<QString, Samples> results;
    const QStringList modes = {QStringLiteral("hidden"),  QStringLiteral("plain"),
                               QStringLiteral("pane0"),   QStringLiteral("pane50"),
                               QStringLiteral("pane100"), QStringLiteral("plain+"),
                               QStringLiteral("pane50+")};
    const auto run = [&](const QString& mode, const QString& name) {
        stage.show(mode);
        QTest::qWait(1200);
        Samples& samples = results[name];
        std::printf("at %lld %s\n", static_cast<long long>(QDateTime::currentSecsSinceEpoch()),
                    qPrintable(name));
        QElapsedTimer clock;
        clock.start();
        timer.collect(&samples);
        QTest::qWait(seconds * 1000);
        timer.collect(nullptr);
        samples.seconds += static_cast<double>(clock.elapsed()) / 1000;
        QTest::qWait(200);
    };
    for (int round = 0; round < rounds; ++round) {
        for (int i = 0; i < modes.size(); ++i) {
            const QString& mode = modes[(i + round) % modes.size()];
            run(mode, mode);
        }
    }
    stage.mpv->setProperty("paused", true);
    run(modes[1], QStringLiteral("plain, paused"));
    run(modes[4], QStringLiteral("pane, paused"));
    std::printf("%-14s %7s %9s %9s %9s %9s %8s %8s %8s\n", "mode", "fps", "video50", "scene50",
                "scene95", "scene_avg", "gap50", "gap95", "gap99");
    for (const auto& [name, samples] : results) {
        double sum = 0;
        for (const double value : samples.scene) {
            sum += value;
        }
        std::printf("%-14s %7.1f %9.3f %9.3f %9.3f %9.3f %8.1f %8.1f %8.1f\n", qPrintable(name),
                    static_cast<double>(samples.scene.size()) / samples.seconds,
                    quantile(samples.video, 0.5), quantile(samples.scene, 0.5),
                    quantile(samples.scene, 0.95),
                    samples.scene.empty() ? 0 : sum / static_cast<double>(samples.scene.size()),
                    quantile(samples.interval, 0.5), quantile(samples.interval, 0.95),
                    quantile(samples.interval, 0.99));
    }
    std::fflush(stdout);
}

}  // namespace

int main(int argc, char* argv[]) {
    niratan::test::SessionPaths session = niratan::test::session_paths();
    if (!session.data_home_set || !session.data_home.contains("glass-bench")) {
        qFatal("set XDG_DATA_HOME to a scratch directory named glass-bench");
    }
    qputenv("QSG_RHI_BACKEND", "opengl");
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();
    const QStringList arguments = app.arguments();
    if (arguments.size() < 5) {
        return 2;
    }
    const bool panels = arguments[1] == QStringLiteral("panels");
    const bool shots = panels || arguments[1] == QStringLiteral("shots");
    const bool page = arguments[1] == QStringLiteral("page");
    qputenv("NIRATAN_THEME", shots || page ? arguments[4].toUtf8() : QByteArray("dark"));
    if (page) {
        return arguments.size() >= 7 ? take_page(arguments) : 2;
    }

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/shell/VideoWindow.qml")));
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    std::optional<FrameTimer> timer;
    if (!shots) {
        timer.emplace(window);
    }
    QMetaObject::invokeMethod(window, "openVideo",
                              Q_ARG(QVariant, QVariant(QUrl::fromLocalFile(arguments[2]))),
                              Q_ARG(QVariant, QVariant(QUrl())), Q_ARG(QVariant, QVariant(true)));
    if (!QTest::qWaitForWindowExposed(window)) {
        return 1;
    }
    const Stage stage = {
        .window = window,
        .page = find_type(window->contentItem(), QLatin1StringView("PlayerPage")),
        .mpv = find_type(window->contentItem(), QLatin1StringView("MpvItem")),
        .bar = find_type(window->contentItem(), QLatin1StringView("PlayerControlBar")),
        .choice = engine.singletonInstance<QObject*>(QStringLiteral("Niratan"),
                                                     QStringLiteral("InterfaceGlass")),
    };
    if (stage.page == nullptr || stage.mpv == nullptr || stage.bar == nullptr ||
        !QTest::qWaitFor([&] { return stage.mpv->property("loaded").toBool(); }, 15000)) {
        qCritical("the video did not load");
        return 1;
    }
    QTest::qWait(1500);
    std::printf("window %dx%d at %.2f, bar %.0fx%.0f, glass %s\n", window->width(),
                window->height(), window->effectiveDevicePixelRatio(), stage.bar->width(),
                stage.bar->height(),
                stage.bar->property("onGlass").toBool() ? "available" : "NOT available");
    std::printf("stored: style %d, slider %.3f\n", stage.choice->property("style").toInt(),
                stage.choice->property("tint").toDouble());
    if (panels) {
        take_panels(stage, arguments[3], arguments[4], arguments.mid(5));
    } else if (shots) {
        take_shots(stage, arguments[3], arguments[4], arguments.mid(5));
        take_motion(stage, arguments[3]);
    } else {
        measure(*timer, stage, arguments[3].toInt(), arguments[4].toInt());
    }
    std::fflush(stdout);
    // The window owns a WebEngine profile and an mpv core; ending the process
    // here keeps their teardown out of the measurement.
    std::_Exit(0);
}
