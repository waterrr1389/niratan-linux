// SPDX-License-Identifier: GPL-3.0-or-later

#include "jimaku_site.h"

#include <utility>

#include "services/jimaku/jimaku_account.h"
#include "services/subtitles/account_site.h"

namespace niratan::jimaku {
namespace {

using Kind = subtitles::Entry::Kind;

subtitles::Entry shown(const Entry& entry) {
    return {
        .id = QString::number(entry.id),
        .name = entry.name,
        .other_names = {entry.japanese_name, entry.english_name},
        .year = {},
        .page_url = Client::page_url(entry.id),
        .kind = entry.movie ? Kind::film
            : entry.anime   ? Kind::anime
                            : Kind::live_action,
        .season = {},
        .episode = {},
        .shared_title = false,
    };
}

subtitles::SiteFile shown(const RemoteFile& file) {
    subtitles::SiteFile result{
        .name = file.name,
        .address = file.url,
        .size = file.size,
        .kind = subtitles::kind_of(file.name),
        .facts = subtitles::facts_of(file.name),
        .contents = {},
    };
    if (result.kind == subtitles::FileKind::text) {
        result.contents.append(subtitles::season_file(file.name));
    }
    return result;
}

class JimakuSite : public subtitles::AccountSite<Account> {
   public:
    QString name() const override { return QStringLiteral("Jimaku"); }
    QString language() const override { return QStringLiteral("ja"); }
    bool by_season() const override { return false; }

    subtitles::VideoName read_video(const QString& path) const override {
        const QString title = subtitles::season_title(path);
        return {.title = title,
                .label = title,
                .may_search = true,
                .wanted = subtitles::wanted_for(path, language())};
    }

    void know_entry(subtitles::Wanted& wanted, const subtitles::Entry& entry) const override {
        subtitles::know_entry(wanted, QStringList{entry.name} + entry.other_names);
    }

    std::optional<subtitles::Remembered> remembered(const QString& title) const override {
        const auto saved = account().store().remembered(title);
        if (!saved) {
            return std::nullopt;
        }
        subtitles::Remembered result;
        result.entry.id = QString::number(saved->entry);
        result.release = saved->release;
        return result;
    }

    void remember(const QString& title, const subtitles::Remembered& remembered) override {
        account().store().remember(
            title, {.entry = remembered.entry.id.toInt(), .release = remembered.release});
    }

    QList<subtitles::SeasonFile> read_pack(const subtitles::SiteFile& pack,
                                           const QStringList& names) const override {
        QList<subtitles::SeasonFile> files;
        for (const auto& name : names) {
            files.append(subtitles::season_file(name, pack.name));
        }
        return files;
    }

    void find(const subtitles::Search& search, QObject* context,
              Callback<subtitles::Found> callback) override {
        account().client().find(
            search.title, context,
            [search, callback = std::move(callback)](const Answer<QList<Entry>>& answer) {
                if (!answer.value) {
                    callback({.value = std::nullopt, .failure = answer.failure});
                    return;
                }
                subtitles::Found found;
                for (const auto& entry : *answer.value) {
                    found.entries.append(shown(entry));
                }
                if (!search.file_name.isEmpty()) {
                    found.certain = entry_named(*answer.value, search.title, search.year);
                }
                callback({.value = std::move(found), .failure = Failure::none});
            });
    }

    void reopen(const subtitles::Entry& entry, QObject* context,
                Callback<subtitles::Entry> callback) override {
        account().client().entry(entry.id.toInt(), context,
                                 [callback = std::move(callback)](const Answer<Entry>& answer) {
                                     callback({.value = answer.value
                                                   ? std::optional(shown(*answer.value))
                                                   : std::nullopt,
                                               .failure = answer.failure});
                                 });
    }

    void files(const subtitles::Entry& entry, const subtitles::Scope& scope, QObject* context,
               Callback<QList<subtitles::SiteFile>> callback, Patience patience) override {
        account().client().files(
            entry.id.toInt(), scope.episode, context,
            [callback = std::move(callback)](const Answer<QList<RemoteFile>>& answer) {
                if (!answer.value) {
                    callback({.value = std::nullopt, .failure = answer.failure});
                    return;
                }
                QList<subtitles::SiteFile> files;
                for (const auto& file : *answer.value) {
                    files.append(shown(file));
                }
                callback({.value = std::move(files), .failure = Failure::none});
            },
            patience);
    }

    void download(const subtitles::SiteFile& file, QObject* context,
                  Callback<subtitles::Downloaded> callback, Patience patience) override {
        const bool pack = file.kind == subtitles::FileKind::pack;
        account().client().download(
            {.name = file.name, .url = file.address, .size = file.size}, context,
            [name = file.name, pack,
             callback = std::move(callback)](const Answer<QByteArray>& answer) {
                if (!answer.value) {
                    callback({.value = std::nullopt, .failure = answer.failure});
                    return;
                }
                callback({.value = subtitles::Downloaded{name, *answer.value, pack},
                          .failure = Failure::none});
            },
            patience);
    }
};

}  // namespace

std::unique_ptr<subtitles::Site> make_site() {
    return std::make_unique<JimakuSite>();
}

}  // namespace niratan::jimaku
