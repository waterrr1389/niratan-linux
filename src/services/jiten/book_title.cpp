// SPDX-License-Identifier: GPL-3.0-or-later

#include "book_title.h"

#include <QRegularExpression>

#include <algorithm>

namespace niratan::jiten {
namespace {

constexpr qsizetype kMostSearches = 4;

QString folded(const QString& text) {
    return text.normalized(QString::NormalizationForm_KC).toCaseFolded();
}

// The volume a folded text names, and whether it does so right at its start.
struct Volume {
    double number = 0;
    bool at_start = false;
};

int kanji_number(const QString& digits) {
    static const auto kDigits = QStringLiteral("一二三四五六七八九");
    int tens = 0;
    int ones = 0;
    for (const QChar digit : digits) {
        if (digit == u'十') {
            tens = std::max(ones, 1);
            ones = 0;
        } else {
            ones = int(kDigits.indexOf(digit)) + 1;
        }
    }
    return tens * 10 + ones;
}

int roman_number(const QString& digits) {
    const auto value = [](QChar digit) { return digit == u'i' ? 1 : digit == u'v' ? 5 : 10; };
    int number = 0;
    for (qsizetype index = 0; index < digits.size(); ++index) {
        const int current = value(digits.at(index));
        const bool smaller = index + 1 < digits.size() && current < value(digits.at(index + 1));
        number += smaller ? -current : current;
    }
    return number;
}

// `volumes` tells whether "下" is the second or the third.
std::optional<Volume> volume_in(const QString& rest, qsizetype volumes = 0) {
    static const QRegularExpression kanji(
        QStringLiteral(R"((?:第|^[^\p{L}\p{N}]*)([一二三四五六七八九十]{1,3})巻|)"
                       R"(^[^\p{L}\p{N}]+([一二三四五六七八九十]{1,3})(?=$|[^\p{L}\p{N}]))"));
    // In brackets it may follow another note, as in "<新装改訂版>(下)".
    static const QRegularExpression part(
        QStringLiteral(R"(^[^\p{L}\p{N}]*([上中下])(?=$|[^\p{L}\p{N}]|巻)|)"
                       R"([(<〈《【]([上中下])巻?[)>〉》】])"));
    static const QRegularExpression roman(
        QStringLiteral(R"(^[^\p{L}\p{N}]*([ivx]{1,5})(?=$|[^\p{L}\p{N}]|巻))"));
    // Not "2年生編" or "6月7日", which belong to a name.
    static const QRegularExpression number(
        QStringLiteral(R"((?:(?<![\p{L}\p{N}.])|第|vol(?:ume)?\.?\s*|ep(?:isode)?\.?\s*|book\s*))"
                       R"((\d{1,3}(?:\.\d)?)(?![\d.]|\s*(?:年|部|話|章|編|期|歳|人|つ|日|月|時|万|)"
                       R"(st|nd|rd|th)))"));
    if (const auto match = kanji.match(rest); match.hasMatch()) {
        return Volume{double(kanji_number(match.captured(1) + match.captured(2))),
                      match.capturedStart() == 0};
    }
    if (const auto match = part.match(rest); match.hasMatch()) {
        const QString name = match.captured(1) + match.captured(2);
        const double last = volumes == 3 ? 3 : 2;
        return Volume{name == u"上" ? 1.0 : name == u"中" ? 2.0 : last, match.capturedStart() == 0};
    }
    if (const auto match = roman.match(rest); match.hasMatch()) {
        return Volume{double(roman_number(match.captured(1))), true};
    }
    if (const auto match = number.match(rest); match.hasMatch()) {
        return Volume{match.captured(1).toDouble(), match.capturedStart() == 0};
    }
    return std::nullopt;
}

// What follows `work` in `title`, both folded; nullopt when the title does not
// begin with it or goes on with the same word.
std::optional<QString> rest_after(const QString& title, const QString& work) {
    qsizetype at = 0;
    bool any = false;
    for (const QChar wanted : work) {
        if (!wanted.isLetterOrNumber()) {
            continue;
        }
        while (at < title.size() && !title.at(at).isLetterOrNumber()) {
            ++at;
        }
        if (at == title.size() || title.at(at) != wanted) {
            return std::nullopt;
        }
        ++at;
        any = true;
    }
    const QString rest = title.mid(at);
    // "2" is not the beginning of "20".
    if (at > 0 && title.at(at - 1).isDigit() && !rest.isEmpty() && rest.front().isDigit()) {
        return std::nullopt;
    }
    if (!any || (!rest.isEmpty() && rest.front().isLetterOrNumber())) {
        const auto volume = any ? volume_in(rest) : std::nullopt;
        if (!volume || !volume->at_start) {
            return std::nullopt;
        }
    }
    return rest;
}

// What follows the beginning `title` shares with `work`, both folded.
QString after_shared(const QString& title, const QString& work) {
    qsizetype at = 0;
    for (const QChar wanted : work) {
        if (!wanted.isLetterOrNumber()) {
            continue;
        }
        qsizetype next = at;
        while (next < title.size() && !title.at(next).isLetterOrNumber()) {
            ++next;
        }
        if (next == title.size() || title.at(next) != wanted) {
            break;
        }
        at = next + 1;
    }
    return title.mid(at);
}

// What the title says after the work's name, folded.
QString after_work(const QString& title, const QString& work) {
    const QString whole = folded(title);
    const QString name = folded(work);
    return rest_after(whole, name).value_or(after_shared(whole, name));
}

qsizetype letters(const QString& text) {
    return std::ranges::count_if(text, [](QChar c) { return c.isLetterOrNumber(); });
}

}  // namespace

QString plain_book_title(const QString& title) {
    // A volume in brackets stays: "(3)", "【第3巻】", "(上)".
    static const auto volume = QStringLiteral(
        R"((?!\s*第?\s*(?:[\d０-９]+(?:[.．][\d０-９])?|[上中下]|[一二三四五六七八九十]+|)"
        R"([IVXⅠ-Ⅻ]+)\s*巻?\s*[)）】]))");
    static const QRegularExpression notes(u'【' + volume + QStringLiteral("[^】]*】"));
    static const QRegularExpression imprint(QStringLiteral(R"(\s*[(（])") + volume +
                                            QStringLiteral(R"([^()（）]*[)）]\s*$)"));
    QString plain = QString(title).replace(notes, QStringLiteral(" "));
    while (plain.contains(imprint)) {
        plain.remove(imprint);
    }
    plain = plain.trimmed();
    return plain.isEmpty() ? title.trimmed() : plain;
}

QStringList book_searches(const QString& title) {
    // At a space, a bracket or dash, and before a volume, roman ones included.
    static const QRegularExpression cut(
        QStringLiteral(R"([\s~～〜\-―—─「『(（〈《<＜【]+|(?=第[\d一二三四五六七八九十]+巻)|)"
                       R"((?<=[^\d第])(?=\d)|(?=[Ⅰ-Ⅻ])|)"
                       R"((?<=[^\x00-\x7F])(?=[IVX]+(?:\s|$)))"),
        QRegularExpression::UseUnicodePropertiesOption);
    QStringList searches;
    const auto add = [&searches](const QString& text) {
        if (letters(text) >= 2 && !searches.contains(text)) {
            searches.append(text);
        }
    };
    for (auto matches = cut.globalMatch(title); matches.hasNext();) {
        add(title.first(matches.next().capturedStart()).trimmed());
    }
    searches = searches.first(std::min(kMostSearches - 1, searches.size()));
    add(title.trimmed());
    return searches;
}

std::optional<qsizetype> matching_book(const QString& title, const QList<Title>& works) {
    const QString whole = folded(title);
    std::optional<qsizetype> best;
    qsizetype longest = 0;
    for (qsizetype index = 0; index < works.size(); ++index) {
        const QString name = folded(works.at(index).name);
        if (letters(name) > longest && rest_after(whole, name)) {
            longest = letters(name);
            best = index;
        }
    }
    return best;
}

std::optional<double> book_volume(const QString& title, const QString& work, qsizetype volumes) {
    const auto volume = volume_in(after_work(title, work), volumes);
    return volume ? std::optional(volume->number) : std::nullopt;
}

bool names_part(const QString& title, const QString& work) {
    static const QRegularExpression part(QStringLiteral(R"(第\s*[\d一二三四五六七八九十]+\s*部)"));
    return after_work(title, work).contains(part);
}

}  // namespace niratan::jiten
