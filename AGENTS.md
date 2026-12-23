# Agent rules

Niratan Linux is a desktop application for Japanese immersion learning
(reader, dictionary, video player, Anki mining) in Qt 6.12 Quick and C++23,
for KDE Plasma.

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
- Interface behaviour (deleting, dialogs, motion, errors) follows `docs/ui-rules.md`.
- Check visual changes with `scripts/screenshot.py` using demo data in
  light and dark themes. See the script for preview options.

## Tests

- Add a test when the risk and impact of a regression justify the cost
  of writing, running and maintaining it. Prefer extending existing tests.
  For high-risk rules, especially those affecting saved data, write the
  test first and verify it fails for the intended reason.
- Skip tests for simple interactions, animation timing, scrolling feel,
  visual details and Qt's own behaviour by default. For interactions with
  a concrete risk of crashes, data loss or recurring defects, use real
  input events on the window and check the user-visible outcome or saved
  data. Leave device-specific behaviour to on-device verification.
- View tests cover loading, fitting the default window and wiring, not
  layout values.

## Building

- Presets: `debug` into `build/` (tests and the gate), `release` into
  `build-release/`. The desktop entry launches `build-release/niratan` of
  the `main` checkout (`../niratan-linux`).
- The owner works on this machine: builds and tests run at
  `nice -n 19` on every core (`cmake --build build -j"$(nproc)"`; the gate
  as `nice -n 19 sh scripts/check.sh`). Every window an
  agent opens runs with `QT_QPA_PLATFORM=offscreen` or on VNC, never on the
  owner's desktop.
- `build/` lives in `/tmp`, a 16 GB tmpfs; delete renders and scratch there
  when done.
- While iterating, build and run only the affected tests; run the gate once
  when the change is done.
- Qt documentation: `/usr/share/doc/qt6`, one folder per module.

## Gate

- Run `scripts/check.sh` for code changes. Markdown-only commits use the
  hook's whitespace check. Source duplication limits only shrink.
  Fix the cause; never reword code to slip past a check.
- Review size, QML design and test duplication notices in context.
- Configure hooks and the baseline merge driver as described in README.md.
- A small view adjustment (a size, spacing, colour, duration or visibility
  rule in one or two QML files) needs only the affected tests and quick
  checks, and is committed with `--no-verify`. No other bypass.

## Commits

- Only the coordinator commits. Delegated agents never run `git add`,
  `git commit` or `git stash`.
- Prefer reusing the current checkout, dependencies and builds. Use a
  separate worktree when isolation is needed, such as for concurrent work.
  Never stash or switch branches in a checkout another session is editing.
  Otherwise the coordinator may stash unrelated changes temporarily and
  must restore and verify them on the original branch.
- A new feature or a change the owner will notice is built on
  `feat/<name>`; the owner tries that branch's release, and once they
  confirm it, it is rebased onto `main`, squashed into finished commits and
  fast-forwarded. Fixes and changes that keep behaviour go to `main`
  directly.
- `main` reads as finished work: a fix to a commit's own change is squashed
  into it, even after a push (`origin` is the owner's alone; push with
  `--force-with-lease`). A defect found later is its own `fix` commit.
- After `main` moves, rebuild the desktop release from the main checkout
  with `nice -n 19 cmake --build build-release -j"$(nproc)"`.
- Never commit `build/`, `cache/`, zip fixtures, media or user data.
