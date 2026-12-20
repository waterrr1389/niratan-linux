// SPDX-License-Identifier: GPL-3.0-or-later

#include "dictionary_download.h"

#include <QFile>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTemporaryFile>

#include <memory>
#include <utility>

namespace niratan::dictionary {
namespace {

bool web_url(const QUrl& url) {
    return url.isValid() && !url.host().isEmpty() &&
        (url.scheme() == QStringLiteral("https") || url.scheme() == QStringLiteral("http"));
}

QNetworkRequest request_for(const QUrl& url) {
    QNetworkRequest request(url);
    request.setTransferTimeout();
    return request;
}

}  // namespace

DictionaryDownload::DictionaryDownload(QObject* parent) : QObject(parent) {}

void DictionaryDownload::get(const QUrl& url, BytesCallback callback) {
    if (!web_url(url)) {
        callback({}, tr("Invalid download URL"));
        return;
    }
    auto* reply = network_.get(request_for(url));
    connect(reply, &QNetworkReply::finished, this, [reply, callback = std::move(callback)] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            callback({}, reply->errorString());
        } else {
            callback(reply->readAll(), {});
        }
    });
}

void DictionaryDownload::download(const QUrl& url, FileCallback callback) {
    if (!web_url(url)) {
        callback({}, tr("Invalid download URL"));
        return;
    }
    auto file = std::make_shared<QTemporaryFile>();
    if (!file->open()) {
        callback({}, file->errorString());
        return;
    }
    auto* reply = network_.get(request_for(url));
    auto error = std::make_shared<QString>();
    const auto copy = [reply, file, error] {
        while (error->isEmpty() && reply->bytesAvailable() > 0) {
            const auto bytes = reply->read(64 * 1024);
            if (bytes.isEmpty()) {
                break;
            }
            if (file->write(bytes) != bytes.size()) {
                *error = file->errorString();
            }
        }
    };
    connect(reply, &QNetworkReply::readyRead, this, copy);
    connect(reply, &QNetworkReply::finished, this,
            [reply, file, error, copy, callback = std::move(callback)] {
                reply->deleteLater();
                copy();
                if (!error->isEmpty()) {
                    callback({}, *error);
                } else if (reply->error() != QNetworkReply::NoError) {
                    callback({}, reply->errorString());
                } else if (!file->flush()) {
                    callback({}, file->errorString());
                } else {
                    Archive archive(new QString(file->fileName()), [](const QString* path) {
                        QFile::remove(*path);
                        delete path;
                    });
                    file->setAutoRemove(false);
                    file->close();
                    callback(std::move(archive), {});
                }
            });
}

}  // namespace niratan::dictionary
