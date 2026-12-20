// SPDX-License-Identifier: GPL-3.0-or-later
//
// Follows Features/Popup/PopupWebView.swift (Coordinator.userContentController
// and updateUIView), Features/Popup/PopupView.swift (buildContent, onMine,
// onMiningFeedback, mineEntry, showMiningToast and showAnkiNoteButton),
// Features/Popup/AnkiMining.swift (preflightAnkiMining, mineAnkiEntry and
// webPayload), Core/AnkiManager.swift (duplicateLookup, openNotesInAnki) and
// Features/Popup/popup.js (mineEntry, mineEntryAtIndex, openAnkiNoteAtIndex,
// createEntryHeader and applyAnkiDuplicateLookup).
//
// Mining accepts any string-to-string map, including absent or extra keys.
// Capture the active profile and the host context for the attempt. The
// services own profile activation, deck/model and duplicate preflight, and
// the add; the add must not repeat preflight. Publish the result toast before
// replying. Request IDs correlate replies with the page's promises; an
// invalid mine or duplicate body completes without a payload.
//
// Opening Anki is one-way: parse the string array as decimal int64, then
// browse once for the distinct positive IDs in order. The page releases text
// focus before dispatch. Feedback is also one-way; ignore malformed bodies and
// unknown statuses. A missing message is empty and an invalid note ID is
// absent. Pending is only a toast status. A new toast replaces the current
// toast and restarts its 2.2-second lifetime. Failed feedback is not logged.
//
// The dictionary page has no document context beyond the sentence. The reader
// supplies the sentence, its document title and cover through setContext. The
// video screen supplies setVideoContext instead; it is cleared by setContext
// and clearVideoContext, so a reader or dictionary mine never carries video
// fields.
//
// A video mine follows PopupView.mineEntry: preflight first, then the capture,
// then the add with the same preflight already passed. The capture follows
// VideoMiningCoordinator.context: needs flags come from the field mappings,
// getMediaDirPath is requested only when a capture is needed, the frame and
// clip carry the deterministic direct-media names, and an existing
// destination is reused without a new capture. A requested screenshot emits
// screenshotRequested(path); the page writes the still there and answers
// screenshotFinished(ok). A clip is cut and encoded by services/player/
// audio_clip. Without a usable media directory the captured temporary paths
// reach the add as uploads. Only one capture answers a screenshot at a time,
// so a later video mine waits in request order for the pending one to finish;
// the completed capture is released before its add and the next capture start.
// The card sees the same names, fields and failure messages as Swift.
//
// Screenshot and clip failures fail the add with the capture's message.
//
// A reader mine with an exact {sasayaki-audio} mapping and a cue from the
// popup requests the cue's clip after the preflight and adds only after the
// answer, with the profile captured at the start. The request carries the cue
// id, the selection's sentence and the settings' format and bitrate; an empty
// answer adds without audio. Without a cue, with no exact mapping, or on a
// video the add goes out as before, and a video keeps its video-audio bucket.
//
// The frame and clip run one after the other, and the card waits for both.
// imageCompressionQuality reaches the deterministic name but not the still,
// because mpv writes it directly as a JPEG. An AVIF request captures a JPEG
// still, and AVIF tokens remain name-only.
//
// PopupView.mineEntry adds after its preflight whether or not the popup still
// shows. A mine whose host is destroyed during the preflight goes on to the
// add or the queue when it has no video context and no Sasayaki cue (those
// need the page that owns the host; the video layer keeps such hosts alive);
// its result goes to the feedback target's toast, as does the result of a
// released host the video layer keeps alive for its capture. Each mine holds
// the shared backend until its completion is gone.
//
// A popup reserves its mine (reserveMine) before the word audio loads, so a
// selection or Back in the card meanwhile does not move the mine to the step
// then shown; the reservation is what the mine keeps of its model: the
// document context, the video context and the Sasayaki cue as they were
// then, so a closed popup or a later lookup does not change the card.
//
// The ordered term dictionaries come from the active profile's
// dictionary_config.json and the installed scan; they are reloaded before the
// popup options are computed and at the start of an add, then captured in the
// attempt so the card build does not read them again. The cover URL is for
// rendered text; an attachment needs a separate local cover path.
// The next mining, duplicate or browse command uses the shared transport
// saved by Anki settings. Changing the URL or key replaces the client without
// canceling requests that already went out on the previous transport.

#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "models/dictionary/term_dictionary.h"

