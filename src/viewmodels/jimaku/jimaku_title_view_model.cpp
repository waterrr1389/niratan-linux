// SPDX-License-Identifier: GPL-3.0-or-later

#include "jimaku_title_view_model.h"

#include <QVariantMap>

#include <utility>

#include "jimaku_account_view_model.h"
#include "subtitle_texts.h"

namespace niratan::viewmodels {

using jimaku::Answer;
using jimaku::Entry;
using jimaku::Failure;
using jimaku::RemoteFile;

JimakuTitleViewModel::JimakuTitleViewModel(QObject* parent)
    : QObject(parent), account_(jimaku::Account::shared()), context_(std::make_unique<QObject>()) {}

JimakuTitleViewModel::~JimakuTitleViewModel() = default;

void JimakuTitleViewModel::end_requests() {
    // Destroying the old one ends its requests, whose ends reach nobody.
    const auto old = std::exchange(context_, std::make_unique<QObject>());
    requests_ended();
}

void JimakuTitleViewModel::set_state(const QString& state, const QString& message) {
    state_ = state;
    message_ = message;
    emit changed();
}

void JimakuTitleViewModel::fail(Failure failure) {
    set_state(failure == Failure::unauthorized ? QStringLiteral("needsKey")
                                               : QStringLiteral("failed"),
              jimaku_failure_text(failure));
}

QVariantList JimakuTitleViewModel::candidates() const {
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

QString JimakuTitleViewModel::page_url() const {
    return entry_ ? jimaku::Client::page_url(entry_->id) : QString();
}

QString JimakuTitleViewModel::memory_key() const {
    return year_.isEmpty() || guessed_.isEmpty() ? guessed_
                                                 : guessed_ + QStringLiteral(" (%1)").arg(year_);
}

void JimakuTitleViewModel::find_title(const QString& guessed, const QString& year) {
    guessed_ = guessed;
    year_ = year;
    query_ = guessed;
    if (const auto remembered = account_->store().remembered(memory_key())) {
        release_ = remembered->release;
    }
    retry();
}

void JimakuTitleViewModel::forget_title() {
    guessed_.clear();
    year_.clear();
    release_.clear();
    query_.clear();
    searching_ = false;
    candidates_.clear();
    entry_.reset();
    set_state(QStringLiteral("idle"));
}

void JimakuTitleViewModel::ask_for_files(std::function<void(QList<RemoteFile>)> take) {
    set_state(QStringLiteral("loading"));
    account_->client().files(entry_->id, std::nullopt, context(),
                             [this, take = std::move(take)](Answer<QList<RemoteFile>> answer) {
                                 if (answer.value) {
                                     take(std::move(*answer.value));
                                 } else {
                                     fail(answer.failure);
                                 }
                             });
}

void JimakuTitleViewModel::know_entry(subtitles::Wanted& wanted) const {
    if (entry_) {
        subtitles::know_entry(wanted, {entry_->name, entry_->english_name, entry_->japanese_name});
    }
}

void JimakuTitleViewModel::remember(const QString& release) {
    release_ = release;
    account_->store().remember(memory_key(), {.entry = entry_->id, .release = release_});
}

void JimakuTitleViewModel::retry() {
    end_requests();
    if (account_->store().key_file().key().isEmpty()) {
        set_state(QStringLiteral("needsKey"));
    } else if (searching_) {
        search(query_);
    } else if (entry_) {
        load_files();
    } else if (const auto remembered = account_->store().remembered(memory_key())) {
        set_state(QStringLiteral("loading"));
        account_->client().entry(remembered->entry, context(), [this](const Answer<Entry>& answer) {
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

void JimakuTitleViewModel::find() {
    if (query_.isEmpty()) {
        candidates_.clear();
        set_state(QStringLiteral("choosing"));
        return;
    }
    set_state(QStringLiteral("loading"));
    account_->client().find(query_, context(), [this](Answer<QList<Entry>> answer) {
        if (!answer.value) {
            fail(answer.failure);
            return;
        }
        candidates_ = std::move(*answer.value);
        const auto named =
            searching_ ? std::nullopt : jimaku::entry_named(candidates_, guessed_, year_);
        if (named) {
            show_entry(candidates_.at(*named));
        } else {
            set_state(QStringLiteral("choosing"));
        }
    });
}

void JimakuTitleViewModel::search(const QString& text) {
    end_requests();
    searching_ = true;
    query_ = text.trimmed();
    find();
}

void JimakuTitleViewModel::cancelSearch() {
    if (can_cancel()) {
        searching_ = false;
        query_ = guessed_;
        retry();
    }
}

void JimakuTitleViewModel::chooseEntry(int index) {
    if (index < 0 || index >= candidates_.size()) {
        return;
    }
    end_requests();
    show_entry(candidates_.at(index));
    remember({});
}

void JimakuTitleViewModel::show_entry(const Entry& entry) {
    entry_ = entry;
    searching_ = false;
    entry_replaced();
    load_files();
}

}  // namespace niratan::viewmodels
