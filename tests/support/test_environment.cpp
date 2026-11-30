// SPDX-License-Identifier: GPL-3.0-or-later
//
// Linked into every test executable. A desktop session exports the input
// method variables (QT_IM_MODULE, QT_IM_MODULES, XMODIFIERS), and with them
// even an offscreen test loads the fcitx plugin and drives the user's running
// fcitx5 over D-Bus: each focus change in a test takes the input focus from
// the app the user is typing in and drops their unfinished text. Tests send
// key events straight to their windows and never need an input method, so
// the variables are cleared before main() and before any Qt object reads
// them, whether the test runs under ctest or directly.

#include <cstdlib>
#include <initializer_list>

namespace {

const bool input_method_cleared = [] {
    for (const char* name : {"QT_IM_MODULE", "QT_IM_MODULES", "XMODIFIERS"}) {
        ::unsetenv(name);
    }
    return true;
}();

}  // namespace
