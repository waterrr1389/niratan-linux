// SPDX-License-Identifier: GPL-3.0-or-later

#include "book_search.h"

#include <QRegularExpression>

#include <algorithm>
#include <filesystem>

#include "services/reader/book_session.h"
#include "services/reader/character_normalizer.h"

namespace niratan::reader {
namespace {

QString visible_text(QString html) {
    constexpr auto flags =
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption;
    static const QRegularExpression body(QStringLiteral("<body[^>]*>.*?</body>"), flags);
    static const QRegularExpression ruby(QStringLiteral("<rt[^>]*>.*?</rt>"), flags);
    static const QRegularExpression scripts(QStringLiteral("<(script|style)[^>]*>.*?</\\1>"),
                                            flags);
    static const QRegularExpression tags(QStringLiteral("<[^>]+>"));
    if (auto match = body.match(html); match.hasMatch()) {
        html = match.captured();
    }
    html.remove(ruby).remove(scripts).remove(tags);
    return QString::fromStdString(decoded_character_references(html.toStdString()));
}

// Everything the reader counts, and the rarer ideographs it does not.
bool matchable(char32_t ch) {
    constexpr std::pair<char32_t, char32_t> ranges[]{
        {0x20000, 0x2a6df}, {0x2a700, 0x2b73f}, {0x2b740, 0x2b81f}, {0x2b820, 0x2ceaf},
        {0x2ceb0, 0x2ebef}, {0x30000, 0x3134f}, {0x31350, 0x323af},
    };
    return is_countable(ch) ||
        std::ranges::any_of(ranges, [ch](auto r) { return r.first <= ch && ch <= r.second; });
}

qsizetype countable_scalars(QStringView text) {
    return std::ranges::count_if(text.toUcs4(), is_countable);
}

QString query_text(const QString& query) {
    QString result;
    for (char32_t ch : visible_text(query).toUcs4()) {
        if (matchable(ch)) {
            result.append(QString::fromUcs4(&ch, 1));
        }
    }
    return result;
}

}  // namespace

bool has_searchable_text(const QString& query) {
    return !query_text(query).isEmpty();
}

std::vector<SearchHit> search_book(const std::vector<SearchChapter>& chapters, const QString& query,
                                   int limit) {
    const QString needle = query_text(query);
    if (limit <= 0 || needle.isEmpty()) {
        return {};
    }
    std::vector<SearchHit> hits;
    QString label;
    for (const SearchChapter& chapter : chapters) {
        if (chapter.label) {
            label = *chapter.label;
        }
        QString searchable;
        std::vector<qsizetype> search_offsets;
        std::vector<qsizetype> display_offsets;
        QString display;
        bool pending_space = false;
        for (char32_t ch : visible_text(chapter.markup).toUcs4()) {
            if (QChar::isSpace(ch)) {
                pending_space = !display.isEmpty();
                continue;
            }
            if (pending_space) {
                display_offsets.push_back(display.size());
                display.append(QLatin1Char(' '));
                pending_space = false;
            }
            const QString scalar = QString::fromUcs4(&ch, 1);
            if (matchable(ch)) {
                for (qsizetype unit = 0; unit < scalar.size(); ++unit) {
                    search_offsets.push_back(static_cast<qsizetype>(display_offsets.size()));
                }
                searchable.append(scalar);
            }
            display_offsets.push_back(display.size());
            display.append(scalar);
        }
        const auto end = static_cast<qsizetype>(display_offsets.size());
        display_offsets.push_back(display.size());
        qsizetype from = 0;
        qsizetype preceding = 0;
        while (static_cast<int>(hits.size()) < limit) {
            const qsizetype start = searchable.indexOf(needle, from, Qt::CaseInsensitive);
            if (start < 0) {
                break;
            }
            preceding += countable_scalars(QStringView(searchable).mid(from, start - from));
            const qsizetype first = search_offsets[static_cast<std::size_t>(start)];
            const qsizetype last =
                search_offsets[static_cast<std::size_t>(start + needle.size() - 1)] + 1;
            const auto slice_start = std::max<qsizetype>(0, first - 24);
            const auto slice_end = std::min(end, last + 48);
            const QString prefix = slice_start > 0 ? QStringLiteral("...") : QString();
            const QString suffix = slice_end < end ? QStringLiteral("...") : QString();
            const auto left = display_offsets[static_cast<std::size_t>(slice_start)];
            const auto match_start =
                prefix.size() + display_offsets[static_cast<std::size_t>(first)] - left;
            const auto match_end =
                prefix.size() + display_offsets[static_cast<std::size_t>(last)] - left;
            hits.push_back(
                {chapter.spine_index, chapter.character_start + static_cast<int>(preceding), label,
                 prefix +
                     display.mid(left,
                                 display_offsets[static_cast<std::size_t>(slice_end)] - left) +
                     suffix,
                 static_cast<int>(match_start), static_cast<int>(match_end)});
            from = start + needle.size();
            preceding += countable_scalars(needle);
        }
        if (static_cast<int>(hits.size()) == limit) {
            break;
        }
    }
    return hits;
}

std::vector<std::optional<QString>> search_labels(const std::vector<ContentsEntry>& contents,
                                                  int spine_count) {
    std::vector<std::optional<QString>> labels(static_cast<std::size_t>(std::max(spine_count, 0)));
    std::vector<int> depths(labels.size(), -1);
    for (const ContentsEntry& entry : contents) {
        if (entry.spine_index < 0 || entry.spine_index >= spine_count) {
            continue;
        }
        const auto index = static_cast<std::size_t>(entry.spine_index);
        if (entry.level > depths[index]) {
            depths[index] = entry.level;
            labels[index] = QString::fromStdString(entry.title);
        }
    }
    return labels;
}

QString search_label_at(const std::vector<std::optional<QString>>& labels, int spine_index) {
    if (spine_index < 0 || static_cast<std::size_t>(spine_index) >= labels.size()) {
        return {};
    }
    for (auto index = static_cast<std::size_t>(spine_index) + 1; index-- > 0;) {
        if (labels[index]) {
            return *labels[index];
        }
    }
    return {};
}

std::vector<int> search_group_counts(const std::vector<SearchHit>& hits) {
    std::vector<int> counts(hits.size(), 0);
    std::size_t start = 0;
    for (std::size_t i = 1; i <= hits.size(); ++i) {
        if (i == hits.size() || hits[i].label != hits[start].label) {
            counts[start] = static_cast<int>(i - start);
            start = i;
        }
    }
    return counts;
}

std::optional<std::vector<SearchHit>> search_epub(std::string_view path, const QString& query) {
    // Each worker opens its own archive; the visible reader owns a different
    // libzip handle and can continue fetching resources during the query.
    const auto session = BookSession::open(std::filesystem::path(path));
    if (!session) {
        return std::nullopt;
    }
    const auto labels = search_labels(session->contents(), session->spine_count());
    std::vector<SearchChapter> chapters;
    chapters.reserve(labels.size());
    for (int i = 0; i < session->spine_count(); ++i) {
        const auto markup = session->book().read(session->spine_path(i));
        chapters.push_back({i, session->character_offset(i, 0),
                            labels.at(static_cast<std::size_t>(i)),
                            markup ? QString::fromStdString(*markup) : QString()});
    }
    return search_book(chapters, query);
}

}  // namespace niratan::reader
