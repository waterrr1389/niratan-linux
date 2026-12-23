// SPDX-License-Identifier: GPL-3.0-or-later
//
// Finding the work a video or a season belongs to on a subtitle site, for the
// view models that then choose among its files.
//
// The active profile's language picks the site: Jimaku for Japanese, SubDL for
// English. chooseSite() changes it until something else is opened. The entry the
// user confirmed for the title before, or else the only one that is certainly
// the work, is taken; otherwise the user picks one.

#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "services/subtitles/subtitle_site.h"

namespace niratan::viewmodels {

class SubtitleTitleViewModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    // idle, needsKey, loading, choosing or failed, or one of the states a
    // derived class adds once the entry is known.
    Q_PROPERTY(QString state READ state NOTIFY changed)
    // What to tell the user about the state; may be empty.
    Q_PROPERTY(QString message READ message NOTIFY changed)
    // The sites with their languages, and the one searched.
    Q_PROPERTY(QStringList sites READ sites CONSTANT)
    Q_PROPERTY(int siteIndex READ site_index NOTIFY changed)
    Q_PROPERTY(QString siteName READ site_name NOTIFY changed)
    // Its page in Settings, as MainWindow.showSettings() takes it.
    Q_PROPERTY(QString settingsSection READ settings_section NOTIFY changed)
    Q_PROPERTY(QString query READ query NOTIFY changed)
    // Rows of {title, detail}.
    Q_PROPERTY(QVariantList candidates READ candidates NOTIFY changed)
    // What to read while there is no key.
    Q_PROPERTY(QString keyHint READ key_hint NOTIFY changed)
    // Shown instead of the candidates when there are none.
    Q_PROPERTY(QString chooserHint READ chooser_hint NOTIFY changed)
    // A search can be left for the entry shown before it.
    Q_PROPERTY(bool canCancel READ can_cancel NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString pageUrl READ page_url NOTIFY changed)

   public:
    ~SubtitleTitleViewModel() override;

    QString state() const { return state_; }
    QString message() const { return message_; }
    QStringList sites() const;
    int site_index() const { return site_index_; }
    QString site_name() const { return site().name(); }
    QString settings_section() const;
    QString query() const { return query_; }
    QVariantList candidates() const;
    QString key_hint() const;
    QString chooser_hint() const;
    bool can_cancel() const { return entry_ && searching_; }
    QString title() const { return entry_ ? entry_->title() : QString(); }
    QString page_url() const { return entry_ ? entry_->page_url : QString(); }

    Q_INVOKABLE void chooseSite(int index);
    Q_INVOKABLE void retry();
    Q_INVOKABLE void search(const QString& text);
    Q_INVOKABLE void cancelSearch();
    Q_INVOKABLE void chooseEntry(int index);

   signals:
    void changed();

   protected:
    explicit SubtitleTitleViewModel(QObject* parent);

    // The entry is known, and its files are to be asked for.
    virtual void load_files() = 0;
    // Another site was chosen; what is open is to be looked for there.
    virtual void open_again() = 0;
    virtual bool site_may_change() const { return true; }
    // Another entry takes the place of the one shown before.
    virtual void entry_replaced() {}
    // Every request made so far has ended.
    virtual void requests_ended() {}

    // Asks for the entry's files; without an answer the state tells why.
    void ask_for_files(const subtitles::Scope& scope,
                       std::function<void(QList<subtitles::SiteFile>)> take);

    // Goes back to the site of the active profile's language.
    void use_profile_site();
    // Looks for the work of a video, or forgets everything about it.
    void find_title(const QString& video_path, const subtitles::VideoName& name);
    void forget_title();

    // Ends every request made with context() so far.
    void end_requests();
    QObject* context() const { return context_.get(); }
    void set_state(const QString& state, const QString& message = {});
    void fail(remote::Failure failure);

    subtitles::Site& site() const { return *all_sites_.at(site_index_); }
    // For what goes on whichever site is in use.
    const std::vector<std::unique_ptr<subtitles::Site>>& all_sites() const { return all_sites_; }
    const std::optional<subtitles::Entry>& entry() const { return entry_; }
    // Of the file downloaded last for this title.
    const QString& release() const { return release_; }
    // The entry and release are the ones to use for this title from now on.
    void remember(const QString& release);

   private:
    // What the user's choice is remembered by. Without a year it is the title.
    QString memory_key() const;
    void find();
    void show_entry(const subtitles::Entry& entry);

    std::vector<std::unique_ptr<subtitles::Site>> all_sites_;
    int site_index_ = 0;
    // What the running requests belong to.
    std::unique_ptr<QObject> context_;
    subtitles::Search guessed_;
    bool may_search_ = true;
    QString release_;
    QString state_ = QStringLiteral("idle");
    QString message_;
    QString query_;
    bool searching_ = false;
    // The query was sent, so that no candidates mean the site has none.
    bool searched_ = false;
    QList<subtitles::Entry> candidates_;
    std::optional<subtitles::Entry> entry_;
};

}  // namespace niratan::viewmodels
