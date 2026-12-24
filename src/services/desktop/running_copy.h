// SPDX-License-Identifier: GPL-3.0-or-later
//
// Keeps a data folder to one running copy of the application. A second start
// asks the running copy to show itself instead.
//
// The claim is an flock on the data folder itself, so it follows the folder
// whatever path or binary leads to it, writes nothing, and ends with the
// process however that ends. A folder that is missing is created. Where the
// folder cannot be locked (no home, a filesystem without locks) the copy runs
// unclaimed rather than not at all.
//
// The request goes over a socket in the user's runtime directory, named after
// the folder's device and inode. It is one line, the launch's activation
// token (maybe empty), answered with one line once the running copy's event
// loop has handled it.

#pragma once

#include <QByteArray>
#include <QLocalServer>
#include <QObject>
#include <QString>

#include <chrono>
#include <filesystem>
#include <memory>

namespace niratan::desktop {

class RunningCopy : public QObject {
    Q_OBJECT

   public:
    enum class Start {
        first,        // The folder is this process's until this object goes.
        handed_over,  // The running copy has been told; this process ends.
        no_answer,    // Another copy holds the folder and did not answer.
    };

    explicit RunningCopy(std::filesystem::path data_root, QObject* parent = nullptr);
    ~RunningCopy() override;

    // Blocks up to `patience` while another copy starts, closes or answers. A
    // copy that closes meanwhile leaves the folder to this one.
    Start start(const QByteArray& activation_token,
                std::chrono::milliseconds patience = std::chrono::seconds(10));

    // For a copy that is closing: it answers no more but keeps the folder.
    void stop_answering();

   signals:
    void shown_again(const QByteArray& activation_token);

   private:
    bool claim();
    void answer_requests();

    std::filesystem::path data_root_;
    int folder_ = -1;
    QString socket_;
    std::unique_ptr<QLocalServer> server_;
};

}  // namespace niratan::desktop
