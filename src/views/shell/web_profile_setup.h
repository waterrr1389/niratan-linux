// SPDX-License-Identifier: GPL-3.0-or-later
//
// Sets up the default web profile for the views: installs the audio, dict and
// reader URL scheme handlers the dictionary documents and the chapter load
// from. Touching the profile starts Chromium's browser side, which costs far
// more than the bookshelf, so the shell calls prepare() once its first frame
// is shown, and again before anything that holds a web view is created;
// every call after the first returns at once.
//
// The schemes themselves are registered before the application object
// (register_popup_url_schemes, register_reader_url_schemes); this only
// installs the handlers. A scheme that already has a handler keeps it, so a
// test may install its own before loading a window.

#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace niratan::ui {

class WebProfileSetup : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)

   public:
    static WebProfileSetup* instance();
    static WebProfileSetup* create(QQmlEngine* engine, QJSEngine* js_engine);

    bool ready() const { return ready_; }

    // Loads the graphics driver library that prepare() needs off the GUI
    // thread, which shortens prepare(). Does nothing on other drivers than
    // NVIDIA's; prepare() never depends on it.
    Q_INVOKABLE void preload();
    // Installs the handlers on the default profile the first time.
    Q_INVOKABLE void prepare();

   signals:
    void readyChanged();

   private:
    explicit WebProfileSetup(QObject* parent = nullptr);

    bool ready_ = false;
};

}  // namespace niratan::ui
