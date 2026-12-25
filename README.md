# Niratan Linux

An EPUB reader and local video player with dictionary lookup for Linux. It began
as a port of [Niratan](https://github.com/W1ght/Niratan) and is now developed on
its own. Licensed under GPL-3.0-or-later.

## Build

The presets use Clang with C++23 support, CMake 3.28 or newer and Ninja.
Install the development files for:

- Qt 6.12: Quick, QuickControls2, Test, Network, DBus, WebEngineQuick,
  WebChannelQuick, QuickDialogs2, OpenGL, Multimedia, ShaderTools and the private
  headers for Quick and WaylandClient
- KF6 WindowSystem, libmpv (via pkg-config), SQLite3 and libzip

```sh
git submodule update --init --recursive
cmake --preset debug
cmake --build build -j"$(nproc)"
./build/niratan
```

## Check

The checks also use Git, Python 3, ripgrep, fd, clang-format with
git-clang-format, flock and Bun (`bunx` runs jscpd). Configure each clone:

```sh
git config core.hooksPath scripts/hooks
git config merge.baseline.driver 'python3 "$(git rev-parse --show-toplevel)/scripts/merge-baseline.py" %O %A %B'
```

Run `scripts/check.sh` to check layering, style, formatting and source
duplication, then configure and build the debug
preset, run the tests and lint QML. Concurrent runs share a lock per build
directory. A successful run can be reused if only Markdown changed.

File size, literal QML design values and duplication in changed tests are
advisory. Only `scripts/dup-baseline.txt` uses the custom merge driver.
Run `scripts/check-wired.sh` separately to find service headers missing
from the include graph. Verify actual command wiring with interaction tests.

The pre-commit hook rejects unstaged or untracked changes so the build
matches the commit. Markdown-only commits run `git diff --cached --check`
without building. Other commits use the full check or its cached result.
