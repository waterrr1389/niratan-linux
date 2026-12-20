// SPDX-License-Identifier: GPL-3.0-or-later
//
// JavaScript number formatting in C++, digit for digit what JavaScript
// prints, so texts formatted here match the same texts formatted in QML.

#pragma once

#include <QString>

namespace niratan::models {

// JavaScript toFixed(decimals) digits of a finite, non-negative magnitude:
// the exact binary value is expanded and rounded, a true tie rounding up.
// Sign, NaN, infinity and toFixed's exponent form at or above 1e21 are the
// caller's.
QString js_to_fixed(double magnitude, int decimals);

}  // namespace niratan::models
