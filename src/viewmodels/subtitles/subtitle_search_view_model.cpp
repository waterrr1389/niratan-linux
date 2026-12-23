// SPDX-License-Identifier: GPL-3.0-or-later

#include "subtitle_search_view_model.h"

#include <QLocale>
#include <QVariantMap>

#include <algorithm>
#include <chrono>
#include <utility>

#include "services/subtitles/subtitle_install.h"
#include "subtitle_texts.h"

namespace niratan::viewmodels {

using remote::Answer;
using subtitles::FileKind;
using subtitles::Match;
using subtitles::Problem;
using subtitles::SeasonFile;
using subtitles::SiteFile;

namespace {

// The episode is stepped through one click at a time.
constexpr auto kEpisodePause = std::chrono::milliseconds(400);

}  // namespace

SubtitleSearchViewModel::SubtitleSearchViewModel(QObject* parent) : SubtitleTitleViewModel(parent) {
    episode_timer_.setSingleShot(true);
    episode_timer_.setInterval(kEpisodePause);
    connect(&episode_timer_, &QTimer::timeout, this, [this] {
        if (site().by_season()) {
            load_files();
        } else {
            ask_for_episode();
        }
    });
}

void SubtitleSearchViewModel::requests_ended() {
    episode_timer_.stop();
    if (downloading_row_ >= 0 || !download_error_.isEmpty()) {
        end_download({});
    }
}

void SubtitleSearchViewModel::open(const QUrl& video, double duration) {
    close();
    video_ = video;
    duration_ = duration;
    use_profile_site();
    open_again();
}

void SubtitleSearchViewModel::open_again() {
    remote_files_.clear();
    files_.clear();
    episode_files_.clear();
    kept_pack_.reset();
    kept_address_.clear();
    if (video_.isEmpty()) {
        return;
    }
    const QString path = video_.toLocalFile();
    const auto name = site().read_video(path);
    wanted_ = name.wanted;
    build_rows();
    find_title(path, name);
}

void SubtitleSearchViewModel::close() {
    end_requests();
    video_.clear();
    duration_ = 0;
    wanted_ = {};
    show_all_ = false;
    open_again();
    leavePack();
    forget_title();
}

void SubtitleSearchViewModel::entry_replaced() {
    show_all_ = false;
    leavePack();
}

void SubtitleSearchViewModel::load_files() {
    remote_files_.clear();
    files_.clear();
    episode_files_.clear();
    build_rows();
    const subtitles::Scope scope = has_seasons()
        ? subtitles::Scope{.season = season(), .episode = wanted_.episode}
        : subtitles::Scope{};
    ask_for_files(scope, [this](QList<SiteFile> files) {
        remote_files_ = std::move(files);
        for (qsizetype source = 0; source < remote_files_.size(); ++source) {
            for (auto file : std::as_const(remote_files_[source].contents)) {
                file.source = source;
                files_.append(file);
            }
        }
        build_rows();
        ask_for_episode();
        set_state(QStringLiteral("files"));
    });
}

// The names settle most episodes; the site is asked only when they do not. One
// that is listed by episode has answered already.
void SubtitleSearchViewModel::ask_for_episode() {
    if (!wanted().episode || !entry() || site().by_season()) {
        return;
    }
    QStringList all;
    for (const auto& file : std::as_const(remote_files_)) {
        all.append(file.name);
    }
    const auto found = subtitles::match_files(all, wanted());
    if (found.match == Match::none ||
        (found.match == Match::exact && !subtitles::numbering_unclear(all))) {
        return;
    }
    site().files(
        *entry(), {.season = {}, .episode = wanted_.episode}, context(),
        [this](const Answer<QList<SiteFile>>& answer) {
            // Without an answer the names alone still hold.
            if (answer.value) {
                take_episode_files(*answer.value);
            }
        },
        remote::Patience::brief);
}

void SubtitleSearchViewModel::take_episode_files(const QList<SiteFile>& files) {
    for (qsizetype index = 0; index < files_.size(); ++index) {
        const auto& address = remote_files_.at(files_.at(index).source).address;
        if (std::ranges::contains(files, address, &SiteFile::address)) {
            episode_files_.insert(index);
        }
    }
    build_rows();
}

void SubtitleSearchViewModel::change_wanted() {
    if (state() == QStringLiteral("files")) {
        end_requests();
        episode_timer_.start();
    }
    episode_files_.clear();
    build_rows();
}

void SubtitleSearchViewModel::setSeason(int season) {
    if (season < 0 || season == this->season() || downloading_row_ >= 0) {
        return;
    }
    wanted_.season = season;
    wanted_.extra = season == 0 ? QStringLiteral("special") : QString();
    change_wanted();
}

void SubtitleSearchViewModel::setEpisode(int episode) {
    const auto chosen = episode < 0 ? std::nullopt : std::optional(episode);
    if (wanted_.episode == chosen || downloading_row_ >= 0) {
        return;
    }
    wanted_.episode = chosen;
    change_wanted();
}

void SubtitleSearchViewModel::setShowAll(bool all) {
    if (show_all_ != all && downloading_row_ < 0) {
        show_all_ = all;
        build_rows();
    }
}

void SubtitleSearchViewModel::leavePack() {
    pack_files_.reset();
    pack_name_.clear();
    in_pack_.clear();
    build_rows();
}

const QList<SeasonFile>& SubtitleSearchViewModel::shown_files() const {
    return pack_files_ ? in_pack_ : files_;
}

subtitles::Wanted SubtitleSearchViewModel::wanted() const {
    auto wanted = wanted_;
    if (!release().isEmpty()) {
        wanted.release = release();
    }
    if (entry()) {
        site().know_entry(wanted, *entry());
    }
    if (movie()) {
        wanted.episode.reset();
    }
    return wanted;
}

void SubtitleSearchViewModel::build_rows() {
    const auto& all = shown_files();
    const auto want = wanted();
    auto any_episode = want;
    any_episode.episode.reset();
    const auto everything = subtitles::match_files(all, any_episode);
    matched_ = subtitles::match_files(all, want);
    const auto suggested = subtitles::suggested_file(all, matched_, want);
    const bool from_site = !pack_files_ && !episode_files_.isEmpty();

    rows_.clear();
    // The files whose names give the episode come before those that only the
    // site takes for it.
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
    for (qsizetype file = 0; !pack_files_ && file < remote_files_.size(); ++file) {
        const auto& remote = remote_files_.at(file);
        const auto& episodes = remote.facts.episodes;
        const bool other_episodes =
            want.episode && episodes && !episodes->single() && !episodes->contains(*want.episode);
        const bool closed = remote.kind == FileKind::closed_pack;
        if ((closed || (remote.kind == FileKind::pack && remote.contents.isEmpty())) &&
            (show_all_ || !other_episodes)) {
            rows_.append({remote.kind, file, false});
        }
    }
    emit filesChanged();
}

QString SubtitleSearchViewModel::detail_of(const subtitles::FileFacts& facts, bool text) const {
    return joined({text || !facts.languages.isEmpty() ? language_text(facts) : QString(),
                   lesser_text(facts), movie() ? QString() : numbering_text(facts, wanted()),
                   facts.folder});
}

QVariantList SubtitleSearchViewModel::files() const {
    const auto& all = shown_files();
    QVariantList result;
    for (const auto& row : rows_) {
        const bool text = row.kind == FileKind::text;
        const bool closed = row.kind == FileKind::closed_pack;
        const QString& name = text ? all.at(row.file).name : remote_files_.at(row.file).name;
        const auto& facts = text ? all.at(row.file).facts : remote_files_.at(row.file).facts;
        const QString pack = text && !pack_files_ ? all.at(row.file).pack : QString();
        qint64 size = 0;
        if (!pack_files_ && pack.isEmpty()) {
            size = remote_files_.at(text ? all.at(row.file).source : row.file).size;
        }
        // An opened pack's own name is above its files.
        const QString detail =
            detail_of(pack_files_ && !site().by_season() ? subtitles::facts_of(name) : facts, text);
        result.append(QVariantMap{
            {QStringLiteral("name"), name.mid(name.lastIndexOf(u'/') + 1)},
            {QStringLiteral("detail"),
             joined({row.suggested ? tr("Best match") : QString(),
                     closed                           ? tr("Cannot be opened here")
                         : row.kind == FileKind::pack ? tr("Pack")
                                                      : QString(),
                     detail, pack.isEmpty() ? QString() : tr("From %1").arg(pack),
                     size > 0 ? QLocale().formattedDataSize(size, 1, QLocale::DataSizeSIFormat)
                              : QString()})},
            {QStringLiteral("kind"),
             text         ? QStringLiteral("file")
                 : closed ? QStringLiteral("closedPack")
                          : QStringLiteral("pack")},
            {QStringLiteral("suggested"), row.suggested},
        });
    }
    return result;
}

QString SubtitleSearchViewModel::notice() const {
    const auto want = wanted();
    if (pack_files_ && in_pack_.isEmpty()) {
        return tr("This pack holds no subtitle that can be opened here.");
    }
    if (!pack_files_ && remote_files_.isEmpty()) {
        return has_seasons() && want.episode
            ? tr("%1 has no files for this episode yet.").arg(site().name())
            : tr("%1 has no files for this title yet.").arg(site().name());
    }
    if (show_all_ || !want.episode) {
        return {};
    }
    const bool any_text =
        std::ranges::any_of(rows_, [](const Row& row) { return row.kind == FileKind::text; });
    switch (matched_.match) {
        case Match::conflict:
            return any_text
                ? tr("These files are numbered differently, but %1 takes them for episode %2.")
                      .arg(site().name())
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

void SubtitleSearchViewModel::end_download(const QString& error) {
    downloading_row_ = -1;
    download_error_ = error;
    emit downloadChanged();
}

void SubtitleSearchViewModel::download(int row) {
    if (row < 0 || row >= rows_.size() || downloading_row_ >= 0) {
        return;
    }
    const Row chosen = rows_.at(row);
    if (chosen.kind == FileKind::closed_pack) {
        return;
    }
    if (pack_files_) {
        save_from_pack(*pack_files_, in_pack_.at(chosen.file));
        return;
    }
    const bool text = chosen.kind == FileKind::text;
    const SeasonFile file = text ? files_.at(chosen.file) : SeasonFile();
    const SiteFile remote = remote_files_.at(text ? file.source : chosen.file);
    if (!file.pack.isEmpty() && kept_pack_ && kept_address_ == remote.address) {
        save_from_pack(*kept_pack_, file);
        return;
    }
    downloading_row_ = row;
    download_error_.clear();
    emit downloadChanged();
    site().download(
        remote, context(),
        [this, remote, file](const Answer<subtitles::Downloaded>& answer) {
            end_download(failure_text(site().name(), answer.failure));
            if (answer.value) {
                take_download(remote, file, *answer.value);
            }
        },
        remote::Patience::brief);
}

void SubtitleSearchViewModel::take_download(const SiteFile& remote, const SeasonFile& file,
                                            const subtitles::Downloaded& downloaded) {
    if (!downloaded.pack) {
        save(file, downloaded.name, downloaded.bytes);
        return;
    }
    if (file.pack.isEmpty()) {
        open_pack(remote, downloaded.bytes);
        return;
    }
    kept_pack_ = subtitles::SubtitleArchive::open(downloaded.bytes);
    kept_address_ = remote.address;
    if (kept_pack_) {
        save_from_pack(*kept_pack_, file);
    } else {
        end_download(tr("The pack could not be opened."));
    }
}

void SubtitleSearchViewModel::open_pack(const SiteFile& remote, const QByteArray& bytes) {
    auto archive = subtitles::SubtitleArchive::open(bytes);
    if (!archive) {
        end_download(tr("The pack could not be opened."));
        return;
    }
    pack_files_ = std::move(archive);
    pack_name_ = remote.name;
    in_pack_ = site().read_pack(remote, pack_files_->names());
    show_all_ = false;
    build_rows();
    // Only what is certain is saved without another click.
    const auto suggested = std::ranges::find(rows_, true, &Row::suggested);
    if (suggested != rows_.end()) {
        save_from_pack(*pack_files_, in_pack_.at(suggested->file));
    }
}

void SubtitleSearchViewModel::save_from_pack(subtitles::SubtitleArchive& pack,
                                             const SeasonFile& file) {
    if (const auto bytes = pack.read_named(file.name)) {
        save(file, file.name, *bytes);
    } else {
        end_download(tr("The file could not be taken out of the pack."));
    }
}

void SubtitleSearchViewModel::save(const SeasonFile& file, const QString& name,
                                   const QByteArray& bytes) {
    const QString path = video_.toLocalFile();
    const QString language = site().language();
    const auto checked = subtitles::check_subtitle(bytes, name, duration_, language);
    const auto saved = subtitles::install_subtitle(
        checked, path, language, subtitles::subtitle_folders(path, site().data_root()));
    end_download(problem_text(saved.problem));
    if (saved.problem != Problem::none) {
        return;
    }
    remember(file.facts.release);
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
