// SPDX-License-Identifier: GPL-3.0-or-later

#include "reader_view_model_state.h"

#include <QUuid>

#include <utility>
#include <vector>

#include "services/reader/book_search.h"

namespace niratan::viewmodels {

QVariantList ReaderViewModel::highlights() const {
    QVariantList rows;
    if (!state_->session) {
        return rows;
    }
    const auto entries =
        books::highlights_in_range(state_->highlights, 0, state_->session->info().character_count);
    // The same chapter labels as search, so a passage sits under one header
    // in both tabs (reader::search_labels, search_label_at).
    const auto labels =
        reader::search_labels(state_->session->contents(), state_->session->spine_count());
    for (const auto& hit : entries) {
        const auto position = state_->session->position_for_character(hit.character);
        if (!position) {
            continue;
        }
        rows.append(QVariantMap{
            {QStringLiteral("id"), QString::fromStdString(hit.id)},
            {QStringLiteral("spine"), position->first},
            {QStringLiteral("label"), reader::search_label_at(labels, position->first)},
            {QStringLiteral("text"), QString::fromStdString(hit.text).trimmed()},
            {QStringLiteral("character"), hit.character},
            {QStringLiteral("color"), QString::fromStdString(hit.color)},
        });
    }
    return rows;
}

QString ReaderViewModel::highlightScript(const QString& color) const {
    if (!state_->session || state_->restoring || !books::is_highlight_color(color.toStdString())) {
        return {};
    }
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    return QStringLiteral("(function() { const id = '%1';"
                          "const mark = window.hoshiHighlights?.createHighlight('%2', id);"
                          "return mark ? { ...mark, id } : null; })()")
        .arg(id, color);
}

void ReaderViewModel::addHighlight(const QString& script_url, const QString& color,
                                   const QVariant& creation) {
    if (!state_->session || script_url != chapter_url() ||
        !books::is_highlight_color(color.toStdString())) {
        return;
    }
    const auto data = creation.toMap();
    bool valid_start = false;
    bool valid_offset = false;
    const int start = data.value(QStringLiteral("start")).toInt(&valid_start);
    const int offset = data.value(QStringLiteral("offset")).toInt(&valid_offset);
    const auto id = data.value(QStringLiteral("id")).toString();
    const auto text = data.value(QStringLiteral("text")).toString();
    const int chapter_start = state_->session->character_offset(state_->chapter_index, 0);
    const int chapter_end = state_->session->character_offset(state_->chapter_index, 1);
    if (!valid_start || !valid_offset || start < 0 || start >= chapter_end - chapter_start ||
        offset < 0 || QUuid(id).isNull() || text.isEmpty()) {
        return;
    }
    auto highlights = state_->highlights;
    highlights.push_back({id.toStdString(), chapter_start + start, offset, text.toStdString(),
                          color.toStdString(), books::reference_now(), std::nullopt});
    if (state_->storage.save_highlights(state_->book.folder, highlights)) {
        state_->highlights = std::move(highlights);
        emit highlightsChanged();
    } else {
        reload_document();
    }
}

void ReaderViewModel::removeHighlight(const QString& id) {
    if (!state_->session) {
        return;
    }
    auto highlights = state_->highlights;
    if (std::erase_if(
            highlights,
            [&id](const auto& entry) { return QString::fromStdString(entry.id) == id; }) != 0 &&
        state_->storage.save_highlights(state_->book.folder, highlights)) {
        state_->highlights = std::move(highlights);
        emit highlightsChanged();
        reload_document();
    }
}

}  // namespace niratan::viewmodels
