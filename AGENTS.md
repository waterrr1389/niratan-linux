# Agent rules

Niratan Linux is a desktop application for Japanese immersion learning
(reader, dictionary, video player, Anki mining) in Qt 6.12 Quick and C++23,
for KDE Plasma.

`notes/` and handover files are local and can be stale. Check them
against the current tree.

## Purpose

- The owner uses the application daily: their data directory is real.
- What the application stores (cards, lookups, its own files) keeps its
  behaviour until the owner asks for a change, and data already stored
  keeps loading after one.

## The owner

- The owner is not a developer and does not review code, QML, diffs or
  renders. Agents verify their own work with tests and the gate.
- Ask the owner only product questions: what should happen when they do
  something, in plain language with concrete options, all at once. Do not
  ask what the code or an earlier answer settles, and do not offer an
  answered choice again in another form.
- A problem the owner reports is fixed, and the owner confirms it on the
  device.

## Layers

- `src/models/`: plain data and pure functions.
- `src/services/<area>/`: logic and I/O in `niratan_core`; no `QtQuick`,
  `QtGui` or `QtWidgets`.
- `src/viewmodels/`: state and commands; never files, sockets, mpv or
  hoshidicts directly.
- `src/views/`: QML and input adaptation only; colours from
  `src/views/theme/`.
- `src/web/`: scripts injected into WebEngine.
- `tests/<area>/tst_<name>.cpp`: one Qt Test executable per module.
- `third_party/hoshidicts` is never modified in place: a library change is
  made on the owner's fork (`waterrr1389/hoshidicts`, branch
  `niratan-linux`) and the pin moved in its own commit.

A view is finished only when wired: every command it shows reaches a view
model, and every view model command reaches the service that does the work.

## Writing code

- Keep file introductions short. Document contracts at the interface and
  non-obvious constraints beside the implementation.
- `// SPDX-License-Identifier: GPL-3.0-or-later` on every file, namespaces
  `niratan::<area>`, 4-space indentation. Strings are UTF-8; text is
  counted and trimmed per Unicode scalar, not per byte.
- Before writing a helper, search for one that does the job; share code
  instead of copying it.
- Pages are built from the control kit (`src/views/components/`) and the
  theme, not from raw controls and bare numbers; a missing control is added
  to the kit. A click on a control never takes the keyboard
  (`focusPolicy: Qt.TabFocus`), so the player and reader keep their
  shortcuts. Input over other content follows `docs/qml-input.md`.
- Check visual changes with `scripts/screenshot.py` using demo data in
  light and dark themes. See the script for preview options.

## Tests

- A test earns its place by guarding behaviour that can plausibly break
  again: a rule, a calculation, what is saved, an interaction. A slip (a
  wrong cast, a missed file, a value off by one) is fixed without a test of
  its own, and no test is written only to have one or to pass either way.
- A new rule gets its tests before its implementation, and they fail
  against a stub on the assertion they are about.
- An interaction worth a test (click, drag, key, wheel, selection) is
  tested end to end on the real window with real input events, checked
  down to what is shown or saved. What only shows on the device (real
  media, the GPU, Wayland input) gets no test.
- View tests cover loading, fitting the default window and wiring, not
  layout values.

## Building

- Presets: `debug` into `build/` (tests and the gate), `release` into
  `build-release/`. The desktop entry launches `build-release/niratan` of
  the `main` checkout (`../niratan-linux`).
- The owner works on this machine: builds and tests run at
  `nice -n 19` with at most four jobs (`cmake --build build -j4`; the gate
  as `taskset -c 0-3 nice -n 19 sh scripts/check.sh`). Every window an
  agent opens runs with `QT_QPA_PLATFORM=offscreen` or on VNC, never on the
  owner's desktop.
- `build/` lives in `/tmp`, a 16 GB tmpfs; delete renders and scratch there
  when done.
- While iterating, build and run only the affected tests; run the gate once
  when the change is done.
- Qt documentation: `/usr/share/doc/qt6`, one folder per module.

## Gate

- Run `scripts/check.sh` for code changes. Markdown-only commits use the
  hook's whitespace check. Baselines only shrink. Fix the cause; never
  reword code to slip past a check.
- A file above 800 lines with no real seam left to split along keeps its
  `scripts/size-baseline.txt` entry with a `# reason` line, once the
  coordinator accepts the reason.
- Configure hooks and the baseline merge driver as described in README.md.
- A small view adjustment (a size, spacing, colour, duration or visibility
  rule in one or two QML files) needs only the affected tests and quick
  checks, and is committed with `--no-verify`. No other bypass.

## Commits

- Only the coordinator commits. Delegated agents never run `git add`,
  `git commit` or `git stash`.
- A new feature or a change the owner will notice is built on
  `feat/<name>`; the owner tries that branch's release, and once they
  confirm it, it is rebased onto `main`, squashed into finished commits and
  fast-forwarded. Fixes and changes that keep behaviour go to `main`
  directly.
- `main` reads as finished work: a fix to a commit's own change is squashed
  into it, even after a push (`origin` is the owner's alone; push with
  `--force-with-lease`). A defect found later is its own `fix` commit.
- After `main` moves, rebuild the desktop release from the main checkout
  with `nice -n 19 cmake --build build-release -j4`.
- Never commit `build/`, `cache/`, zip fixtures, media or user data.
