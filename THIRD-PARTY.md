# Third-party components

This program is GPL-3.0-or-later. Every component below is compatible with that
license. A new dependency is added here before it is added to the build.

| Component | How it is included | License | Pinned at |
|---|---|---|---|
| hoshidicts | submodule `third_party/hoshidicts`, linked statically | GPL-3.0 | `4da8c8c` |
| glaze | submodule of hoshidicts | MIT | `dda1104` |
| zstd | submodule of hoshidicts | BSD-3-Clause | `82d322c` |
| libdeflate | submodule of hoshidicts | MIT | `b122c8b` |
| utf8proc | submodule of hoshidicts | MIT (Unicode data terms apply) | `0075ed7` |
| utfcpp | submodule of hoshidicts | BSL-1.0 | `c5585ef` |
| xxHash | submodule of hoshidicts | BSD-2-Clause | `c0b5ea9` |
| unordered_dense | submodule of hoshidicts | MIT | `e5b9441` |
| kanji-processor | submodule of hoshidicts, embedded as data | MIT | `452cc2d` |
| material-color-utilities | submodule `third_party/material-color-utilities`, linked statically | Apache-2.0 | `e7dd2e6` |
| AndroidLiquidGlass | lens formulas adapted in `src/views/components/shaders/liquid_glass.frag` | Apache-2.0, Copyright 2025 Kyant | `28df770` |
| Qt 6.12 | system library, linked dynamically | LGPL-3.0 | distribution package |
| libmpv | system library, linked dynamically | GPL-2.0-or-later | distribution package |
| libzip | system library, linked dynamically | BSD-3-Clause | distribution package |
| SQLite | system library, linked dynamically | Public Domain | distribution package |

hoshidicts and its submodules keep their own license texts. Qt and libmpv stay
dynamically linked so they can be replaced, which their licenses require.

Web resources ported from Niratan keep their original copyright headers, which
include the Yomitan and Yomichan notices.
