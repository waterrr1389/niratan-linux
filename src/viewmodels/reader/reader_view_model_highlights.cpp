// SPDX-License-Identifier: GPL-3.0-or-later

#include "reader_view_model_state.h"

#include <QUuid>

#include <algorithm>
#include <ranges>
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
    const auto entry = std::ranges::find(highlights, id.toStdString(), &books::Highlight::id);
    if (entry == highlights.end()) {
        return;
    }
    std::pair removed{static_cast<std::size_t>(entry - highlights.begin()), *entry};
    highlights.erase(entry);
    highlights.swap(state_->highlights);
    if (!store_highlights()) {
        state_->highlights = std::move(highlights);
        return;
    }
    state_->removed_highlights.push_back(std::move(removed));
    emit removedHighlightsChanged();
}

bool ReaderViewModel::store_highlights() {
    if (!state_->storage.save_highlights(state_->book.folder, state_->highlights)) {
        return false;
    }
    emit highlightsChanged();
    reload_document();
    return true;
}

void ReaderViewModel::undoRemoveHighlight() {
    if (state_->removed_highlights.empty()) {
        return;
    }
    const auto without = state_->highlights;
    for (const auto& [index, entry] : std::views::reverse(state_->removed_highlights)) {
        const auto place = std::min(index, state_->highlights.size());
        state_->highlights.insert(state_->highlights.begin() + static_cast<std::ptrdiff_t>(place),
                                  entry);
    }
    if (store_highlights()) {
        finishRemoveHighlight();
    } else {
        state_->highlights = without;
    }
}

void ReaderViewModel::finishRemoveHighlight() {
    if (!std::exchange(state_->removed_highlights, {}).empty()) {
        emit removedHighlightsChanged();
    }
}

int ReaderViewModel::removed_highlight_count() const {
    return static_cast<int>(state_->removed_highlights.size());
}

}  // namespace niratan::viewmodels
