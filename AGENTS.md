# Agent rules

Niratan Linux ports [Niratan](https://github.com/W1ght/Niratan) (SwiftUI) to
Linux with Qt 6.12 Quick and C++23. Niratan's source specifies behaviour;
[Niratan-win](https://github.com/W1ght/Niratan-win) (WinUI 3) is the reference
for how a macOS interaction maps onto a non-Apple desktop. The code itself is
this project's own (see Purpose).

`PLAN.md` (milestones, scope), `SPEC.md` (layout, quality gate) and `notes/`
are local working files kept out of git through `.git/info/exclude`. Read them
when they exist; the rules below hold either way. Handover notes in `notes/`
can be stale: check them against `git log` and the tree before acting on them.

## Purpose

The owner uses this application daily on Linux for Japanese immersion
learning. When being usable and matching Niratan in every detail conflict,
usable wins. One thing must match exactly: the reading data synced through
Google Drive in the ttu format (books, progress and the files beside them),
which Hoshi Reader and Niratan on other devices read and write. Everything
else the application stores or produces, such as cards, lookups and its own
files, is ours: today's behaviour holds until the owner asks for a change,
and data already stored keeps loading after one.

Niratan Linux is its own project. It began as a port of Niratan at `609d2d7`
and diverges from there: upstream is not followed, and a later Niratan or
Hoshi Reader change is ported only when the owner asks for it. The Swift
source at that commit is the reference for what the application does, not
for the shape of the code. Every file here, including the scripts under
`src/web/` that began as copies of Niratan's, is ours to split, merge and
rewrite when that makes it easier to maintain. Nothing keeps its form so
that it can be compared with upstream or updated from it, and duplication
that exists in Niratan is no reason to keep it here.

## Roles

The project is built by agents. The owner is not a GUI developer and does not
review code, QML or diffs. Agents therefore verify their own work: every
change is checked by automated tests and by a review against the Swift
source done by an agent other than the one that wrote it.

Ask the owner only product questions, in plain language with concrete
options: what should happen when they do something. Never ask them to judge
code, layout values or technical trade-offs. When Niratan and Niratan-win
both answer a question, do not ask at all.

A problem the owner reports in logic, data or anything a headless test
reaches (services, view models, flow tests, QML loading and wiring) is
reproduced as a failing test before it is fixed. A visual or interaction
problem that only shows with real media, a real window or the GPU (a bar
covering subtitles, a knob too small to grab) gets no contrived test: fix it
from the Swift source and renders, run the existing tests and the gate, say
in the commit body what was wrong, and the owner confirms it on the device.

## Workflow

Three agent roles; the `Audit` and `Implement` definitions live in the local
`.opencode/agents/`.

- Coordinator: splits a flow into modules, writes or approves the task file,
  dispatches, reads verdicts and gate output, stages and commits. It does not
  read implementation diffs routinely; that is the reviewer's job.
- `Audit`: judges work against the Swift source only, never against another
  agent's summary. One session per flow, so its context does not drift.
- `Implement`: writes code. One session per module; related modules in a
  batch may reuse it.

Each module has a task file `notes/specs/<area>-<module>.md` from
`notes/specs/TEMPLATE.md`: Swift sources, a behaviour table with tiers, the
files each phase may edit, and a review section. Agents exchange findings
through this file, not through messages. Once the module is committed its
header carries the citations and the task file is deleted.

1. `Audit` drafts the behaviour table from Swift; the coordinator checks it
   is complete and in scope.
2. `Implement` writes the header, tests and a stub that fails them.
3. `Audit` checks every test against its Swift symbol and records `ok` or a
   deviation per behaviour. Deviations go back to step 2.
4. The coordinator stages the approved tests. They are now frozen: after the
   implementation, `git diff --name-only` must show no test file.
5. `Implement` implements until `scripts/check.sh` passes.
6. For tier 1 behaviours, `Audit` checks the implementation against Swift.
   Build and wiring changes skip this; the gates and flow tests cover them.
7. The coordinator commits.

Replies are a few lines: results, deviations, open questions. A delegated
agent that needs a product decision stops and reports it; only the
coordinator asks the owner.

A delegated agent also stops and reports, rather than working around it,
when a frozen test looks wrong, when the files it may edit are not enough
(a needed split, a missing helper), or when Swift and the task file
disagree in a way no Decision covers. The coordinator then widens the file
list, adds a Decision or sends the test back to `Audit`.

The coordinator keeps the working tree to one intent at a time, so each
commit is just `git add` and `git commit`. It does not use `git stash` to
split work into commits: a stash also captures the index and can restore
stale copies of staged files.

### Changes that keep behaviour

Removing duplication, splitting a file, moving logic out of a page and
similar restructuring change nothing the owner can observe. Such a module
has no behaviour table: the existing tests are its specification and are
frozen from the start.

- The task file is short: the scope, the files that may change and the
  tests that cover it. The implementer starts from it at once. Meanwhile
  `Audit` compares the copies on its own and records every difference in
  the task file; the review reconciles that list with what the implementer
  reports, so a difference one of them missed still surfaces.
- No assertion changes. A test file changes only to follow a moved symbol
  or to share setup code, and `Audit` reads that diff line by line.
- Logic that no test reaches gets one first, written against the code as it
  stands and passing before anything moves. Logic leaving a QML page for a
  view model or a model takes the full workflow above: its tests are
  written from the QML it replaces and fail against the stub.
- Two copies are compared before they are merged. Where they differ, the
  module reports the difference instead of picking one: Swift decides when
  the result reaches the synced reading data; elsewhere the coordinator
  decides, and asks the owner when the difference is something the owner
  would notice. A difference that is a defect is fixed in its own commit,
  with its failing test, before the copies are merged.
- `Audit` judges the result against the code before the change only:
  whatever reaches a card, a query, a file name or a stored value must come
  out exactly as before. Where the code before the change already writes
  synced reading data differently from Swift, that is reported as a defect
  for its own commit, never corrected inside the restructuring.
- The commit type is `refactor`, and the body says what was merged or moved.

## Layout

- `src/models/`: plain data and pure functions shared by every layer.
- `src/services/<area>/`: logic and I/O, built into the `niratan_core`
  library. No `QtQuick`, `QtGui` or `QtWidgets`; `QtCore` and `QtNetwork`
  only where needed.
- `src/viewmodels/`: state and commands. Never reads files, opens sockets or
  calls mpv or hoshidicts directly.
- `src/views/`: QML and input or coordinate adaptation only. Colors come from
  the theme module; no color literals outside `src/views/theme/`.
- `src/web/`: scripts injected into WebEngine. Rendering, selection,
  coordinates and events only.
- `tests/<area>/tst_<name>.cpp`: one Qt Test executable per module.
- `third_party/hoshidicts`: the dictionary library as a read-only submodule
  at `13249cf`, branch `niratan-linux` of the owner's fork
  `waterrr1389/hoshidicts`: Niratan's fork (`W1ght/hoshidicts` `885c49f`)
  with upstream `Manhhao/hoshidicts` `34074bd` merged in. Never modify it
  in place; wrap its behavior in `services/dictionary`. A library change is
  made on the fork's branch and the pin moved, as its own commit.

Directory names follow Niratan-win (`Services/Dictionary` becomes
`src/services/dictionary`).

## Writing a module

1. Find the Niratan files and symbols that implement the behavior. Every
   value, default and branch order needs a source file and symbol.
2. Write the header first. Its top comment names the Swift files and
   symbols it follows and states the rules a caller needs: decision order,
   edge cases, what passes through unvalidated.
3. Write the tests from the Swift source and Niratan's own
   `script/test_*.swift` cases, which are the most precise specification.
   Each test file names what it follows.
4. Add the source to `niratan_core` in `CMakeLists.txt` and the test to
   `tests/CMakeLists.txt` (copy an existing block), with a stub
   implementation. Confirm the stub fails the tests; a test the stub passes
   tests nothing. Guard `front()` and `->` with `QVERIFY` so a stub fails
   instead of aborting.
5. Implement, then check the implementation against the Swift source, not
   only against the tests. Where tests and Swift disagree, Swift wins and the
   test is fixed. Match Swift exactly for anything that reaches a card, a
   query, a file name or a stored value: defaults, branch order, ranges and
   the text produced, including ordinary Unicode input such as U+3000 and
   multibyte characters counted per scalar. Behavior that exists only in
   Swift's runtime and does not occur in normal input (grapheme clusters,
   canonical equivalence, rare line separators, integer traps) need not be
   reproduced; record the difference in the header comment instead.
6. Commit the header, tests and implementation together.

## Writing a view

A QML view is written from the SwiftUI view that implements it. The goal is
a page recognisable as Mac Niratan, not numeric parity: layout, hierarchy,
spacing and control shapes follow Mac, adapted where Linux differs. Windows
keep the desktop's title bar; toolbars sit below it. Glass is a solid theme
surface with a thin border.

Design language: structure and hierarchy follow Mac; text sizes and row
heights are slightly larger than macOS so they read well with Linux font
rendering. On the Mac, SwiftUI's system styles (`Form`, `Section`, `Toggle`,
`.font(.callout)`) make every page consistent for free; here the control kit
in `src/views/components/` plays that role. Pages build sections, rows,
toggles, sliders, pickers and panels from the kit and take text sizes,
weights and spacing from it or from the theme; they do not spell sizes or
spacing as bare numbers. A control the kit lacks is added to the kit, not
drawn inside a page. Existing pages move to the kit when they are next
changed. As on macOS, a click on a control never takes the keyboard: the
style and every kit control built on a bare template set
`focusPolicy: Qt.TabFocus`, so the player and reader keep their shortcuts.
Only text inputs and open menus take it. Clicks, hover and the wheel follow
`docs/qml-input.md`: a control or surface drawn over other content keeps its
input from the layers beneath.

