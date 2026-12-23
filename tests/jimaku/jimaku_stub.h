// SPDX-License-Identifier: GPL-3.0-or-later
//
// A local stand-in for Jimaku. It answers by "path?query" or else by path, and
// 404 to the rest. An API request without the valid key gets 401, a download
// only when files_need_key is set. Every request is recorded with its key.

#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QPointer>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>

#include <algorithm>

namespace niratan::test {

struct JimakuStub {
    struct Reply {
        QByteArray body;
        int status = 200;
        QByteArray headers = {};
    };
    struct Request {
        QString path;
        QByteArray key;
        QByteArray raw;
    };

    QTcpServer server;
    QByteArray valid_key = "valid";
    bool files_need_key = false;
    QHash<QString, Reply> replies;
    // Answered first, one per API request.
    QList<Reply> next;
    // Requests for this path get no answer.
    QString held;
    QList<Request> requests;
    // As the site does, takes `burst` API requests at once and then one more
    // every `refill` milliseconds, and refuses the rest; 0 takes them all.
    int burst = 0;
    int refill = 0;
    int refused = 0;

    JimakuStub() {
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
            while (auto* socket = server.nextPendingConnection()) {
                QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                QObject::connect(socket, &QTcpSocket::readyRead, socket,
                                 [this, socket, raw = QByteArray()]() mutable {
                                     raw += socket->readAll();
                                     if (raw.endsWith("\r\n\r\n")) {
                                         answer(socket, raw);
                                         raw.clear();
                                     }
                                 });
            }
        });
        server.listen(QHostAddress::LocalHost);
    }

    QString url() const { return QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()); }

    int count(const QString& path) const {
        return int(std::ranges::count(requests, path, &Request::path));
    }

    // One entry of a files reply; the address is the one the real site gives.
    QByteArray file(const QByteArray& name) const {
        return R"({"name":")" + name + R"(","url":")" + url().toUtf8() + "/entry/7/download/" +
            QUrl::toPercentEncoding(QString::fromUtf8(name)) +
            R"(","size":100,"last_modified":"2026-01-01T00:00:00Z"})";
    }

    void set_files(const QList<QByteArray>& names, const QByteArray& body) {
        QByteArrayList list;
        for (const auto& name : names) {
            list.append(file(name));
            replies.insert("/entry/7/download/" + QString::fromUtf8(name), {body});
        }
        replies.insert("/api/entries/7/files", {"[" + list.join(',') + "]"});
    }

   private:
    QElapsedTimer clock_;
    // When the requests taken so far are paid off.
    double paid_at_ = 0;

    Reply limited(Reply reply) {
        if (!clock_.isValid()) {
            clock_.start();
        }
        const double now = double(clock_.elapsed());
        const double after = std::max(paid_at_, now) + refill;
        const int remaining = burst - int((after - now) / refill);
        if (remaining < 0) {
            ++refused;
            reply = {"{}", 429, {}};
        } else {
            paid_at_ = after;
        }
        reply.headers +=
            "x-ratelimit-remaining: " + QByteArray::number(std::max(0, remaining)) + "\r\n";
        if (remaining <= 0) {
            reply.headers += "x-ratelimit-reset-after: " +
                QByteArray::number((after - burst * refill) > now ? refill / 1000.0 + 0.002
                                                                  : refill / 1000.0) +
                "\r\n";
        }
        return reply;
    }

    void answer(QTcpSocket* socket, const QByteArray& raw) {
        const QUrl url(QString::fromLatin1(raw.split(' ').at(1)));
        const QString path = url.path(QUrl::FullyDecoded);
        QByteArray key;
        for (const auto& line : raw.split('\n')) {
            if (line.toLower().startsWith("authorization:")) {
                key = line.mid(14).trimmed();
            }
        }
        requests.append({path, key, raw});
        if (path == held) {
            return;
        }
        const bool api = path.startsWith("/api/");
        Reply reply{"{}", 404, {}};
        if ((api || files_need_key) && key != valid_key) {
            reply = {R"({"error":"unauthorized","code":7})", 401, {}};
        } else if (api && !next.isEmpty()) {
            reply = next.takeFirst();
        } else {
            reply = replies.value(path + '?' + url.query(QUrl::FullyDecoded),
                                  replies.value(path, reply));
        }
        if (api && burst > 0) {
            reply = limited(reply);
        }
        socket->write("HTTP/1.1 " + QByteArray::number(reply.status) + " X\r\n" + reply.headers +
                      "Content-Length: " + QByteArray::number(reply.body.size()) +
                      "\r\nConnection: close\r\n\r\n" + reply.body);
        socket->disconnectFromHost();
    }
};

}  // namespace niratan::test
