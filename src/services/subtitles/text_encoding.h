// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

namespace niratan::subtitles {

// Text that is UTF-8, UTF-16 with a byte-order mark, or Shift-JIS. Shift-JIS
// is taken only when every byte decodes and the result reads as Japanese:
// other encodings of Japanese and Chinese also decode, into half-width kana or
// rare characters, and wrong text must not pass for a subtitle.
std::optional<QString> decode_text(const QByteArray& bytes);

}  // namespace niratan::subtitles