1. The top comment of each QML file names the Swift files and views it
   follows.
2. Structure, visibility conditions and state bindings come from the SwiftUI
   `body` and its modifiers. Sizes and spacing follow Swift where it states
   them. The look comes from the Niratan control style, the shared components
   in `src/views/components/` and the theme; pages do not style raw controls
   themselves.
3. Views are written in a render loop: the author renders each changed page
   offscreen with demo data, in light and dark, and corrects it from the
   Swift source until it reads as Mac Niratan. Authoring and reviewing views
   need a model that reads images.
4. The reviewing agent, a separate session, judges the renders against the
   SwiftUI source and the Mac screenshots in Niratan's `Pictures/`. The
   README images (`bookshelf.png`, `book1.png`, `dictionary.png`,
   `video.png`, `video1.png`, `video2.png`, `popup.png`, `popup1.png`,
   `setting.png`) show the pinned sidebar design; `*_mac.png` show an older
   tab layout and only count for detail the README images lack:
   controls outside the window, clipped text, misalignment, missing icons,
   hierarchy and spacing. A problem found this way is fixed from the Swift
   source, never by tuning values to match the image.
5. Tests for a view cover loading, fitting the default window and wiring.
   Layout values are not frozen in tests, so views skip the task file and
   the frozen-test steps of Workflow.

