// SPDX-License-Identifier: GPL-3.0-or-later

#include "running_copy.h"

#include <QDeadlineTimer>
#include <QLocalSocket>
#include <QStandardPaths>
#include <QThread>

#include <cerrno>
#include <system_error>
#include <utility>

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace niratan::desktop {
namespace {

constexpr char kAnswer[] = "shown\n";
constexpr qint64 kMaxRequest = 4096;
// How long one connection is waited on before the claim is tried again.
constexpr int kAttemptMs = 200;

}  // namespace

RunningCopy::RunningCopy(std::filesystem::path data_root, QObject* parent)
    : QObject(parent), data_root_(std::move(data_root)) {}

RunningCopy::~RunningCopy() {
    stop_answering();
    if (folder_ >= 0) {
        ::close(folder_);
    }
}

RunningCopy::Start RunningCopy::start(const QByteArray& activation_token,
                                      std::chrono::milliseconds patience) {
    std::error_code ignored;
    std::filesystem::create_directories(data_root_, ignored);
    // Closed on exec: a helper process must not keep the claim after a crash.
    folder_ = ::open(data_root_.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    struct stat folder{};
    if (folder_ < 0 || ::fstat(folder_, &folder) != 0) {
        return Start::first;
    }
    socket_ = QStringLiteral("%1/niratan-%2-%3")
                  .arg(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation))
                  .arg(folder.st_dev)
                  .arg(folder.st_ino);

    const QDeadlineTimer deadline(patience);
    QLocalSocket socket;
    do {
        if (claim()) {
            answer_requests();
            return Start::first;
        }
        if (socket.state() == QLocalSocket::UnconnectedState) {
            socket.connectToServer(socket_);
            if (!socket.waitForConnected(kAttemptMs)) {
                socket.abort();
                QThread::msleep(kAttemptMs / 4);
                continue;
            }
            socket.write(activation_token + '\n');
            socket.flush();
        }
        if (socket.waitForReadyRead(kAttemptMs) || socket.canReadLine()) {
            if (socket.readLine() == kAnswer) {
                return Start::handed_over;
            }
            socket.abort();
        }
    } while (!deadline.hasExpired());
    return Start::no_answer;
}

bool RunningCopy::claim() {
    return ::flock(folder_, LOCK_EX | LOCK_NB) == 0 || errno != EWOULDBLOCK;
}

void RunningCopy::answer_requests() {
    // The claim is ours, so a socket still there is one a crash left.
    QLocalServer::removeServer(socket_);
    server_ = std::make_unique<QLocalServer>();
    server_->setSocketOptions(QLocalServer::UserAccessOption);
    connect(server_.get(), &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket* socket = server_->nextPendingConnection()) {
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            const auto answer = [this, socket] {
                if (!socket->canReadLine()) {
                    if (socket->bytesAvailable() > kMaxRequest) {
                        socket->abort();
                    }
                    return;
                }
                emit shown_again(socket->readLine().trimmed());
                socket->write(kAnswer);
                socket->disconnectFromServer();
            };
            connect(socket, &QLocalSocket::readyRead, this, answer);
            answer();
        }
    });
    if (!server_->listen(socket_)) {
        qWarning("A second start cannot reach this copy: %s", qPrintable(server_->errorString()));
    }
}

void RunningCopy::stop_answering() {
    server_.reset();
}

}  // namespace niratan::desktop
