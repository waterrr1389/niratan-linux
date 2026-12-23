// SPDX-License-Identifier: GPL-3.0-or-later
//
// Words to Learn First: for one video or book, how much of it the user's Jiten account
// already covers, how hard it is, and the unknown words it uses most.
//
// open() guesses the work and episode from the file's name and takes Jiten's
// best match, unless Jiten lists another work of the same name, such as a
// drama beside the anime: then the user chooses. The work is remembered for
// every file with the same guessed title until the user replaces it (search,
// chooseTitle); cancelSearch() goes back to the work shown before a search.
// openBook() tells the work and volume from the book's title in the same way; a
// title without a number is the first volume, and a volume the user picks is
// remembered for that book.
//
// What was saved shows at once, without the network; `updating` is true while
// an old copy, or one that is missing, is fetched. A copy is old after a day,
// and words are also old once the work's figures are newer. `state` is one of
//   idle      nothing opened
//   needsKey  no API key is stored, or Jiten refused it (message says which)
//   loading
//   choosing  `candidates` lists works to pick from, none when nothing matched
//             or, with an empty `query`, before any search
//   ready     the figures and `words` show the chosen work and episode;
//             `words` is empty while `updating` when none were saved
//   failed    `message` says why; retry() tries again
//
// `episodes` names the work's episodes after an entry for the whole work;
// it is empty for a work without episodes, such as a film.

#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <optional>

#include "services/jiten/jiten_client.h"

namespace niratan::viewmodels {

class JitenWordsViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    // Whether a book is open, whose volumes are the episodes.
    Q_PROPERTY(bool book READ book NOTIFY changed)
    // The title guessed from the file, the beginning of the book's title, or
    // the user's last search.
    Q_PROPERTY(QString query READ query NOTIFY changed)
    // Maps of {title, detail}.
    Q_PROPERTY(QVariantList candidates READ candidates NOTIFY changed)
    // Whether cancelSearch() has a work to go back to.
    Q_PROPERTY(bool canCancel READ can_cancel NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    // "Anime", "Drama", "Film", "Novel", "Nonfiction" or "Web Novel"; empty when
    // the saved work does not say.
    Q_PROPERTY(QString kind READ kind NOTIFY changed)
    Q_PROPERTY(QStringList episodes READ episodes NOTIFY changed)
    Q_PROPERTY(int episodeIndex READ episode_index NOTIFY changed)
    // The file's episode or the book's volume when Jiten does not have it, until
    // the user picks one; -1 else.
    Q_PROPERTY(double missingEpisode READ missing_episode NOTIFY changed)
    // Jiten's own page of what is shown, the episode or the whole work.
    Q_PROPERTY(QString pageUrl READ page_url NOTIFY changed)
    // Percent of the running text made up of words the account knows or is
    // learning, rounded; -1 while the saved work lacks one of the two.
    Q_PROPERTY(int coverage READ coverage NOTIFY changed)
    Q_PROPERTY(QString difficulty READ difficulty NOTIFY changed)
    // Maps of {text, reading, meaning, occurrences}.
    Q_PROPERTY(QVariantList words READ words NOTIFY changed)
    Q_PROPERTY(bool updating READ updating NOTIFY changed)
    // When the figures were saved, once Jiten failed to give newer ones; empty
    // else.
    Q_PROPERTY(QString savedOn READ saved_on NOTIFY changed)

   public:
    explicit JitenWordsViewModel(QObject* parent = nullptr,
                                 const QString& base_url = jiten::Client::default_url());

    QString state() const { return state_; }
    QString message() const { return message_; }
    bool book() const { return book_; }
    QString query() const { return query_; }
    QVariantList candidates() const;
    bool can_cancel() const { return searching_ && series_.deck.id != 0; }
    QString title() const { return series_.deck.name; }
    QString kind() const;
    QStringList episodes() const;
    int episode_index() const { return episode_index_; }
    double missing_episode() const { return episode_missing_ ? guessed_episode_.value_or(-1) : -1; }
    QString page_url() const { return jiten::Client::page_url(deck().id); }
    int coverage() const;
    QString difficulty() const;
    QVariantList words() const;
    bool updating() const { return updating_; }
    QString saved_on() const;

    Q_INVOKABLE void open(const QString& path);
    Q_INVOKABLE void openBook(const QString& title);
    Q_INVOKABLE void close();
    Q_INVOKABLE void retry();
    // Asks Jiten again instead of showing the day's saved copy.
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void search(const QString& title);
    Q_INVOKABLE void cancelSearch();
    Q_INVOKABLE void chooseTitle(int index);
    Q_INVOKABLE void chooseEpisode(int index);

   signals:
    void changed();

   private:
    void set_state(const QString& state, const QString& message = {});
    void fail(jiten::Failure failure);
    // Wraps an answer's handler so that it is dropped once another request
    // has replaced this one.
    template <typename Value, typename Handler> auto current(Handler handler);

    void start(bool book, const QString& guessed);
    // The query before the user searches.
    QString guessed_query() const;
    void find_title();
    // Searches for each text in turn until a work matches the book's title and
    // no other has its name, or lets the user choose.
    void find_book(QStringList searches);
    // What the store remembers the open video's or book's work under.
    QString memory_key() const;
    // Goes on with the best match when it is the only work of its name, or
    // lets the user choose.
    void search_titles(const QString& title, bool take_best);
    // Remembers the work for the guessed title and shows it.
    void use_title(const jiten::Title& title);
    // Runs `proceed` once Jiten has accepted the key, or could not say.
    template <typename Proceed> void with_checked_key(Proceed proceed);
    // Shows the saved copy, then asks for what is missing, old or, with
    // refresh, everything.
    void load(int id, bool refresh);
    void fetch_series(bool refresh);
    void load_words(bool refresh);
    void use_series(jiten::Saved<jiten::Series> series);
    // Whether the saved words are recent enough to need no update.
    bool use_saved_words();
    const jiten::Deck& deck() const;
    qsizetype word_count() const;

    jiten::Store store_;
    jiten::Client client_;
    quint64 generation_ = 0;
    // Jiten accepted the key since open().
    bool key_checked_ = false;

    QString state_ = QStringLiteral("idle");
    QString message_;
    bool book_ = false;
    QString guessed_;
    std::optional<double> guessed_episode_;
    QString query_;
    QList<jiten::Title> candidates_;
    // The user's search replaces the work, up to the choice of another one.
    bool searching_ = false;
    int series_id_ = 0;
    jiten::Series series_;
    // Into episodes(): 0 is the whole work.
    int episode_index_ = 0;
    bool episode_missing_ = false;
    QList<jiten::Word> words_;
    bool updating_ = false;
    // Jiten failed to replace a saved copy that is shown.
    bool update_failed_ = false;
    QDateTime series_saved_at_;
    // Invalid while the deck's words are not known.
    QDateTime words_saved_at_;
};

}  // namespace niratan::viewmodels
