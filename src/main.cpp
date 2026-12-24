// SPDX-License-Identifier: GPL-3.0-or-later

#include <QGuiApplication>
#include <QDesktopServices>

#include <clocale>
#include <QFont>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QQuickStyle>
#include <QStyleHints>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include "services/desktop/running_copy.h"
#include "services/jimaku/jimaku_account.h"
#include "services/jiten/jiten_account.h"
#include "services/storage/app_roots.h"
#include "services/subdl/subdl_account.h"
#include "viewmodels/anki/anki_queue_backend.h"
#include "viewmodels/reader/reader_view_model.h"
#include "viewmodels/sync/sync_settings_view_model.h"
#include "views/dictionary/audio_scheme_handler.h"
#include "views/motion/wheel_glide.h"
#include "views/reader/reader_scheme_handler.h"
#include "views/shell/raise_window.h"
#include "views/shell/web_profile_setup.h"

namespace {

// Debug override of the desktop appearance; not a stored setting.
void apply_debug_color_scheme() {
    const QByteArray requested = qgetenv("NIRATAN_THEME");
    if (requested == "light") {
        QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
    } else if (requested == "dark") {
        QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
    }
}

// Inter for Latin text with Noto Sans CJK JP named next so Han characters take
// their Japanese forms. Hinting is off so glyph shapes and spacing stay those
// of the outlines.
void apply_interface_font() {
    QFontDatabase::addApplicationFont(QStringLiteral(":/niratan/fonts/InterVariable.ttf"));
    QFont font;
    font.setFamilies({QStringLiteral("Inter Variable"), QStringLiteral("Noto Sans CJK JP")});
    font.setPixelSize(13);
    font.setHintingPreference(QFont::PreferNoHinting);
    QGuiApplication::setFont(font);
}

}  // namespace

