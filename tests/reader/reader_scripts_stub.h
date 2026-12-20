// SPDX-License-Identifier: GPL-3.0-or-later
//
// Reader scripts for tests that only check where the shell places them: each
// script is a comment naming itself.

#pragma once

#include "services/reader/reader_shell.h"

namespace niratan::test {

inline reader::ReaderScripts scripts() {
    reader::ReaderScripts result;
    result.selection = "/* selection */";
    result.reader = "/* reader */";
    result.scrollreader = "/* scrollreader */";
    result.highlights = "/* highlights */";
    result.paragraph = "/* paragraph */";
    result.webchannel = "/* webchannel */";
    return result;
}

}  // namespace niratan::test
