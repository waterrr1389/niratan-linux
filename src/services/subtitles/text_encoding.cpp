// SPDX-License-Identifier: GPL-3.0-or-later

#include "text_encoding.h"

#include <QStringDecoder>

#include <algorithm>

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

}  // namespace

std::optional<QString> decode_text(const QByteArray& bytes) {
    if (bytes.startsWith("\xff\xfe") || bytes.startsWith("\xfe\xff")) {
        return decoded(QStringDecoder(QStringDecoder::Utf16), bytes);
    }
    if (auto text = decoded(QStringDecoder(QStringDecoder::Utf8), bytes)) {
        return text;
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

}  // namespace niratan::subtitles
