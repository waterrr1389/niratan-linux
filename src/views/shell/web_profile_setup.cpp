// SPDX-License-Identifier: GPL-3.0-or-later

#include "web_profile_setup.h"

#include <QByteArray>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJSEngine>
#include <QQuickWindow>
#include <QThreadPool>
#include <QWebEngineProfile>
#include <QWindow>
#include <rhi/qrhi.h>

#include <dlfcn.h>

#include "viewmodels/reader/reader_view_model.h"
#include "views/dictionary/audio_scheme_handler.h"
#include "views/dictionary/dictionary_media_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"

namespace niratan::ui {
namespace {

constexpr char kChromiumFlags[] = "QTWEBENGINE_CHROMIUM_FLAGS";

// Whether a window of the application draws with NVIDIA's own driver, which
// names itself so; Mesa's drivers for the same cards carry other names.
bool draws_with_nvidia_driver() {
    for (QWindow* window : QGuiApplication::topLevelWindows()) {
        const auto* quick = qobject_cast<QQuickWindow*>(window);
        const QRhi* rhi = quick != nullptr ? quick->rhi() : nullptr;
        if (rhi != nullptr && rhi->driverInfo().deviceName.startsWith("NVIDIA Corporation")) {
            return true;
        }
    }
    return false;
}

// With NVIDIA's driver, Qt WebEngine always has Chromium draw with Vulkan,
// but first brings up and discards a whole Vulkan device to see that it can,
// about a fifth of a second on the GUI thread. Naming the same choice in the
// flags skips that. Flags the user set are left as they are.
void choose_vulkan_on_nvidia() {
    if (qEnvironmentVariableIsSet(kChromiumFlags) || !draws_with_nvidia_driver()) {
        return;
    }
    // The library WebEngine's check would load; without it there is no Vulkan.
    if (dlopen("libvulkan.so.1", RTLD_NOW) == nullptr) {
        return;
    }
    qputenv(kChromiumFlags, "--enable-features=Vulkan --use-vulkan=native");
}

}  // namespace

WebProfileSetup::WebProfileSetup(QObject* parent) : QObject(parent) {}

WebProfileSetup* WebProfileSetup::instance() {
    static WebProfileSetup* setup = new WebProfileSetup();
    return setup;
}

WebProfileSetup* WebProfileSetup::create(QQmlEngine*, QJSEngine*) {
    WebProfileSetup* setup = instance();
    // The profile outlives every engine, and so does its set-up state.
    QJSEngine::setObjectOwnership(setup, QJSEngine::CppOwnership);
    return setup;
}

void WebProfileSetup::preload() {
    if (ready_ || !QFileInfo::exists(QStringLiteral("/proc/driver/nvidia/version"))) {
        return;
    }
    // The Vulkan loader opens and closes the driver's library around every
    // use, and each opening repeats the driver's start-up. The handle is kept
    // for the life of the process, so later uses find it loaded.
    QThreadPool::globalInstance()->start([] { dlopen("libGLX_nvidia.so.0", RTLD_NOW); });
}

void WebProfileSetup::prepare() {
    if (ready_) {
        return;
    }
    choose_vulkan_on_nvidia();
    QWebEngineProfile* profile = QWebEngineProfile::defaultProfile();
    if (profile->urlSchemeHandler(QByteArrayLiteral("audio")) == nullptr) {
        profile->installUrlSchemeHandler(QByteArrayLiteral("audio"),
                                         new AudioSchemeHandler(profile));
    }
    if (profile->urlSchemeHandler(QByteArrayLiteral("dict")) == nullptr) {
        profile->installUrlSchemeHandler(QByteArrayLiteral("dict"),
                                         new DictionaryMediaSchemeHandler(profile));
    }
    if (profile->urlSchemeHandler(QByteArrayLiteral("reader")) == nullptr) {
        auto* reader_handler = new ReaderSchemeHandler(profile);
        reader_handler->set_view_model(viewmodels::ReaderViewModel::instance());
        profile->installUrlSchemeHandler(QByteArrayLiteral("reader"), reader_handler);
    }
    ready_ = true;
    emit readyChanged();
}

}  // namespace niratan::ui
