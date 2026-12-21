// SPDX-License-Identifier: GPL-3.0-or-later
//
// A local stand-in for Jiten's API: answers GET requests by path, without the
// query except for a later page's "?offset=N", and records them with their key.

#pragma once

#include <QByteArray>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QPointer>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>
#include <functional>
#include <utility>

namespace niratan::test {

struct JitenStub {
    struct Request {
        QString path;
        QUrlQuery query;
        QByteArray key;
    };

    QTcpServer server;
    QList<Request> requests;
    // Every key but this one is refused by the account endpoint.
    QByteArray valid_key = "ak_valid";
    QHash<QString, QByteArray> replies;
    // Answers every request with this status when set.
    int status = 0;
    // Answers to this path wait for release().
    QString held_path;

    JitenStub() {
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
            while (auto* socket = server.nextPendingConnection()) {
                QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                QObject::connect(socket, &QTcpSocket::readyRead, socket,
                                 [this, socket, raw = QByteArray()]() mutable {
                                     raw += socket->readAll();
                                     if (raw.contains("\r\n\r\n")) {
                                         answer(socket, std::exchange(raw, {}));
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

    void release() {
        held_path.clear();
        for (const auto& send : std::exchange(held_, {})) {
            send();
        }
    }

   private:
    QList<std::function<void()>> held_;

    void answer(QTcpSocket* socket, const QByteArray& raw) {
        const QUrl url(QString::fromLatin1(raw.split(' ').at(1)));
        QByteArray key;
        for (const auto& line : raw.split('\n')) {
            if (line.toLower().startsWith("x-api-key:")) {
                key = line.mid(10).trimmed();
            }
        }
        const QUrlQuery query(url);
        requests.append({url.path().mid(1), query, key});
        QString name = url.path().mid(1);
        if (const QString offset = query.queryItemValue("offset"); offset.toInt() > 0) {
            name += QStringLiteral("?offset=") + offset;
        }
        const bool account = url.path().startsWith("/user/");
        const int code = status != 0 ? status : account && key != valid_key ? 401 : 200;
        const QByteArray body = code == 200 ? replies.value(name, "{}") : "{}";
        const auto send = [socket = QPointer(socket), code, body] {
            if (socket) {
                socket->write("HTTP/1.1 " + QByteArray::number(code) +
                              " X\r\nContent-Type: application/json\r\nContent-Length: " +
                              QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" +
                              body);
                socket->disconnectFromHost();
            }
        };
        if (name == held_path) {
            held_.append(send);
        } else {
            send();
        }
    }
};

}  // namespace niratan::test
