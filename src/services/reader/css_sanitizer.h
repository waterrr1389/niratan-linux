// SPDX-License-Identifier: GPL-3.0-or-later
//
// Publisher CSS cleanup, following Niratan Util/CSSSanitizer.swift
// (CSSSanitizer.calibreRule, writingModeProperties, sanitizeCSS,
// sanitizeDeclaration, propertyName). NativeReaderView.loadDocument runs
// sanitizeDirectory over the extracted book; Linux keeps the EPUB zipped, so
// BookSession::resource applies sanitize_css to the bytes it serves for an
// entry whose last extension is exactly "css" (".CSS" is served raw, as Swift's
// case-sensitive pathExtension skips it), whatever its MIME type. Bytes that
// are not valid UTF-8 are served unchanged, as Swift's UTF-8 read fails and
// skips the file; a Shift_JIS stylesheet therefore stays raw. The EPUB file is
// never changed.
//
// sanitize_css rewrites each calibre-style class rule: at the start of the
// text or of a line, optional whitespace, exactly one selector .calibre,
// .calibre<digits>, .body, .c, .c<digits> or .p<digits>, optional whitespace,
// then "{" and a body that runs to the first "}" (the body may span lines).
// The selector part, leading whitespace included, is kept byte for byte. The
// body is split on ";" keeping empty pieces and rejoined with ";". A piece's
// property name is the text before its first ":" (the whole piece without
// one), trimmed and lowercased. In such a rule:
//   - writing-mode, -webkit-writing-mode and -epub-writing-mode are removed;
//   - line-height is removed, and "\nbody { line-height: 1.65; }\n" is
//     appended once to the whole output when any rule lost one;
//   - height is removed only when the rule also has a writing-mode property;
//   - text-indent is kept when its trimmed value starts with "-", otherwise
//     it becomes " text-indent: 0".
// Text outside matched rules is untouched.
//
// A second pass (Hoshi Reader 6403ae3 ruleBody and contentLimit) then runs
// over that result, before the line-height append: every "{...}" holding no
// "{" or "}" whose text lacks "--hoshi-content-" is split on ";" (empty pieces
// dropped). When its first writing-mode property (any of the three above) has
// a value, after the first ":" trimmed and lowercased, starting "horizontal"
// or "vertical", and the first declaration named "width" (horizontal) or
// "height" (vertical) has a value ending in "%" whose number, trimmed of
// spaces, parses as a Double, the body becomes
// "{<body>;max-<size>:calc(var(--hoshi-content-<size>) * <percent / 100>)}",
// the factor printed as Swift's Double description (1.0, 0.5, 0.125). The
// reader stylesheet defines --hoshi-content-width and --hoshi-content-height.
//
// Swift's regex works on Unicode: "\s" is Unicode whitespace and "^" follows
// any line break. Here "\s" and trimming use Unicode whitespace (U+3000
// included) and "^" follows LF (so CRLF too); "\d" matches ASCII digits only
// and a CR-only line break does not start a line, which normal stylesheets do
// not rely on.

#pragma once

#include <string>
#include <string_view>

namespace niratan::reader {

// UTF-8 in, UTF-8 out.
std::string sanitize_css(std::string_view css);

}  // namespace niratan::reader
