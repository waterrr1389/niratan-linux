// SPDX-License-Identifier: GPL-3.0-or-later
//
// Finding the work a video or a season belongs to on Jimaku, for the view
// models that then choose among its files.
//
// The entry the user confirmed for the title before, or else the only one of
// exactly that name, is taken; otherwise the user picks one.

#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <memory>
#include <optional>

#include "services/jimaku/jimaku_account.h"
#include "services/subtitles/subtitle_match.h"

namespace niratan::viewmodels {

class JimakuTitleViewModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    // idle, needsKey, loading, choosing or failed, or one of the states a
    // derived class adds once the entry is known.
    Q_PROPERTY(QString state READ state NOTIFY changed)
    // What to tell the user about the state; may be empty.
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString query READ query NOTIFY changed)
    // Rows of {title, detail}.
    Q_PROPERTY(QVariantList candidates READ candidates NOTIFY changed)
    // A search can be left for the entry shown before it.
    Q_PROPERTY(bool canCancel READ can_cancel NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString pageUrl READ page_url NOTIFY changed)

   public:
    ~JimakuTitleViewModel() override;

    QString state() const { return state_; }
    QString message() const { return message_; }
    QString query() const { return query_; }
    QVariantList candidates() const;
    bool can_cancel() const { return entry_ && searching_; }
    QString title() const { return entry_ ? entry_->name : QString(); }
    QString page_url() const;

    Q_INVOKABLE void retry();
    Q_INVOKABLE void search(const QString& text);
    Q_INVOKABLE void cancelSearch();
    Q_INVOKABLE void chooseEntry(int index);

   signals:
    void changed();

   protected:
    explicit JimakuTitleViewModel(QObject* parent);

    // The entry is known, and its files are to be asked for.
    virtual void load_files() = 0;
    // Asks for the entry's files; without an answer the state tells why.
    void ask_for_files(std::function<void(QList<jimaku::RemoteFile>)> take);
    // Another entry takes the place of the one shown before.
    virtual void entry_replaced() {}
    // Every request made so far has ended.
    virtual void requests_ended() {}

    // Looks for a title guessed from a name, or forgets everything about it. The
    // year the name states, if any, tells apart works of the same title.
    void find_title(const QString& guessed, const QString& year);
    void forget_title();

    // Ends every request made with context() so far.
    void end_requests();
    QObject* context() const { return context_.get(); }
    void set_state(const QString& state, const QString& message = {});
    void fail(jimaku::Failure failure);

    jimaku::Account& account() const { return *account_; }
    const std::optional<jimaku::Entry>& entry() const { return entry_; }
    // Tells what is wanted about the entry (see subtitles::know_entry).
    void know_entry(subtitles::Wanted& wanted) const;
    // Of the file downloaded last for this title.
    const QString& release() const { return release_; }
    // The entry and release are the ones to use for this title from now on.
    void remember(const QString& release);

   private:
    // What the user's choice is remembered by. Without a year it is the title.
    QString memory_key() const;
    void find();
    void show_entry(const jimaku::Entry& entry);

    std::shared_ptr<jimaku::Account> account_;
    // What the running requests belong to.
    std::unique_ptr<QObject> context_;
    QString guessed_;
    QString year_;
    QString release_;
    QString state_ = QStringLiteral("idle");
    QString message_;
    QString query_;
    bool searching_ = false;
    QList<jimaku::Entry> candidates_;
    std::optional<jimaku::Entry> entry_;
};

}  // namespace niratan::viewmodels
