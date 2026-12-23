// SPDX-License-Identifier: GPL-3.0-or-later

#include "jimaku_search_view_model.h"

#include <QLocale>
#include <QVariantMap>

#include <algorithm>
#include <chrono>
#include <utility>

#include "jimaku_account_view_model.h"
#include "services/subtitles/subtitle_install.h"
#include "subtitle_texts.h"

namespace niratan::viewmodels {

using jimaku::Answer;
using jimaku::RemoteFile;
using subtitles::FileKind;
using subtitles::Match;
using subtitles::Problem;

namespace {

// The episode is stepped through one click at a time.
constexpr auto kEpisodePause = std::chrono::milliseconds(400);

}  // namespace

JimakuSearchViewModel::JimakuSearchViewModel(QObject* parent) : JimakuTitleViewModel(parent) {
    episode_timer_.setSingleShot(true);
    episode_timer_.setInterval(kEpisodePause);
    connect(&episode_timer_, &QTimer::timeout, this, &JimakuSearchViewModel::ask_for_episode);
}

void JimakuSearchViewModel::requests_ended() {
    episode_timer_.stop();
    if (downloading_row_ >= 0 || !download_error_.isEmpty()) {
        end_download({});
    }
}

void JimakuSearchViewModel::open(const QUrl& video, double duration) {
    close();
    video_ = video;
    duration_ = duration;
    wanted_ = subtitles::wanted_for(video.toLocalFile(), kJimakuLanguage);
    find_title(subtitles::season_title(video.toLocalFile()), wanted_.year);
}

void JimakuSearchViewModel::close() {
    end_requests();
    video_.clear();
    duration_ = 0;
    wanted_ = {};
    remote_files_.clear();
    episode_files_.clear();
    show_all_ = false;
    leavePack();
    forget_title();
}

void JimakuSearchViewModel::entry_replaced() {
    show_all_ = false;
    leavePack();
}

void JimakuSearchViewModel::load_files() {
    remote_files_.clear();
    episode_files_.clear();
    build_rows();
    ask_for_files([this](QList<RemoteFile> files) {
        remote_files_ = std::move(files);
        build_rows();
        ask_for_episode();
        set_state(QStringLiteral("files"));
    });
}

// The names settle most episodes; Jimaku is asked only when they do not.
void JimakuSearchViewModel::ask_for_episode() {
    if (!wanted().episode || !entry()) {
        return;
    }
    QStringList all;
    for (const auto& file : remote_files_) {
        all.append(file.name);
    }
    const auto found = subtitles::match_files(all, wanted());
    if (found.match == Match::none ||
        (found.match == Match::exact && !subtitles::numbering_unclear(all))) {
        return;
    }
    account().client().files(entry()->id, wanted_.episode, context(),
                             [this](const Answer<QList<RemoteFile>>& answer) {
                                 // Without an answer the names alone still hold.
                                 if (answer.value) {
                                     take_episode_files(*answer.value);
                                 }
                             });
}

void JimakuSearchViewModel::take_episode_files(const QList<RemoteFile>& files) {
    for (qsizetype index = 0; index < remote_files_.size(); ++index) {
        if (files.contains(remote_files_.at(index))) {
            episode_files_.insert(index);
        }
    }
    build_rows();
}

void JimakuSearchViewModel::setEpisode(int episode) {
    const auto chosen = episode < 0 ? std::nullopt : std::optional(episode);
    if (wanted_.episode == chosen || downloading_row_ >= 0) {
        return;
    }
    wanted_.episode = chosen;
    if (state() == QStringLiteral("files")) {
        end_requests();
        episode_timer_.start();
    }
    episode_files_.clear();
    build_rows();
}

void JimakuSearchViewModel::setShowAll(bool all) {
    if (show_all_ != all && downloading_row_ < 0) {
        show_all_ = all;
        build_rows();
    }
}

void JimakuSearchViewModel::leavePack() {
    pack_files_.reset();
    pack_name_.clear();
    build_rows();
}

QStringList JimakuSearchViewModel::names() const {
    if (pack_files_) {
        return pack_files_->names();
    }
    QStringList names;
    for (const auto& file : remote_files_) {
        names.append(file.name);
    }
    return names;
}

subtitles::Wanted JimakuSearchViewModel::wanted() const {
    auto wanted = wanted_;
    wanted.release = release();
    know_entry(wanted);
    if (movie()) {
        wanted.episode.reset();
    }
    return wanted;
}

void JimakuSearchViewModel::build_rows() {
    QStringList all = names();
    for (auto& name : all) {
        name = subtitles::name_in_pack(pack_name_, name);
    }
    const auto want = wanted();
    auto any_episode = want;
    any_episode.episode.reset();
    const auto everything = subtitles::match_files(all, any_episode);
    matched_ = subtitles::match_files(all, want);
    const auto suggested = subtitles::suggested_file(all, matched_, want);
    const bool from_site = !pack_files_ && !episode_files_.isEmpty();

    rows_.clear();
    // The files whose names give the episode come before those that only Jimaku
    // takes for it.
    for (const auto file : show_all_ ? everything.files : matched_.files) {
        rows_.append({FileKind::text, file, file == suggested});
    }
    if (from_site && !show_all_ && matched_.match != Match::all) {
        for (const auto file : everything.files) {
            if (episode_files_.contains(file) && !matched_.files.contains(file)) {
                rows_.append({FileKind::text, file, false});
            }
        }
    }
    for (qsizetype file = 0; file < all.size(); ++file) {
        const auto kind = subtitles::kind_of(all.at(file));
        const auto episodes = subtitles::facts_of(all.at(file)).episodes;
        const bool other_episodes =
            want.episode && episodes && !episodes->single() && !episodes->contains(*want.episode);
        if ((kind == FileKind::pack || kind == FileKind::closed_pack) &&
            (show_all_ || !other_episodes)) {
            rows_.append({kind, file, false});
        }
    }
    emit filesChanged();
}

QString JimakuSearchViewModel::detail_of(const QString& name) const {
    const auto facts = subtitles::facts_of(name);
    const bool text = subtitles::kind_of(name) == FileKind::text;
    return joined({text || !facts.languages.isEmpty() ? language_text(facts) : QString(),
                   movie() ? QString() : numbering_text(facts, wanted()), facts.folder});
}

QVariantList JimakuSearchViewModel::files() const {
    const QStringList all = names();
    QVariantList result;
    for (const auto& row : rows_) {
        const QString& name = all.at(row.file);
        const qint64 size = pack_files_ ? 0 : remote_files_.at(row.file).size;
        const bool closed = row.kind == FileKind::closed_pack;
        result.append(QVariantMap{
            {QStringLiteral("name"), name.mid(name.lastIndexOf(u'/') + 1)},
            {QStringLiteral("detail"),
             joined({row.suggested ? tr("Best match") : QString(),
                     closed                           ? tr("Cannot be opened here")
                         : row.kind == FileKind::pack ? tr("Pack")
                                                      : QString(),
                     detail_of(name), size > 0 ? QLocale().formattedDataSize(size) : QString()})},
            {QStringLiteral("kind"),
             row.kind == FileKind::text ? QStringLiteral("file")
                 : closed               ? QStringLiteral("closedPack")
                                        : QStringLiteral("pack")},
            {QStringLiteral("suggested"), row.suggested},
        });
    }
    return result;
}

QString JimakuSearchViewModel::notice() const {
    const auto want = wanted();
    if (names().isEmpty()) {
        return pack_files_ ? tr("This pack holds no subtitle that can be opened here.")
                           : tr("Jimaku has no files for this title yet.");
    }
    if (show_all_ || !want.episode) {
        return {};
    }
    const bool any_text =
        std::ranges::any_of(rows_, [](const Row& row) { return row.kind == FileKind::text; });
    switch (matched_.match) {
        case Match::conflict:
            return any_text
                ? tr("These files are numbered differently, but Jimaku takes them for episode %1.")
                      .arg(*want.episode)
                : tr("No file is numbered as episode %1. Show all files to see how they are "
                     "numbered.")
                      .arg(*want.episode);
        case Match::all:
            return tr("These files do not say which episode they are for.");
        case Match::none:
            return tr("There are only packs here.");
        case Match::exact:
            break;
    }
    return {};
}

void JimakuSearchViewModel::end_download(const QString& error) {
    downloading_row_ = -1;
    download_error_ = error;
    emit downloadChanged();
}

void JimakuSearchViewModel::download(int row) {
    if (row < 0 || row >= rows_.size() || downloading_row_ >= 0) {
        return;
    }
    const Row chosen = rows_.at(row);
    if (chosen.kind == FileKind::closed_pack) {
        return;
    }
    if (pack_files_) {
        save_from_pack(chosen.file);
        return;
    }
    downloading_row_ = row;
    download_error_.clear();
    emit downloadChanged();
    const RemoteFile file = remote_files_.at(chosen.file);
    account().client().download(
        file, context(),
        [this, name = file.name, kind = chosen.kind](const Answer<QByteArray>& answer) {
            end_download(jimaku_failure_text(answer.failure));
            if (answer.value && kind == FileKind::pack) {
                open_pack(name, *answer.value);
            } else if (answer.value) {
                save(name, *answer.value);
            }
        });
}

void JimakuSearchViewModel::open_pack(const QString& name, const QByteArray& bytes) {
    auto archive = subtitles::SubtitleArchive::open(bytes);
    if (!archive) {
        end_download(tr("The pack could not be opened."));
        return;
    }
    pack_files_ = std::move(archive);
    pack_name_ = name;
    show_all_ = false;
    build_rows();
    // Only what is certain is saved without another click.
    const auto suggested = std::ranges::find(rows_, true, &Row::suggested);
    if (suggested != rows_.end()) {
        save_from_pack(suggested->file);
    }
}

void JimakuSearchViewModel::save_from_pack(qsizetype file) {
    const QString name = pack_files_->names().at(file);
    if (const auto bytes = pack_files_->read(file)) {
        save(name, *bytes);
    } else {
        end_download(tr("The file could not be taken out of the pack."));
    }
}

void JimakuSearchViewModel::save(const QString& name, const QByteArray& bytes) {
    const QString path = video_.toLocalFile();
    const auto checked = subtitles::check_subtitle(bytes, name, duration_);
    const auto saved = subtitles::install_subtitle(
        checked, path, kJimakuLanguage,
        subtitles::subtitle_folders(path, account().store().data_root()));
    end_download(problem_text(saved.problem));
    if (saved.problem != Problem::none) {
        return;
    }
    remember(subtitles::facts_of(name).release);
    QStringList notes;
    if (!saved.beside_video) {
        notes.append(tr("The video's folder does not take new files, so the subtitle is in "
                        "Niratan's own folder. It is found again only while Niratan remembers "
                        "playback positions."));
    }
    if (checked.covers_little) {
        notes.append(tr("It ends before the middle of the video, so it may not be complete."));
    }
    if (!notes.isEmpty()) {
        set_state(QStringLiteral("saved"), notes.join(QStringLiteral("\n\n")));
    }
    emit installed(QUrl::fromLocalFile(saved.path));
}

}  // namespace niratan::viewmodels
