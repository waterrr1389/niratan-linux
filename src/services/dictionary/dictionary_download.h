// SPDX-License-Identifier: GPL-3.0-or-later
//
// Core/DictionaryManager.swift: importRecommendedDictionaries,
// refreshAvailableDictionaryUpdates and updateDictionaries. Fetch index
// bytes or a temporary archive; the archive lives through its callback.

#pragma once

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>
#include <memory>

namespace niratan::dictionary {

class DictionaryDownload : public QObject {
   public:
    using BytesCallback = std::function<void(QByteArray bytes, QString error)>;
    // The temporary archive remains present while a callback or worker owns it.
    using Archive = std::shared_ptr<const QString>;
    using FileCallback = std::function<void(Archive path, QString error)>;

    explicit DictionaryDownload(QObject* parent = nullptr);
    void get(const QUrl& url, BytesCallback callback);
    void download(const QUrl& url, FileCallback callback);

   private:
    QNetworkAccessManager network_;
};

}  // namespace niratan::dictionary
