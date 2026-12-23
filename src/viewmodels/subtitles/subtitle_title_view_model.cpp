// SPDX-License-Identifier: GPL-3.0-or-later

#include "subtitle_title_view_model.h"

#include <QFileInfo>
#include <QLocale>
#include <QVariantMap>

#include <algorithm>
#include <utility>

#include "services/jimaku/jimaku_site.h"
#include "services/profiles/profile_repository.h"
#include "services/subdl/subdl_site.h"
#include "subtitle_texts.h"

namespace niratan::viewmodels {

using remote::Answer;
using remote::Failure;
using subtitles::Entry;
using subtitles::SiteFile;

namespace {

QString language_name(const subtitles::Site& site) {
    return QLocale::languageToString(QLocale(site.language()).language());
}

}  // namespace

SubtitleTitleViewModel::SubtitleTitleViewModel(QObject* parent)
    : QObject(parent), context_(std::make_unique<QObject>()) {
    all_sites_.push_back(jimaku::make_site());
    all_sites_.push_back(subdl::make_site());
}

SubtitleTitleViewModel::~SubtitleTitleViewModel() = default;

QStringList SubtitleTitleViewModel::sites() const {
    QStringList names;
    for (const auto& site : all_sites_) {
        names.append(QStringLiteral("%1 (%2)").arg(site->name(), language_name(*site)));
    }
    return names;
}

QString SubtitleTitleViewModel::key_hint() const {
    return tr("Connect your free %1 account in Settings to find %2 subtitles.")
        .arg(site().name(), language_name(site()));
}

QString SubtitleTitleViewModel::settings_section() const {
    return site().name().toLower() + QStringLiteral("Section");
}

void SubtitleTitleViewModel::use_profile_site() {
    const QString language = QString::fromStdString(profiles::active_language());
    const auto found = std::ranges::find_if(
        all_sites_, [&language](const auto& site) { return site->language() == language; });
    site_index_ = found == all_sites_.end() ? 0 : int(found - all_sites_.begin());
}

void SubtitleTitleViewModel::chooseSite(int index) {
    if (index < 0 || index >= int(all_sites_.size()) || index == site_index_ ||
        !site_may_change()) {
        return;
    }
    end_requests();
    entry_replaced();
    forget_title();
    site_index_ = index;
    open_again();
    emit changed();
}

void SubtitleTitleViewModel::end_requests() {
    // Destroying the old one ends its requests, whose ends reach nobody.
    const auto old = std::exchange(context_, std::make_unique<QObject>());
    requests_ended();
}

void SubtitleTitleViewModel::set_state(const QString& state, const QString& message) {
    state_ = state;
    message_ = message;
    emit changed();
}

void SubtitleTitleViewModel::fail(Failure failure) {
    set_state(failure == Failure::unauthorized ? QStringLiteral("needsKey")
                                               : QStringLiteral("failed"),
              failure_text(site().name(), failure));
}

QVariantList SubtitleTitleViewModel::candidates() const {
    const auto kind_text = [](Entry::Kind kind) {
        switch (kind) {
            case Entry::Kind::film:
                return tr("Film");
            case Entry::Kind::anime:
                return tr("Anime");
            case Entry::Kind::live_action:
                return tr("Live action");
            case Entry::Kind::series:
                return tr("Series");
            case Entry::Kind::unknown:
                break;
        }
        return QString();
    };
    QVariantList rows;
    for (const auto& entry : candidates_) {
        QStringList details{kind_text(entry.kind)};
        // What the site read in the file's name shows whether it understood it.
        details.append(entry.season ? tr("Season %1").arg(*entry.season) : QString());
        details.append(entry.episode ? tr("Episode %1").arg(*entry.episode) : QString());
        for (const auto& name : entry.other_names) {
            details.append(name == entry.name ? QString() : name);
        }
        rows.append(QVariantMap{{QStringLiteral("title"), entry.title()},
                                {QStringLiteral("detail"), joined(details)}});
    }
    return rows;
}

QString SubtitleTitleViewModel::chooser_hint() const {
    if (!searched_) {
        return tr("The file's name does not say what this is. Search for its title.");
    }
    return site().language() == u"ja"
        ? tr("%1 has nothing by this title. Try its Japanese title or a shorter one.")
              .arg(site().name())
        : tr("%1 has nothing by this title. Try its English title or a shorter one.")
              .arg(site().name());
}

QString SubtitleTitleViewModel::memory_key() const {
    return guessed_.year.isEmpty() || guessed_.title.isEmpty()
        ? guessed_.title
        : guessed_.title + QStringLiteral(" (%1)").arg(guessed_.year);
}

void SubtitleTitleViewModel::find_title(const QString& video_path,
                                        const subtitles::VideoName& name) {
    guessed_ = {.title = name.title,
                .year = name.wanted.year,
                .file_name = QFileInfo(video_path).fileName(),
                .wanted = name.wanted};
    may_search_ = name.may_search;
    query_ = name.title;
    if (const auto remembered = site().remembered(memory_key())) {
        release_ = remembered->release;
    }
    retry();
}

void SubtitleTitleViewModel::forget_title() {
    guessed_ = {};
    may_search_ = true;
    release_.clear();
    query_.clear();
    searching_ = false;
    searched_ = false;
    candidates_.clear();
    entry_.reset();
    set_state(QStringLiteral("idle"));
}

void SubtitleTitleViewModel::ask_for_files(const subtitles::Scope& scope,
                                           std::function<void(QList<SiteFile>)> take) {
    set_state(QStringLiteral("loading"));
    site().files(
        *entry_, scope, context(),
        [this, take = std::move(take)](Answer<QList<SiteFile>> answer) {
            if (answer.value) {
                take(std::move(*answer.value));
            } else {
                fail(answer.failure);
            }
        },
        remote::Patience::brief);
}

void SubtitleTitleViewModel::remember(const QString& release) {
    release_ = release;
    site().remember(memory_key(), {.entry = *entry_, .release = release_});
}

void SubtitleTitleViewModel::retry() {
    end_requests();
    if (!site().has_key()) {
        set_state(QStringLiteral("needsKey"));
    } else if (searching_) {
        search(query_);
    } else if (entry_) {
        load_files();
    } else if (const auto remembered = site().remembered(memory_key())) {
        set_state(QStringLiteral("loading"));
        site().reopen(remembered->entry, context(), [this](const Answer<Entry>& answer) {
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

void SubtitleTitleViewModel::find() {
    searched_ = !query_.isEmpty() && (searching_ || may_search_);
    if (!searched_) {
        candidates_.clear();
        set_state(QStringLiteral("choosing"));
        return;
    }
    set_state(QStringLiteral("loading"));
    subtitles::Search search = guessed_;
    if (searching_) {
        search = {.title = query_, .year = {}, .file_name = {}, .wanted = {}};
    }
    site().find(search, context(), [this](Answer<subtitles::Found> answer) {
        if (!answer.value) {
            fail(answer.failure);
            return;
        }
        candidates_ = std::move(answer.value->entries);
        if (const auto certain = answer.value->certain) {
            show_entry(candidates_.at(*certain));
        } else {
            set_state(QStringLiteral("choosing"));
        }
    });
}

void SubtitleTitleViewModel::search(const QString& text) {
    end_requests();
    searching_ = true;
    query_ = text.trimmed();
    find();
}

void SubtitleTitleViewModel::cancelSearch() {
    if (can_cancel()) {
        searching_ = false;
        query_ = guessed_.title;
        retry();
    }
}

void SubtitleTitleViewModel::chooseEntry(int index) {
    if (index < 0 || index >= candidates_.size()) {
        return;
    }
    end_requests();
    show_entry(candidates_.at(index));
    remember({});
}

void SubtitleTitleViewModel::show_entry(const Entry& entry) {
    entry_ = entry;
    searching_ = false;
    entry_replaced();
    load_files();
}

}  // namespace niratan::viewmodels
