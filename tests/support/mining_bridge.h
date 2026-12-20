// SPDX-License-Identifier: GPL-3.0-or-later
//
// The lookup surface's mining bridge as the flow tests stand it in, and the
// feedback payload the view model sends back through it.
//
// MiningBridgeProbe exposes the same methods the dictionaryBridge of
// ReaderLookupSurface.qml and VideoLookupSurface.qml does, so the popup reaches
// the view model unchanged; each call is re-emitted as a signal the test
// connects to, and replyReady carries the view model's answer back. A test
// target that uses it lists this header among its sources so AUTOMOC sees
// the Q_OBJECT class.
//
// mining_payload builds the map miningFeedback carries: status and message,
// and noteID only when note_id is not empty.

#pragma once

#include <QObject>
#include <QString>
#include <QVariant>
#include <QVariantMap>

namespace niratan::test {

class MiningBridgeProbe : public QObject {
    Q_OBJECT

   public slots:
    void mineEntry(int id, const QVariant& data) { emit mineReceived(id, data); }
    void duplicateCheck(int id, const QVariant& word) { emit duplicateReceived(id, word); }
    void openAnkiNote(const QVariant& ids) { emit openReceived(ids); }
    void miningFeedback(const QVariant& data) { emit feedbackReceived(data); }

   signals:
    void mineReceived(int id, const QVariant& data);
    void duplicateReceived(int id, const QVariant& word);
    void openReceived(const QVariant& ids);
    void feedbackReceived(const QVariant& data);
    void replyReady(int id, const QVariant& payload);
};

inline QVariantMap mining_payload(const QString& status, const QString& message,
                                  const QString& note_id = {}) {
    QVariantMap payload{{"status", status}, {"message", message}};
    if (!note_id.isEmpty()) {
        payload.insert("noteID", note_id);
    }
    return payload;
}

}  // namespace niratan::test
