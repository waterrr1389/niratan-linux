// SPDX-License-Identifier: GPL-3.0-or-later

#include "jiten_words_view_model.h"

#include <QLocale>
#include <QRegularExpression>
#include <QVariantMap>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

#include "jiten_account_view_model.h"
#include "services/jiten/book_title.h"
#include "services/jiten/media_title.h"

namespace niratan::viewmodels {

using jiten::Answer;
using jiten::Failure;

namespace {

constexpr qsizetype kVideoWords = 10;
// A volume holds many times the words of an episode.
constexpr qsizetype kBookWords = 20;
constexpr qsizetype kMeaningCount = 3;

// The first meanings without their notes in parentheses, to fit one line.
QString short_meaning(const QStringList& meanings) {
    static const QRegularExpression note(QStringLiteral(R"(\s*\([^)]*\))"));
    QStringList result;
    for (const auto& meaning : meanings.first(std::min(kMeaningCount, meanings.size()))) {
        if (const QString plain = QString(meaning).remove(note).trimmed(); !plain.isEmpty()) {
            result.append(plain);
        }
    }
    return result.join(QStringLiteral(", "));
}

QString kind_name(int media_type) {
    switch (jiten::MediaType(media_type)) {
        case jiten::MediaType::anime:
            return JitenWordsViewModel::tr("Anime");
        case jiten::MediaType::drama:
            return JitenWordsViewModel::tr("Drama");
        case jiten::MediaType::movie:
            return JitenWordsViewModel::tr("Film");
        case jiten::MediaType::novel:
            return JitenWordsViewModel::tr("Novel");
        case jiten::MediaType::nonfiction:
            return JitenWordsViewModel::tr("Nonfiction");
        case jiten::MediaType::web_novel:
            return JitenWordsViewModel::tr("Web Novel");
    }
    return {};
}

}  // namespace

JitenWordsViewModel::JitenWordsViewModel(QObject* parent, const QString& base_url)
    : QObject(parent), store_(jiten::Store::at_app_roots()), client_(base_url, store_) {}

template <typename Value, typename Handler> auto JitenWordsViewModel::current(Handler handler) {
    return [this, generation = generation_, handler = std::move(handler)](Answer<Value> answer) {
        if (generation == generation_) {
            handler(std::move(answer));
        }
    };
}

QVariantList JitenWordsViewModel::candidates() const {
    QVariantList rows;
    for (const auto& title : candidates_) {
        const QString kind = kind_name(title.media_type);
        const bool repeats = title.romaji.isEmpty() || title.romaji == title.name;
        rows.append(QVariantMap{
            {QStringLiteral("title"), title.name},
            {QStringLiteral("detail"),
             repeats ? kind : kind + QStringLiteral(" · ") + title.romaji},
        });
    }
    return rows;
}

QString JitenWordsViewModel::kind() const {
    return kind_name(series_.media_type);
}

QStringList JitenWordsViewModel::episodes() const {
    if (series_.episodes.isEmpty()) {
        return {};
    }
    QStringList names{book_ ? tr("All Volumes") : tr("All Episodes")};
    for (const auto& episode : series_.episodes) {
        names.append(episode.name);
    }
    return names;
}

const jiten::Deck& JitenWordsViewModel::deck() const {
    return episode_index_ > 0 ? series_.episodes.at(episode_index_ - 1) : series_.deck;
}

qsizetype JitenWordsViewModel::word_count() const {
    return book_ ? kBookWords : kVideoWords;
}

int JitenWordsViewModel::coverage() const {
    return int(std::lround(deck().coverage.value_or(-1)));
}

QString JitenWordsViewModel::difficulty() const {
    switch (deck().difficulty) {
        case 0:
            return tr("Beginner");
        case 1:
            return tr("Easy");
        case 2:
            return tr("Average");
        case 3:
            return tr("Hard");
        default:
            return tr("Expert");
    }
}

QVariantList JitenWordsViewModel::words() const {
    QVariantList rows;
    for (const auto& word : words_) {
        rows.append(QVariantMap{
            {QStringLiteral("text"), word.text},
            {QStringLiteral("reading"), word.reading},
            {QStringLiteral("meaning"), short_meaning(word.meanings)},
            {QStringLiteral("occurrences"), word.occurrences},
        });
    }
    return rows;
}

QString JitenWordsViewModel::saved_on() const {
    return update_failed_ && !updating_
        ? QLocale().toString(std::min(series_saved_at_, words_saved_at_), QLocale::ShortFormat)
        : QString();
}

void JitenWordsViewModel::set_state(const QString& state, const QString& message) {
    state_ = state;
    message_ = message;
    emit changed();
}

void JitenWordsViewModel::fail(Failure failure) {
    updating_ = false;
    if (failure == Failure::unauthorized) {
        key_checked_ = false;
        set_state(QStringLiteral("needsKey"), jiten_failure_text(failure));
    } else {
        set_state(QStringLiteral("failed"), jiten_failure_text(failure));
    }
}

void JitenWordsViewModel::open(const QString& path) {
    close();
    const auto guess = jiten::media_title(path);
    guessed_episode_ = guess.episode;
    start(false, guess.title);
}

void JitenWordsViewModel::openBook(const QString& title) {
    close();
    start(true, jiten::plain_book_title(title));
}

void JitenWordsViewModel::start(bool book, const QString& guessed) {
    book_ = book;
    guessed_ = guessed;
    query_ = guessed_query();
    // The key may have been replaced since the last one.
    key_checked_ = false;
    retry();
}

QString JitenWordsViewModel::guessed_query() const {
    return book_ ? jiten::book_searches(guessed_).value(0, guessed_) : guessed_;
}

QString JitenWordsViewModel::memory_key() const {
    // A novel and its anime often share a title.
    return book_ ? QStringLiteral("book/") + guessed_ : guessed_;
}

void JitenWordsViewModel::close() {
    ++generation_;
    guessed_.clear();
    guessed_episode_.reset();
    query_.clear();
    candidates_.clear();
    searching_ = false;
    series_id_ = 0;
    series_ = {};
    episode_index_ = 0;
    episode_missing_ = false;
    words_.clear();
    updating_ = false;
    update_failed_ = false;
    set_state(QStringLiteral("idle"));
}

void JitenWordsViewModel::retry() {
    ++generation_;
    if (store_.api_key().isEmpty()) {
        set_state(QStringLiteral("needsKey"));
        return;
    }
    if (searching_) {
        search(query_);
    } else if (series_id_ == 0) {
        find_title();
    } else {
        load(series_id_, false);
    }
}

template <typename Proceed> void JitenWordsViewModel::with_checked_key(Proceed proceed) {
    if (key_checked_) {
        proceed();
        return;
    }
    // Without this, a key Jiten no longer accepts would show as a coverage
    // of zero.
    client_.known_words(store_.api_key(), current<int>([this, proceed](const Answer<int>& answer) {
                            if (answer.failure == Failure::unauthorized) {
                                fail(answer.failure);
                                return;
                            }
                            key_checked_ = answer.failure == Failure::none;
                            proceed();
                        }));
}

void JitenWordsViewModel::refresh() {
    if (series_id_ == 0) {
        return;
    }
    ++generation_;
    load(series_id_, true);
}

void JitenWordsViewModel::find_title() {
    if (const auto remembered = store_.remembered_title(memory_key())) {
        load(*remembered, false);
        return;
    }
    if (guessed_.isEmpty()) {
        set_state(QStringLiteral("choosing"));
        return;
    }
    set_state(QStringLiteral("loading"));
    with_checked_key([this] {
        if (book_) {
            const QStringList searches = jiten::book_searches(guessed_);
            find_book(searches.isEmpty() ? QStringList{guessed_} : searches);
        } else {
            search_titles(guessed_, true);
        }
    });
}

void JitenWordsViewModel::find_book(QStringList searches) {
    const QString search = searches.takeFirst();
    client_.search_books(
        search, current<QList<jiten::Title>>([this, searches](Answer<QList<jiten::Title>> answer) {
            if (!answer.value) {
                fail(answer.failure);
                return;
            }
            if (const auto match = jiten::matching_book(guessed_, *answer.value)) {
                const jiten::Title title = answer.value->at(*match);
                if (std::ranges::count(*answer.value, title.name, &jiten::Title::name) == 1) {
                    use_title(title);
                } else {
                    candidates_ = std::move(*answer.value);
                    set_state(QStringLiteral("choosing"));
                }
                return;
            }
            if (!answer.value->isEmpty()) {
                candidates_ = std::move(*answer.value);
            }
            if (searches.isEmpty()) {
                set_state(QStringLiteral("choosing"));
            } else {
                find_book(searches);
            }
        }));
}

void JitenWordsViewModel::search_titles(const QString& title, bool take_best) {
    const auto answered = current<QList<jiten::Title>>([this, take_best](
                                                           Answer<QList<jiten::Title>> answer) {
        if (!answer.value) {
            fail(answer.failure);
            return;
        }
        candidates_ = std::move(*answer.value);
        // Of works that share a name, Jiten lists a drama before the anime.
        if (take_best && !candidates_.isEmpty() &&
            std::ranges::count(candidates_, candidates_.first().name, &jiten::Title::name) == 1) {
            use_title(candidates_.first());
        } else {
            set_state(QStringLiteral("choosing"));
        }
    });
    if (book_) {
        client_.search_books(title, answered);
    } else {
        client_.search(title, answered);
    }
}

void JitenWordsViewModel::search(const QString& title) {
    const QString trimmed = title.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    ++generation_;
    searching_ = true;
    query_ = trimmed;
    set_state(QStringLiteral("loading"));
    with_checked_key([this] { search_titles(query_, false); });
}

void JitenWordsViewModel::cancelSearch() {
    if (can_cancel()) {
        ++generation_;
        searching_ = false;
        query_ = guessed_query();
        load(series_id_, false);
    }
}

void JitenWordsViewModel::chooseTitle(int index) {
    if (index >= 0 && index < candidates_.size()) {
        ++generation_;
        use_title(candidates_.at(index));
    }
}

void JitenWordsViewModel::use_title(const jiten::Title& title) {
    searching_ = false;
    if (title.id != series_.deck.id) {
        // From here on, a failure is about this work and not the last one.
        series_ = {};
        episode_index_ = 0;
        episode_missing_ = false;
    }
    store_.remember_title(memory_key(), title.id, title.name);
    load(title.id, false);
}

void JitenWordsViewModel::chooseEpisode(int index) {
    if (index < 0 || index > series_.episodes.size() || index == episode_index_) {
        return;
    }
    ++generation_;
    episode_index_ = index;
    episode_missing_ = false;
    if (book_) {
        store_.remember_deck(memory_key(), deck().id);
    }
    load(series_id_, false);
}

void JitenWordsViewModel::load(int id, bool refresh) {
    series_id_ = id;
    update_failed_ = false;
    auto saved = client_.saved_series(id);
    if (!saved) {
        set_state(QStringLiteral("loading"));
        fetch_series(refresh);
        return;
    }
    // An unfinished figure is replaced as soon as Jiten can be asked.
    const bool fetch = refresh || saved->old() || !saved->value.deck.coverage;
    use_series(std::move(*saved));
    if (!fetch) {
        load_words(false);
        return;
    }
    use_saved_words();
    updating_ = true;
    set_state(QStringLiteral("ready"));
    fetch_series(refresh);
}

void JitenWordsViewModel::fetch_series(bool refresh) {
    with_checked_key([this, refresh] {
        client_.series(series_id_,
                       current<jiten::Series>([this, refresh](Answer<jiten::Series> answer) {
                           if (answer.value) {
                               use_series({std::move(*answer.value), QDateTime::currentDateTime()});
                           } else if (answer.failure == Failure::unauthorized ||
                                      state_ != QLatin1StringView("ready")) {
                               fail(answer.failure);
                               return;
                           } else {
                               update_failed_ = true;
                           }
                           load_words(refresh);
                       }));
    });
}

void JitenWordsViewModel::use_series(jiten::Saved<jiten::Series> series) {
    const bool same = series.value.deck.id == series_.deck.id;
    const int shown = deck().id;
    series_ = std::move(series.value);
    series_saved_at_ = series.saved_at;
    const auto show_deck = [this](int id) {
        const auto found = std::ranges::find(series_.episodes, id, &jiten::Deck::id);
        episode_index_ =
            found == series_.episodes.end() ? 0 : int(found - series_.episodes.begin()) + 1;
    };
    if (!same && book_) {
        if (const auto picked = store_.remembered_deck(memory_key())) {
            show_deck(*picked);
            return;
        }
        if (jiten::names_part(guessed_, series_.deck.name)) {
            guessed_episode_.reset();
        } else {
            guessed_episode_ =
                jiten::book_volume(guessed_, series_.deck.name, series_.episodes.size())
                    .value_or(1);
        }
    }
    // An episode that was missing may have been added since.
    if (!same || episode_missing_) {
        const auto found =
            guessed_episode_ ? jiten::episode_index(series_, *guessed_episode_) : std::nullopt;
        episode_index_ = found ? int(*found) + 1 : 0;
        // A work without episodes, such as a film, misses none.
        episode_missing_ = guessed_episode_ && !found && !series_.episodes.isEmpty();
    } else {
        // Episodes may have been added or removed before the one shown.
        show_deck(shown);
    }
}

bool JitenWordsViewModel::use_saved_words() {
    auto saved = client_.saved_unknown_words(deck().id);
    words_ =
        saved ? jiten::words_to_learn(std::move(saved->value), word_count()) : QList<jiten::Word>();
    words_saved_at_ = saved ? saved->saved_at : QDateTime();
    // The account's words may have changed since, as the figures did. Files keep
    // whole seconds.
    return saved && !saved->old() &&
        saved->saved_at.toSecsSinceEpoch() >= series_saved_at_.toSecsSinceEpoch();
}

void JitenWordsViewModel::load_words(bool refresh) {
    const bool recent = use_saved_words();
    updating_ = refresh || !recent;
    set_state(QStringLiteral("ready"));
    if (!updating_) {
        return;
    }
    with_checked_key([this] {
        client_.unknown_words(
            deck().id, current<QList<jiten::Word>>([this](Answer<QList<jiten::Word>> answer) {
                if (answer.value) {
                    words_ = jiten::words_to_learn(std::move(*answer.value), word_count());
                    words_saved_at_ = QDateTime::currentDateTime();
                } else if (answer.failure == Failure::unauthorized || !words_saved_at_.isValid()) {
                    fail(answer.failure);
                    return;
                } else {
                    update_failed_ = true;
                }
                updating_ = false;
                set_state(QStringLiteral("ready"));
            }));
    });
}

}  // namespace niratan::viewmodels