The owner sees renders of finished pages in batches and answers in plain
language; the owner is not asked to judge layout values.

A view is not finished until it is wired: every command it shows reaches a
view model, and every view model command reaches the service that does the
work. A service no view model calls is not a delivered feature.

Conventions in existing code: `// SPDX-License-Identifier: GPL-3.0-or-later`
on every file, namespaces `niratan::<area>`, `QTEST_APPLESS_MAIN` unless an
event loop is needed, `operator== = default` on result structs so `QCOMPARE`
works, 4-space indentation. Strings are UTF-8; when Swift counts or trims by
Unicode rules, do the same rather than assuming ASCII.

## Building and testing

- Presets: `debug` builds into `build/`, the tree every test and the gate
  use; `release` builds into `build-release/` with tests off
  (`NIRATAN_BUILD_TESTS=OFF`), static and stripped. The KDE desktop entry
  launches `build-release/niratan`; after rebuilding it the owner must quit
  Niratan fully and reopen it.
- Debug links the project libraries (`niratan_core`, `niratan_app`, the
  style module) as shared objects, and both presets precompile stable Qt and
  standard headers. Every file still includes what it uses; a missing
  include hidden by the PCH shows up when configuring with
  `-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON`.
- One test: `cmake --build build --target tst_<name>`, then
  `ctest --test-dir build -R <name>` or run `build/tests/tst_<name>` with
  `QT_QPA_PLATFORM=offscreen QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu`.
  While iterating, build and run only the affected tests and the quick
  `scripts/check-*.sh` scripts; run the full gate once, when the change is
  done. A small view adjustment (a size, spacing, colour, duration or
  visibility rule in one or two QML files) needs only the affected tests and
  the quick scripts, and is committed with `--no-verify`.
