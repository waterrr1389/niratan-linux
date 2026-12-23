// SPDX-License-Identifier: GPL-3.0-or-later
// MpvItem's chapter and track lists, read from mpv's chapter-list and
// track-list nodes on each poll that reports a change.

#include "mpv_item.h"

#include <QString>
#include <QUrl>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

#include <mpv/client.h>

#include <algorithm>
#include <utility>

namespace {

QVariantMap node_fields(const mpv_node& node) {
    QVariantMap fields;
    if (node.format != MPV_FORMAT_NODE_MAP || node.u.list == nullptr) {
        return fields;
    }
    for (int i = 0; i < node.u.list->num; ++i) {
        const QString key = QString::fromUtf8(node.u.list->keys[i]);
        const mpv_node& value = node.u.list->values[i];
        switch (value.format) {
            case MPV_FORMAT_STRING:
                fields.insert(key, QString::fromUtf8(value.u.string));
                break;
            case MPV_FORMAT_FLAG:
                fields.insert(key, value.u.flag != 0);
                break;
            case MPV_FORMAT_INT64:
                fields.insert(key, qlonglong(value.u.int64));
                break;
            case MPV_FORMAT_DOUBLE:
                fields.insert(key, value.u.double_);
                break;
            default:
                break;
        }
    }
    return fields;
}

QVariantList node_list(mpv_handle* handle, const char* name) {
    mpv_node node{};
    if (mpv_get_property(handle, name, MPV_FORMAT_NODE, &node) < 0) {
        return {};
    }
    QVariantList list;
    if (node.format == MPV_FORMAT_NODE_ARRAY && node.u.list != nullptr) {
        list.reserve(node.u.list->num);
        for (int i = 0; i < node.u.list->num; ++i) {
            list.append(node_fields(node.u.list->values[i]));
        }
    }
    mpv_free_node_contents(&node);
    return list;
}

}  // namespace

void MpvItem::refresh_chapters() {
    QVariantList chapters;
    const QVariantList nodes = node_list(handle_, "chapter-list");
    for (qsizetype i = 0; i < nodes.size(); ++i) {
        const QVariantMap fields = nodes[i].toMap();
        const auto start_key = QStringLiteral("time");
        if (!fields.contains(start_key)) {
            continue;
        }
        const double start = fields.value(start_key).toDouble();
        QVariantMap entry{
            {QStringLiteral("id"), int(i)},
            {QStringLiteral("title"), fields.value(QStringLiteral("title")).toString()},
            {QStringLiteral("start"), start},
        };
        // A chapter ends at the next later start or the media end.
        double end = start;
        for (const QVariant& other : nodes) {
            const double candidate = other.toMap().value(start_key, start).toDouble();
            if (candidate > start && (end <= start || candidate < end)) {
                end = candidate;
            }
        }
        if (end <= start && duration_ > start) {
            end = duration_;
        }
        if (end > start) {
            entry.insert(QStringLiteral("duration"), end - start);
        }
        chapters.append(entry);
    }
    if (chapters_ != chapters) {
        chapters_ = std::move(chapters);
        emit chaptersChanged();
    }
}

QVariantList MpvItem::current_track_fields() const {
    return node_list(handle_, "track-list");
}

void MpvItem::refresh_tracks() {
    QVariantList tracks;
    QUrl subtitle_document;
    const int sid = static_cast<int>(get_double("sid", -1.0));
    const int secondary = static_cast<int>(get_double("secondary-sid", 0.0));
    for (const QVariant& node : current_track_fields()) {
        const QVariantMap fields = node.toMap();
        const QString type = fields.value(QStringLiteral("type")).toString();
        const int id = fields.value(QStringLiteral("id")).toInt();
        const QString external = fields.value(QStringLiteral("external-filename")).toString();
        if (type == QStringLiteral("sub") && id == sid && !external.isEmpty()) {
            // The player only imports local subtitle documents. A subtitle
            // URL supplied by mpv must not turn into a local file read.
            if (external.startsWith(QLatin1Char('/'))) {
                subtitle_document = QUrl::fromLocalFile(external);
            }
        }
        QVariantMap track{
            {QStringLiteral("type"), type},
            {QStringLiteral("id"), id},
            {QStringLiteral("title"), fields.value(QStringLiteral("title")).toString()},
            {QStringLiteral("language"), fields.value(QStringLiteral("lang")).toString()},
            {QStringLiteral("codec"), fields.value(QStringLiteral("codec")).toString()},
            {QStringLiteral("isImage"), fields.value(QStringLiteral("image")).toBool()},
            {QStringLiteral("isForced"), fields.value(QStringLiteral("forced")).toBool()},
            // mpv marks the secondary track selected too; rows keep the primary.
            {QStringLiteral("isSelected"),
             fields.value(QStringLiteral("selected")).toBool() &&
                 (type != QStringLiteral("sub") || id == sid)},
            {QStringLiteral("isSecondary"), type == QStringLiteral("sub") && id == secondary},
            {QStringLiteral("isExternal"),
             fields.value(QStringLiteral("external")).toBool() || !external.isEmpty()},
            {QStringLiteral("externalFilename"), external},
        };
        const auto index = fields.value(QStringLiteral("ff-index"));
        if (index.isValid()) {
            track.insert(QStringLiteral("ffIndex"), index);
        }
        tracks.append(track);
    }
    if (selected_subtitle_id_ != sid) {
        update_selected_subtitle(sid);
    }
    if (secondary_subtitle_id_ != std::max(secondary, 0)) {
        secondary_subtitle_id_ = std::max(secondary, 0);
        emit secondarySubtitleChanged();
    }
    if (tracks_ != tracks) {
        tracks_ = std::move(tracks);
        emit tracksChanged();
    }
    if (sid > 0 && subtitle_document_ != subtitle_document) {
        subtitle_document_ = subtitle_document;
        if (subtitle_document_.isEmpty()) {
            emit subtitleDocumentChanged({}, {}, false);
        } else {
            const auto bytes =
                niratan::player::read_subtitle_document(subtitle_document_.toLocalFile());
            emit subtitleDocumentChanged(subtitle_document_, bytes.value_or(QByteArray{}),
                                         bytes.has_value());
        }
    }
}
