// SPDX-License-Identifier: GPL-3.0-or-later
//
// A local stand-in for SubDL, built on the one for Jimaku. The replies have the
// shape SubDL documents; none was recorded from the real site.

#pragma once

#include "../jimaku/jimaku_stub.h"
#include "../support/file_io.h"
#include "../support/zip_archive.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <string>
#include <utility>
#include <vector>

#include "services/profiles/profile_repository.h"

namespace niratan::test {

struct SubdlStub : JimakuStub {
    SubdlStub() { valid_key = "Bearer valid"; }

    static QString download_path(const QString& id) {
        return QStringLiteral("/api/v2/subtitles/%1/download").arg(id);
    }

    static QByteArray json(const QJsonObject& object) {
        return QJsonDocument(object).toJson(QJsonDocument::Compact);
    }

    // The zip of one subtitle or of a pack.
    static QByteArray zip(const std::vector<std::pair<QByteArray, QByteArray>>& entries) {
        const QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("p.zip"));
        std::vector<std::pair<const char*, std::string_view>> views;
        for (const auto& [name, bytes] : entries) {
            views.emplace_back(name.constData(), std::string_view(bytes));
        }
        write_zip(path.toStdString(), views);
        return read_file(path);
    }

    static QJsonObject work(int id, const QString& name, int year, const QString& type = "tv") {
        return {{"sd_id", id}, {"name", name}, {"year", year}, {"type", type}};
    }

    // What SubDL answers for a file name and for a title.
    void set_works(const QJsonObject& match, const QJsonArray& by_title) {
        replies.insert("/api/v2/files/search",
                       {json({{"status", true},
                              {"match", match.isEmpty() ? QJsonValue() : QJsonValue(match)},
                              {"results", match.isEmpty() ? QJsonArray() : QJsonArray{match}},
                              {"subtitles", QJsonArray()}})});
        replies.insert("/api/v2/movies/search", {json({{"results", by_title}})});
    }

    // One subtitle, whose only file is an .srt unless `files` names others.
    static QJsonObject subtitle(const QString& id, const QString& release,
                                const QStringList& files = {}) {
        QJsonArray inside;
        for (const auto& file : files.isEmpty() ? QStringList{release + ".srt"} : files) {
            inside.append(QJsonObject{{"name", file}, {"language", "EN"}, {"format", "srt"}});
        }
        return {{"n_id", id},
                {"release_name", release},
                {"lang", "english"},
                {"language", "EN"},
                {"hi", false},
                {"full_season", files.size() > 1},
                {"unpack_files", inside}};
    }

    void set_subtitles(const QJsonArray& list) {
        replies.insert("/api/v2/subtitles/search", {json({{"status", true}, {"subtitles", list}})});
    }
};

// Makes a new profile of the language the active one.
inline bool use_profile(profiles::ContentLanguage language) {
    auto repository = profiles::ProfileRepository::at_data_root();
    const auto created = repository->create_profile("Other", language, std::nullopt);
    return created.profile && !repository->set_active_profile(created.profile->id);
}

}  // namespace niratan::test