- The owner works on this machine while agents build: run builds and
  tests at low priority and at most four jobs (`nice -n 19 cmake --build
  build -j4`; the gate uses every core, so run it as `taskset -c 0-3 nice
  -n 19 sh scripts/check.sh`).
- `build/` is a symlink into `/tmp`, a 16 GB tmpfs shared with agents'
  scratch files and renders; a full `/tmp` fails the build with "Disk
  quota exceeded". Delete renders and scratch under `/tmp` when done.
- Compile time is mostly header parsing. Keep widely included headers
  narrow: add a declaration in the smallest header that fits, and include
  in the `.cpp` what only the implementation needs.
- Renders: `scripts/screenshot.py` captures the running app offscreen into
  `/tmp`.
- The Qt 6.12 documentation is installed as HTML under `/usr/share/doc/qt6`
  (`qt6-doc`), one folder per module (`qtquick/`, `qtgui/`, `qtcore/`,
  `qttest/`, ...). When a Qt API, QML type or behaviour matters, read it
  there instead of relying on memory.

## Verification

- `scripts/check.sh` runs the convention gates, configures, builds with
  `-Werror`, runs `ctest` and `all_qmllint`. Every commit must pass it,
  except a small view adjustment (see Building and testing), which the
  next full gate covers.
- `scripts/check-layers.sh` keeps services free of GUI headers and view
  models and views out of the filesystem; `scripts/layers-baseline.txt` lists today's
  exceptions and may only shrink.
- `scripts/check-size.sh` caps a source file at 800 lines; files above it are
  frozen in `scripts/size-baseline.txt` and may shrink but not grow. Meet the
  limit by splitting along a real seam, not by compressing code: one public
  header may have several `.cpp` files, sharing a module-private header such
  as `<module>_codec.h` that nothing outside the module includes. 800 is a
  target, not a reason to cut a cohesive file apart: a baseline file that
  is still above it after every real seam is split keeps its entry at the
  new count, with a `# reason` comment on the line above it, once the
  coordinator accepts the reason. A new file never starts above 800. A file
  above 600 lines that the work changes gets a size notice, which does not
  fail the gate: the implementer names it in the review note and the
  reviewer decides whether it has a real seam to split along now; one
  without a seam stays whole.
- `scripts/check-design.sh` counts literal font sizes, font weights,
  spacing, margin and padding numbers, and sizes (width, height, radius,
  icon size and the like) per QML file under `src/`, except in
  `src/views/theme/` and `src/views/components/`. Today's counts are frozen in
  `scripts/design-baseline.txt` and may only shrink; a new file starts at
  zero. Take the value from the kit or the theme instead of rewriting the
  line to dodge the count. Only design values count: a 2 that multiplies
  or divides (`height / 2`, `2 * inset`) is arithmetic and stays written
  out; plain arithmetic is never wrapped in a theme function to lower a
  count.
- `scripts/check-style.sh` enforces the SPDX line, no TODO markers or debug
  output, no tool or progress words, theme-only colours in QML and the
  include direction (models, then services, then view models, then views).
- `scripts/check-format.sh` runs `git clang-format --diff HEAD` over C++ files
  under `src/` and `tests/`, so changed lines must match `.clang-format`;
  existing files need no reformat, and compressing statements onto one line to
  fit the 800-line limit is rejected.
- `scripts/check-wired.sh` requires every service header to be reached from a
  view model, a view or a flow test, directly or through another wired
  service; `scripts/wired-baseline.txt` lists today's unwired headers and may
  only shrink.
- `scripts/check-dup.sh` runs jscpd over `src/` and `tests/` and counts
  copied lines per file; `scripts/dup-baseline.txt` freezes today's counts
  and may only shrink, and a new file starts at zero. A split may carry a
  count to the new file without the sum growing. `--list` shows every
  clone. Before writing a helper, search for one that already does the
  job; code that does what existing code does is shared, not copied and
  reworded until the gate stops matching it, and a reviewer treats such a
  near copy as a deviation.