int main(int argc, char* argv[]) {
    // Qt takes the launch's activation token out of the environment.
    const QByteArray activation_token = qgetenv("XDG_ACTIVATION_TOKEN");
    // The video surface renders libmpv into a QQuickFramebufferObject, which
    // needs the OpenGL RHI backend. Headless platforms have no GL context, so
    // the choice only applies when a real windowing system is in use, and the
    // user may override it.
    const QByteArray platform = qgetenv("QT_QPA_PLATFORM");
    const bool headless = platform == "offscreen" || platform == "minimal" || platform == "vnc";
    if (!headless && !qEnvironmentVariableIsSet("QSG_RHI_BACKEND")) {
        qputenv("QSG_RHI_BACKEND", "opengl");
    }
    // The desktop's own platform themes draw file dialogs with Qt Widgets,
    // which a QGuiApplication lacks, so Qt falls back to its own dialog; that
    // one never proposes a name for a file still to be created. The portal
    // theme asks the desktop for its native dialog over D-Bus instead. A
    // theme the user sets keeps priority.
    if (!headless && !qEnvironmentVariableIsSet("QT_QPA_PLATFORMTHEME")) {
        qputenv("QT_QPA_PLATFORMTHEME", "xdgdesktopportal");
    }
    niratan::ui::register_popup_url_schemes();
    niratan::ui::register_reader_url_schemes();
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    // The frameless windows' rounded corners are transparent pixels, which
    // only composite with an alpha channel in the window's surface.
    if (QGuiApplication::platformName() != QLatin1String("offscreen")) {
        QQuickWindow::setDefaultAlphaBuffer(true);
    }
    // libmpv rejects a non-C numeric locale; Qt keeps its own locale for
    // formatting, so pinning the C library's numeric locale is safe.
    std::setlocale(LC_NUMERIC, "C");
    QGuiApplication::setApplicationName("Niratan");
    QGuiApplication::setApplicationVersion(NIRATAN_VERSION);
    QGuiApplication::setOrganizationName("niratan");
    // Wayland compositors match the window to niratan.desktop for its icon
    // and taskbar entry.
    QGuiApplication::setDesktopFileName("niratan");
    // Qt Quick flicks wheelScrollLines * 24 px per wheel notch, which reads as
    // slow next to native lists; triple the desktop's setting for every view.
    QGuiApplication::styleHints()->setWheelScrollLines(
        3 * QGuiApplication::styleHints()->wheelScrollLines());
    niratan::ui::install_wheel_glide(app);
    apply_interface_font();

    // Controls are drawn by the Niratan style rather than by the desktop's style.
    QQuickStyle::setStyle("NiratanStyle");
    apply_debug_color_scheme();

    // Before anything reads or writes the data folder or takes a port. Never
    // destroyed: the folder stays claimed until the process has ended.
    using niratan::desktop::RunningCopy;
    static auto& running_copy = *new RunningCopy(niratan::storage::data_root());
    switch (running_copy.start(activation_token)) {
        case RunningCopy::Start::first:
            break;
        case RunningCopy::Start::handed_over:
            return 0;
        case RunningCopy::Start::no_answer: {
            qCritical("Niratan is already running with this data folder but does not respond.");
            QQmlApplicationEngine message;
            message.loadFromModule("Niratan", "NoAnswerWindow");
            if (!message.rootObjects().isEmpty()) {
                app.exec();
            }
            return 1;
        }
    }
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &running_copy,
                     &RunningCopy::stop_answering);

    const bool theme_preview = qEnvironmentVariableIsSet("NIRATAN_THEME_PREVIEW");

    // The reader model exists from start to exit; the reader scheme handler
    // reads the open book through it.
    niratan::viewmodels::ReaderViewModel::instance();
    niratan::viewmodels::SyncSettingsViewModel::instance(&QDesktopServices::openUrl);
    // The offline Anki queue lives from start to exit, so queued notes go out
    // with no popup open, and outlives the engine's views.
    const auto anki_queue = niratan::viewmodels::AnkiQueueBackend::shared();
    anki_queue->start();
    // An API key being checked is saved even when its page has been left.
    const auto jiten_account = niratan::jiten::Account::shared();
    const auto jimaku_account = niratan::jimaku::Account::shared();
    const auto subdl_account = niratan::subdl::Account::shared();
    // MainWindow sets up the web profile after its first frame, so the
    // bookshelf shows before Chromium starts. The preview sheets hold web
    // views from their first frame and need it now.
    if (theme_preview) {
        niratan::ui::WebProfileSetup::instance()->prepare();
    }

    QQmlApplicationEngine engine;
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    const QByteArray preview = qgetenv("NIRATAN_THEME_PREVIEW");
    if (preview == "kit" || preview == "kit-end") {
        // The control kit's sample sheet in a window of the default size;
        // kit-end shows both of its panels scrolled to the end.
        const QByteArray scrolled = preview == "kit-end" ? "true" : "false";
        engine.loadData("import QtQuick\nimport QtQuick.Controls\nimport Niratan\n"
                        "ApplicationWindow {\n"
                        "    visible: true\n"
                        "    width: 960\n"
                        "    height: 640\n"
                        "    title: \"Niratan control kit\"\n"
                        "    ControlKitSheet { anchors.fill: parent; scrolledToEnd: " +
                        scrolled + " }\n}\n");
    } else if (preview == "player") {
        // The playback chrome sheet: the real player components with demo
        // values, for renders on platforms without OpenGL for libmpv.
        engine.loadData("import QtQuick\nimport QtQuick.Controls\nimport Niratan\n"
                        "ApplicationWindow {\n"
                        "    visible: true\n"
                        "    width: 1600\n"
                        "    height: 1000\n"
                        "    title: \"Niratan player chrome\"\n"
                        "    PlayerChromeSheet { anchors.fill: parent }\n}\n");
    } else if (preview == "lookup") {
        // The lookup surface and the mining toast with demo states, for renders
        // without a live reader selection or AnkiConnect.
        engine.loadData("import QtQuick\nimport QtQuick.Controls\nimport Niratan\n"
                        "ApplicationWindow {\n"
                        "    visible: true\n"
                        "    width: 960\n"
                        "    height: 640\n"
                        "    title: \"Niratan lookup and toast\"\n"
                        "    LookupToastSheet { anchors.fill: parent }\n}\n");
    } else if (preview == "subtitles" || preview == "season") {
        // The states of a subtitle search and of an API key's settings, or
        // those of a season's download.
        const QByteArray sheet =
            preview == "season" ? "SeasonSubtitlesSheet" : "SubtitleSearchSheet";
        engine.loadData("import QtQuick\nimport QtQuick.Controls\nimport Niratan\n"
                        "ApplicationWindow {\n"
                        "    visible: true\n"
                        "    width: 2040\n"
                        "    height: 1900\n"
                        "    title: \"Niratan subtitle search\"\n"
                        "    " +
                        sheet + " { anchors.fill: parent }\n}\n");
    } else {
        engine.loadFromModule("Niratan", theme_preview ? "ThemePreview" : "MainWindow");
    }

    QObject::connect(&running_copy, &RunningCopy::shown_again, &engine,
                     [&engine](const QByteArray& token) {
                         if (auto* window = qobject_cast<QWindow*>(engine.rootObjects().value(0))) {
                             niratan::ui::raise_window(window, token);
                         }
                     });
    return app.exec();
}