namespace niratan::viewmodels {

class MiningViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString toastStatus READ toast_status NOTIFY toastChanged)
    Q_PROPERTY(QString toastMessage READ toast_message NOTIFY toastChanged)
    Q_PROPERTY(QString toastNoteId READ toast_note_id NOTIFY toastChanged)

   public:
    explicit MiningViewModel(QObject* parent = nullptr);
    ~MiningViewModel() override;

    // Empty status means hidden. A note ID, if present, is a decimal string.
    QString toast_status() const;
    QString toast_message() const;
    QString toast_note_id() const;

    Q_INVOKABLE void setContext(const QString& sentence, const QString& documentTitle,
                                const QString& coverUrl, const QString& coverPath);
    // The model whose toast shows the results of this model's mines from now
    // on, set when a lookup step is released while a mine may be in flight.
    // Replies still come from this model. Without a target a mine's result
    // shows on this model while it lives and nowhere once it is gone.
    Q_INVOKABLE void setFeedbackTarget(niratan::viewmodels::MiningViewModel* target);
    void set_term_dictionaries(std::vector<anki::TermDictionary> dictionaries);

    // The lookup popup's cue for the next mine, set before every mineEntry.
    // Empty means the popup has no cue, so a {sasayaki-audio} mapping stays
    // out of the note.
    Q_INVOKABLE void setSasayakiCue(const QString& cueId);
    // The page's answer to sasayakiAudioRequested: the first pending mine adds
    // with these bytes, or without audio when they are empty. `url` is the
    // cue clip's media-server URL for a composite {sasayaki-audio} mapping.
    Q_INVOKABLE void sasayakiAudioReady(const QByteArray& data, const QString& url = QString());

    // The video screen's mining context. Keys: path, title, audioStreamIndex,
    // cueText, cueStart, cueEnd, optional sentence (the card's sentence when it
    // differs from the cue, as for a popup selection), optional
    // previousCueText/nextCueText,
    // subtitleDelay and duration. Anything that is not a map clears it; so
    // does setContext.
    Q_INVOKABLE void setVideoContext(const QVariant& video);
    Q_INVOKABLE void clearVideoContext();

    // The page's answer to screenshotRequested. Ignored when no capture is
    // waiting for it.
    Q_INVOKABLE void screenshotFinished(bool ok);
    // Empty means ffmpeg on PATH.
    void set_ffmpeg_path(QString ffmpeg);

    // Popup script globals from the active profile, before rendering entries.
    Q_INVOKABLE QVariantMap popupMiningOptions();

    // Reserves and runs a mine for this model at once.
    Q_INVOKABLE void mineEntry(int requestId, const QVariant& content);
    // Binds a mine to this model before its content is ready: the context,
    // video context and cue now; the replies later come from this model and
    // the toast from it or its feedback target. Returns a token for
    // mineReserved or cancelMine; without a backend mineReserved fails the
    // add on this model. The reservation is cancelled when `owner` is
    // destroyed first.
    Q_INVOKABLE int reserveMine(int requestId, QObject* owner = nullptr);
    // Runs the reserved mine with its content, on whichever model is called:
    // the reply comes from the model that reserved it. An unknown token
    // fails the add on this model.
    Q_INVOKABLE void mineReserved(int token, int requestId, const QVariant& content);
    // The content will not come: drops the reservation and answers its
    // request with no payload, so whoever keeps the model for the mine lets
    // it go. A failure `feedback` (miningFeedback's body) goes to the
    // reserving model's toast, or to its feedback target once released.
    Q_INVOKABLE void cancelMine(int token, const QVariant& feedback = QVariant());
    Q_INVOKABLE void duplicateCheck(int requestId, const QVariant& word);
    Q_INVOKABLE void openAnkiNote(const QVariant& noteIds);
    Q_INVOKABLE void miningFeedback(const QVariant& result);

    // Context-mining confirmation can publish the note command to the host.
    void show_anki_note_button(int entry_index, qint64 note_id);

   signals:
    // Mine: status (added, duplicate or failed), message and optional decimal
    // string noteID. Duplicate: isDuplicate (bool) and noteIDs (decimal string
    // array). An invalid request body has no payload.
    void replyReady(int requestId, const QVariant& payload);
    void toastChanged();
    void ankiNoteButtonRequested(int entryIndex, const QString& noteId);
    // The page captures a still at path and then calls screenshotFinished.
    void screenshotRequested(const QString& path);
    // The mine waits for the popup cue's clip: the cue id, the selection's
    // sentence and the settings' format (0 aac, 1 mp3) and bitrate. The page
    // answers through sasayakiAudioReady.
    void sasayakiAudioRequested(const QString& cueId, const QString& sentence, int format,
                                int bitrate);

   private:
    struct State;
    // The popup cue and the mines waiting for its clip, in request order.
    struct SasayakiState {
        QString cue;
        std::deque<std::function<void(QByteArray data, std::string extension)>> pending;
    };
    std::unique_ptr<State> state_;
    // Null until setSasayakiCue or the first request.
    std::unique_ptr<SasayakiState> sasayaki_state_;

    // Enqueues a cue-audio answer when the mine has a cue and returns true;
    // otherwise the caller adds now and this returns false.
    bool request_cue_audio(const QString& cue, const QString& sentence, int format, int bitrate,
                           std::function<void(QByteArray data, std::string extension)> add);
};

}  // namespace niratan::viewmodels