- `scripts/hooks/commit-msg` enforces Conventional Commits, at most 72
  characters and the same banned words.
- Install the hooks once per clone: `git config core.hooksPath scripts/hooks`.
  Also once per clone, so parallel work that edits neighbouring lines of a
  baseline merges without a conflict (`.gitattributes`):
  `git config merge.baseline.driver 'python3 "$(git rev-parse --show-toplevel)/scripts/merge-baseline.py" %O %A %B'`.
  `pre-commit` runs the gate and refuses a commit while unstaged or untracked
  changes exist, because the gate builds the working tree. A gate that
  passes records the `HEAD` and tree it proved (`build/.check-passed`), and
  the hook accepts exactly that tree without running it again: run
  `scripts/check.sh`, stage everything, commit. A commit that
  stages only Markdown runs `scripts/check-style.sh` instead of the full
  gate. Tests that start a local listener use an OS-assigned port so a
  running Niratan can keep its usual port.
- Above the services, three layers of tests catch what unit tests cannot,
  without rendering or screenshots:
  - QML load test: each page loads offscreen with its view model; any QML
    warning or binding error fails.
  - View model tests: `tests/viewmodels/`, services replaced by stubs,
    commands invoked and state and signals checked with `QSignalSpy`. A new
    or changed view model comes with its tests.
  - Flow tests: one per main user flow, driving view models and
    services with fixtures (EPUB, dictionary, AnkiConnect stub) from the
    user action to its result, such as the stub receiving `addNote`. Script
    bridges are exercised by loading the generated page in a headless
    `QWebEnginePage`.
- A flow counts as done when its flow test passes. The owner then uses it on
  the device and reports problems in plain language.
- Test a user interaction (a click, drag, key, wheel or selection) end to
  end where a headless test can drive it: the real window (`MainWindow`,
  `VideoWindow`, `ReaderWindow`) rather than the page alone, real input
  events sent to the window rather than view model calls, and real gestures
  (many small moves, held until release), checked down to what the owner
  sees or what is saved. A test that only calls the view model or loads a
  page by itself does not prove the interaction works. When the owner finds
  a bug on the device, ask which end-to-end test should have caught it and
  add it if a headless test can reproduce it. Some failures only happen on
  the device (Wayland input delivery, the GPU, the desktop's dialogs); do
  not write a contrived test that passes either way. Fix them from the code
  and a diagnostic on the device, say so in the commit body, and the owner
  confirms the fix.

## Commits

- Conventional Commits 1.0.0 in English: `<type>(<scope>): <description>`,
  imperative, lower case, no trailing period, at most 72 characters. Scope is
  a module path such as `services/dictionary`, or `build`.
- The body explains why when it is not obvious, and names the Niratan files
  and symbols followed. Code copied from Niratan or Niratan-win names its
  source file and commit.
- One intent per commit; every commit builds and passes. Linear history.
- A new product feature, or a change to how an existing one behaves for the
  owner, is built on its own branch (`feat/<name>`), committed there as it
  goes, and the release build from that branch is what the owner tries.
  Adjustments after the owner's feedback stay on the branch. Once the owner
  confirms it on the device, the branch is rebased onto `main` and squashed
  into one commit per intent, each passing the gate, and `main` is
  fast-forwarded to it; the branch is then deleted. Bug fixes, small view
  adjustments and changes that keep behaviour go to `main` directly.
- Do not bypass the hooks (`--no-verify`, `core.hooksPath` changes) except
  for a small view adjustment, or when the full gate already passed on the
  same tree and only a comment or message changed since. A failing gate or
  test is fixed, not skipped.
- Only the coordinating agent commits, after review. Delegated agents edit
  the files they are given and never run `git commit`, `git add` or
  `git stash`.
- Never commit `build/`, `cache/`, zip fixtures, media or user data.
- No AI tool names and no progress words (Step, Phase, FIXED, AC-x) in code,
  comments, commit messages or PR text. Comments explain intent and
  constraints, not history. Identifiers, comments and commit messages are in
  English; user-visible text goes through `qsTr`.
