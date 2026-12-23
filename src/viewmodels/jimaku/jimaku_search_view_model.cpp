// SPDX-License-Identifier: GPL-3.0-or-later

#include "jimaku_search_view_model.h"

#include <QFileInfo>
#include <QLocale>
#include <QVariantMap>

#include <algorithm>
#include <chrono>
#include <utility>

#include "jimaku_account_view_model.h"
#include "services/jiten/media_title.h"
#include "services/subtitles/subtitle_install.h"

namespace niratan::viewmodels {

using jimaku::Answer;
using jimaku::Entry;
using jimaku::Failure;
using jimaku::RemoteFile;
using subtitles::FileKind;
using subtitles::Match;
using subtitles::Problem;

namespace {

const auto kLanguage = QStringLiteral("ja");
// The episode is stepped through one click at a time.
constexpr auto kEpisodePause = std::chrono::milliseconds(400);

QString problem_text(Problem problem) {
    switch (problem) {
        case Problem::not_a_subtitle:
            return JimakuSearchViewModel::tr("This file holds no subtitles that can be read.");
        case Problem::unknown_encoding:
            return JimakuSearchViewModel::tr(
                "This file's text is stored in a way that cannot be read reliably.");
        case Problem::longer_than_video:
            return JimakuSearchViewModel::tr(
                "This subtitle runs far beyond the end of the video, so it belongs to "
                "something else.");
        case Problem::not_saved:
            return JimakuSearchViewModel::tr("The subtitle could not be saved.");
        case Problem::none:
            break;
    }
    return {};
}

QString joined(QStringList parts) {
    parts.removeAll(QString());
    return parts.join(QStringLiteral(" · "));
}

}  // namespace

JimakuSearchViewModel::JimakuSearchViewModel(QObject* parent)
    : QObject(parent), account_(jimaku::Account::shared()), context_(std::make_unique<QObject>()) {
    episode_timer_.setSingleShot(true);
    episode_timer_.setInterval(kEpisodePause);
    connect(&episode_timer_, &QTimer::timeout, this, &JimakuSearchViewModel::ask_for_episode);
}

QObject* JimakuSearchViewModel::restart() {
    episode_timer_.stop();
    // Destroying the old one ends its requests, whose ends reach nobody.
    const auto old = std::exchange(context_, std::make_unique<QObject>());
    if (downloading_row_ >= 0 || !download_error_.isEmpty()) {
        end_download({});
    }
    return context_.get();
}

void JimakuSearchViewModel::set_state(const QString& state, const QString& message) {
    state_ = state;
    message_ = message;
    emit changed();
}

void JimakuSearchViewModel::fail(Failure failure) {
    set_state(failure == Failure::unauthorized ? QStringLiteral("needsKey")
                                               : QStringLiteral("failed"),
              jimaku_failure_text(failure));
}

QVariantList JimakuSearchViewModel::candidates() const {
    QVariantList rows;
    for (const auto& entry : candidates_) {
        const QString kind = entry.movie ? tr("Film")
            : entry.anime                ? tr("Anime")
                                         : tr("Live action");
        rows.append(QVariantMap{
            {QStringLiteral("title"), entry.name},
            {QStringLiteral("detail"),
             joined({kind, entry.japanese_name == entry.name ? QString() : entry.japanese_name,
                     entry.english_name == entry.name ? QString() : entry.english_name})},
        });
    }
    return rows;
}

QString JimakuSearchViewModel::page_url() const {
    return entry_ ? jimaku::Client::page_url(entry_->id) : QString();
}

void JimakuSearchViewModel::open(const QUrl& video, double duration) {
    close();
    video_ = video;
    duration_ = duration;
    const auto guess = jiten::media_title(video.toLocalFile());
    guessed_ = guess.title;
    episode_ = guess.episode;
    query_ = guessed_;
    if (const auto remembered = account_->store().remembered(guessed_)) {
        release_ = remembered->release;
    }
    retry();
}

void JimakuSearchViewModel::close() {
    restart();
    video_.clear();
    duration_ = 0;
    guessed_.clear();
    release_.clear();
    episode_.reset();
    query_.clear();
    searching_ = false;
    candidates_.clear();
    entry_.reset();
    remote_files_.clear();
    episode_files_.clear();
    show_all_ = false;
    leavePack();
    set_state(QStringLiteral("idle"));
}

void JimakuSearchViewModel::retry() {
    QObject* context = restart();
    if (account_->store().key_file().key().isEmpty()) {
        set_state(QStringLiteral("needsKey"));
    } else if (searching_) {
        search(query_);
    } else if (entry_) {
        load_files();
    } else if (const auto remembered = account_->store().remembered(guessed_)) {
        set_state(QStringLiteral("loading"));
        account_->client().entry(remembered->entry, context, [this](const Answer<Entry>& answer) {
            if (answer.value) {
                show_entry(*answer.value);
            } else if (answer.failure == Failure::not_found) {
                find();
            } else {
                fail(answer.failure);
            }
        });
    } else {
        find();
    }
}

void JimakuSearchViewModel::find() {
    if (query_.isEmpty()) {
        candidates_.clear();
        set_state(QStringLiteral("choosing"));
        return;
    }
    set_state(QStringLiteral("loading"));
    account_->client().find(query_, context_.get(), [this](Answer<QList<Entry>> answer) {
        if (!answer.value) {
            fail(answer.failure);
            return;
        }
        candidates_ = std::move(*answer.value);
        const auto named = searching_ ? std::nullopt : jimaku::entry_named(candidates_, guessed_);
        if (named) {
            show_entry(candidates_.at(*named));
        } else {
            set_state(QStringLiteral("choosing"));
        }
    });
}

void JimakuSearchViewModel::search(const QString& text) {
    restart();
    searching_ = true;
    query_ = text.trimmed();
    find();
}

void JimakuSearchViewModel::cancelSearch() {
    if (can_cancel()) {
        searching_ = false;
        query_ = guessed_;
        retry();
    }
}

void JimakuSearchViewModel::chooseEntry(int index) {
    if (index < 0 || index >= candidates_.size()) {
        return;
    }
    restart();
    const Entry entry = candidates_.at(index);
    release_.clear();
    account_->store().remember(guessed_, {.entry = entry.id, .release = release_});
    show_entry(entry);
}

void JimakuSearchViewModel::show_entry(const Entry& entry) {
    entry_ = entry;
    searching_ = false;
    show_all_ = false;
    leavePack();
    load_files();
}

void JimakuSearchViewModel::load_files() {
    remote_files_.clear();
    episode_files_.clear();
    build_rows();
    set_state(QStringLiteral("loading"));
    account_->client().files(entry_->id, std::nullopt, context_.get(),
                             [this](Answer<QList<RemoteFile>> answer) {
                                 if (!answer.value) {
                                     fail(answer.failure);
                                     return;
                                 }
                                 remote_files_ = std::move(*answer.value);
                                 build_rows();
                                 ask_for_episode();
                                 set_state(QStringLiteral("files"));
                             });
}

// The names settle most episodes; Jimaku is asked only when they do not.
void JimakuSearchViewModel::ask_for_episode() {
    if (!wanted().episode || !entry_) {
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
    account_->client().files(entry_->id, episode_, context_.get(),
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
    if (episode_ == chosen || downloading_row_ >= 0) {
        return;
    }
    episode_ = chosen;
    if (state_ == QStringLiteral("files")) {
        restart();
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
    return {
        .episode = movie() ? std::nullopt : episode_,
        .season = subtitles::season_of(video_.fileName()),
        .language = kLanguage,
        .release = release_,
    };
}

void JimakuSearchViewModel::build_rows() {
    const QStringList all = names();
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
        const auto episodes = subtitles::episodes_of(all.at(file));
        const bool other_episodes = want.episode && episodes && episodes->first != episodes->last &&
            !episodes->contains(*want.episode);
        if ((kind == FileKind::pack || kind == FileKind::closed_pack) &&
            (show_all_ || !other_episodes)) {
            rows_.append({kind, file, false});
        }
    }
    emit filesChanged();
}

QString JimakuSearchViewModel::detail_of(const QString& name) const {
    const auto want = wanted();
    const auto season = subtitles::season_of(name);
    const auto episodes = subtitles::episodes_of(name);
    const bool this_episode = want.episode && episodes && episodes->contains(*want.episode);
    QStringList parts;
    QStringList languages;
    for (const auto& code : subtitles::languages_of(name)) {
        languages.append(QLocale::languageToString(QLocale(code).language()));
    }
    const bool text = subtitles::kind_of(name) == FileKind::text;
    parts.append(languages.isEmpty() && text ? tr("Language not stated")
                                             : languages.join(QStringLiteral(" + ")));
    if (season && want.season && season != want.season) {
        parts.append(tr("Season %1").arg(*season));
    }
    if (episodes && !movie() && (!this_episode || episodes->first != episodes->last)) {
        parts.append(episodes->first == episodes->last
                         ? tr("Episode %1").arg(episodes->first)
                         : tr("Episodes %1–%2").arg(episodes->first).arg(episodes->last));
    }
    return joined(parts);
}

QVariantList JimakuSearchViewModel::files() const {
    const QStringList all = names();
    QVariantList result;
    for (const auto& row : rows_) {
        const QString& name = all.at(row.file);
        const qint64 size = pack_files_ ? 0 : remote_files_.at(row.file).size;
        const bool closed = row.kind == FileKind::closed_pack;
        result.append(QVariantMap{
            {QStringLiteral("name"), name},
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
    account_->client().download(
        file, context_.get(),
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
    const auto want = wanted();
    const auto matched = subtitles::match_files(archive->names(), want);
    const auto suggested = subtitles::suggested_file(archive->names(), matched, want);
    pack_files_ = std::move(archive);
    pack_name_ = name;
    show_all_ = false;
    build_rows();
    if (suggested) {
        save_from_pack(*suggested);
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
    auto& store = account_->store();
    const auto checked = subtitles::check_subtitle(bytes, name, duration_);
    const auto saved = subtitles::install_subtitle(
        checked, path, kLanguage, subtitles::subtitle_folders(path, store.data_root()));
    end_download(problem_text(saved.problem));
    if (saved.problem != Problem::none) {
        return;
    }
    release_ = subtitles::release_of(name);
    store.remember(guessed_, {.entry = entry_->id, .release = release_});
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
