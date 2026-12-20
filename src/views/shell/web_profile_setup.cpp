// SPDX-License-Identifier: GPL-3.0-or-later

#include "web_profile_setup.h"

#include <QByteArray>
#include <QJSEngine>
#include <QWebEngineProfile>

#include "viewmodels/reader/reader_view_model.h"
#include "views/dictionary/audio_scheme_handler.h"
#include "views/dictionary/dictionary_media_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"

namespace niratan::ui {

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

void WebProfileSetup::prepare() {
    if (ready_) {
        return;
    }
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
