// SPDX-License-Identifier: GPL-3.0-or-later
//
// audio://?url=<encoded audio URL>, built by the popup: the handler fetches that
// URL with a 5 second localhost / 4 second other timeout and answers with the
// body as application/json, whatever the HTTP status. Only http and https targets
// are fetched, because QNetworkAccessManager would happily read a file URL.
// The Local source's stored URL names the media server's usual port; it is
// fetched from the port the server got.
//
// register_popup_url_schemes registers the popup's audio:, dict: and popup:
// schemes and must run before QGuiApplication is created, as Qt requires for
// custom schemes. The audio scheme is secure, fetchable and CORS enabled so the
// popup document may use fetch on it.

#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QWebEngineUrlSchemeHandler>

namespace niratan::ui {

void register_popup_url_schemes();

class AudioSchemeHandler : public QWebEngineUrlSchemeHandler {
    Q_OBJECT

   public:
    explicit AudioSchemeHandler(QObject* parent = nullptr);

    void requestStarted(QWebEngineUrlRequestJob* job) override;

   private:
    QNetworkAccessManager network_;
};

}  // namespace niratan::ui
