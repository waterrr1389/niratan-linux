// SPDX-License-Identifier: GPL-3.0-or-later

#include "text_encoding.h"

#include <QStringDecoder>

#include <algorithm>
#include <array>

namespace niratan::subtitles {
namespace {

std::optional<QString> decoded(QStringDecoder decoder, const QByteArray& bytes) {
    if (!decoder.isValid()) {
        return std::nullopt;
    }
    QString text = decoder.decode(bytes);
    // A character cut off at the end is only reported when the text is finished.
    const auto rest = decoder.finalize();
    if (decoder.hasError() || rest.error != QStringDecoder::FinalizeResultError::NoError) {
        return std::nullopt;
    }
    return text;
}

bool between(QChar character, char16_t first, char16_t last) {
    return character >= QChar(first) && character <= QChar(last);
}

bool reads_as_japanese(const QString& text) {
    const auto count = [&text](auto matches) { return std::ranges::count_if(text, matches); };
    if (count([](QChar c) {
            return (c < u' ' && c != u'\n' && c != u'\r' && c != u'\t') || between(c, 0x7f, 0x9f) ||
                between(c, 0xe000, 0xf8ff);
        }) > 0) {
        return false;
    }
    const auto half_width = count([](QChar c) { return between(c, 0xff61, 0xff9f); });
    const auto full_width =
        count([](QChar c) { return between(c, 0x3040, 0x30ff) || between(c, 0x4e00, 0x9fff); });
    return half_width == 0 || half_width < full_width;
}

std::optional<QString> decode_unicode(const QByteArray& bytes) {
    const bool utf16 = bytes.startsWith("\xff\xfe") || bytes.startsWith("\xfe\xff");
    return decoded(QStringDecoder(utf16 ? QStringDecoder::Utf16 : QStringDecoder::Utf8), bytes);
}

// What Windows-1252 has where Latin-1 has control characters; 0 is unused.
constexpr std::array<char16_t, 32> kWindows1252{
    0x20ac, 0,      0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160,
    0x2039, 0x0152, 0,      0x017d, 0,      0,      0x2018, 0x2019, 0x201c, 0x201d, 0x2022,
    0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0,      0x017e, 0x0178};

// A text that is UTF-8 but for a few damaged characters. It has to hold signs
// whose bytes, read as Windows-1252, are never written side by side: accented
// letters ("Ã©") and typographic marks ("â€™") or notes. "É…" is other UTF-8 as well.
std::optional<QString> decode_damaged_utf8(const QByteArray& bytes) {
    const QString text = QString::fromUtf8(bytes);
    const auto lost = text.count(QChar::ReplacementCharacter);
    const auto signs = std::ranges::count_if(text, [](QChar c) {
        return between(c, 0xa0, 0xff) || between(c, 0x2000, 0x206f) || between(c, 0x2600, 0x26ff);
    });
    // One damaged mark leaves up to three.
    return lost <= 3 * signs ? std::optional(text) : std::nullopt;
}

}  // namespace

std::optional<QString> decode_text(const QByteArray& bytes) {
    if (auto text = decode_unicode(bytes)) {
        return text;
    }
    if (bytes.startsWith("\xff\xfe") || bytes.startsWith("\xfe\xff")) {
        return std::nullopt;
    }
    // The Windows variant, which most such files are written in.
    for (const char* name : {"windows-31j", "Shift_JIS"}) {
        if (auto text = decoded(QStringDecoder(name), bytes)) {
            const bool whole = !text->contains(QChar::ReplacementCharacter);
            return whole && reads_as_japanese(*text) ? text : std::nullopt;
        }
    }
    return std::nullopt;
}

std::optional<QString> decode_english_text(const QByteArray& bytes) {
    if (auto text = decode_unicode(bytes)) {
        return text;
    }
    if (auto text = decode_damaged_utf8(bytes)) {
        return text;
    }
    QString text = QString::fromLatin1(bytes);
    qsizetype foreign = 0;
    qsizetype letters = 0;
    for (QChar& c : text) {
        if (c >= u'\u0080' && c <= u'\u009f') {
            c = kWindows1252[c.unicode() - 0x80];
        }
        if (c < u' ' && c != u'\n' && c != u'\r' && c != u'\t') {
            return std::nullopt;
        }
        letters += c.isLetter() ? 1 : 0;
        foreign += c.unicode() > 0x7f && c.isLetter() ? 1 : 0;
    }
    // A few names are nothing, however short the text.
    return foreign <= 3 + letters / 20 ? std::optional(text) : std::nullopt;
}

}  // namespace niratan::subtitles
