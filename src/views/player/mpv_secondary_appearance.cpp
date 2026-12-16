// SPDX-License-Identifier: GPL-3.0-or-later
// The secondary subtitle's size and position (Linux extension,
// notes/specs/player-secondary-appearance.md): the mapping and its mpv and
// libass sources are in services/player/secondary_subtitle_layout.h; the
// rules a caller needs are in mpv_item.h.

#include "mpv_item.h"

#include "services/player/secondary_subtitle_layout.h"

#include <QByteArray>
#include <QChar>
#include <QFont>
#include <QGlyphRun>
#include <QQuickWindow>
#include <QRawFont>
#include <QString>
#include <QTextLayout>

#include <cmath>

namespace {

qint16 table_int16(const QByteArray& table, qsizetype offset) {
    if (offset + 2 > table.size()) {
        return 0;
    }
    const auto high = static_cast<quint8>(table.at(offset));
    const auto low = static_cast<quint8>(table.at(offset + 1));
    return static_cast<qint16>((high << 8) | low);
}

// The face Qt draws U+4E2D with in family, as fontconfig picks it for libass.
QRawFont secondary_face(const QString& family) {
    QFont font(family.isEmpty() ? QStringLiteral("sans-serif") : family);
    if (family.isEmpty()) {
        font.setStyleHint(QFont::SansSerif);
    }
    QTextLayout layout(QString(QChar(0x4E2D)), font);
    layout.beginLayout();
    layout.createLine();
    layout.endLayout();
    const auto runs = layout.glyphRuns();
    return runs.isEmpty() ? QRawFont::fromFont(font) : runs.constFirst().rawFont();
}

// (ascender - descender) / unitsPerEm as libass set_font_metrics takes them:
// OS/2 usWinAscent + usWinDescent (read as signed shorts), else FreeType's
// ascender - descender from hhea, else sTypoAscender - sTypoDescender, else
// the head bounding box. 0 when the face
// has none of them.
double face_height_per_em(const QRawFont& face) {
    const double units = face.isValid() ? face.unitsPerEm() : 0.0;
    if (!(units > 0)) {
        return 0.0;
    }
    const QByteArray os2 = face.fontTable("OS/2");
    int height = table_int16(os2, 74) + table_int16(os2, 76);
    if (height == 0) {
        const QByteArray hhea = face.fontTable("hhea");
        height = table_int16(hhea, 4) - table_int16(hhea, 6);
    }
    if (height == 0) {
        height = table_int16(os2, 68) - table_int16(os2, 70);
    }
    if (height == 0) {
        const QByteArray head = face.fontTable("head");
        height = table_int16(head, 42) - table_int16(head, 38);
    }
    return height / units;
}

}  // namespace

void MpvItem::apply_secondary_appearance() {
    const auto& settings = video_settings_;
    const QString family = settings.value("videoSubtitleFontFamily").toString();
    if (!secondary_face_resolved_ || family != secondary_face_family_) {
        secondary_face_family_ = family;
        secondary_face_resolved_ = true;
        secondary_height_per_em_ = face_height_per_em(secondary_face(family));
    }
    const QQuickWindow* view = window();
    const double ratio = view != nullptr ? view->effectiveDevicePixelRatio() : 1.0;
    set_property("sub-scale-with-window", true);
    set_property("sub-scale-by-window", false);
    set_property("sub-use-margins", false);
    set_property("secondary-sub-scale",
                 niratan::player::secondary_subtitle_scale(
                     settings.value("videoSecondarySubtitleFontSize").toDouble(),
                     settings.value("videoSubtitleFontSize").toDouble(), ratio,
                     secondary_height_per_em_));
    set_property("secondary-sub-pos",
                 niratan::player::secondary_subtitle_position(
                     settings.value("videoSecondarySubtitleVerticalPositionFraction").toDouble()));
    apply_secondary_visibility();
}

void MpvItem::itemChange(ItemChange change, const ItemChangeData& value) {
    QQuickFramebufferObject::itemChange(change, value);
    if (change == ItemSceneChange || change == ItemDevicePixelRatioHasChanged) {
        apply_secondary_appearance();
    }
}
