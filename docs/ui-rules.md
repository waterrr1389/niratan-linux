# UI rules

How the interface behaves, so that every change decides alike. The owner's
decisions win over these rules, and these over the guidelines linked below.
Components are in `src/views/components/` unless a path is given. Clicks, hover
and the wheel over other content follow [qml-input.md](qml-input.md).

## Features and settings
- Build what the owner asked for or a problem they saw; that another app has a
  feature is no reason.
- Guard against what has happened or what endangers saved data, nothing else.
- Choose a default that works without a visit to Settings. Add a setting only
  when the owner needs both behaviours, never to avoid a decision. It applies at
  once, without Save or a restart.
- An uncertain match (a subtitle, a title) is shown but never chosen for the user.
- Playback speed carries on to the next video, unless that video has its own
  saved speed. Subtitle and audio delays belong to one video.

## Deleting
- Ask first when the content takes effort or a download to get back:
  dictionaries, fonts, profiles, books, shelves, collections, statistics, the
  word-audio database. Use `AlertDialog` with `acceptDestructive`.
- Do not ask when it is quickly entered again: an audio source's address, a
  search term. Needless questions teach people to click through them.
- Offer a real undo instead of a question where one is possible: a highlight, a
  subtitle in the mining history, a queued card. The deletion takes effect at once
  and `PageNotice` offers Undo for a few seconds; it brings back everything deleted
  meanwhile, in its place. Leaving the page makes the deletion final.
- The question names the thing and says what is lost or kept.
- A button that deletes or creates at once runs through `ClickGuard`, so a
  double click does not also hit the row that moved under the pointer.

## Dialogs
- Open one only for a decision the work cannot go on without, or a failure the
  user would otherwise miss. Success shows in the page itself, a passing result
  in a `PageNotice`.
- `AlertDialog` is for a question or message, `ModalSheet` for a task with its
  own content; files are chosen in the system's dialogs.
- The accept button names the action ("Delete", "Import"), never "OK" or
  "Confirm"; "OK" only closes a message. "Cancel" stands before it.
- Enter accepts from the text field and otherwise presses the focused button. It
  never triggers a deletion.
- Escape and a click beside the dialog both cancel; neither accepts. Only
  `SyncConflictDialog` ignores the click, so its question is not lost by accident.
- The first answer counts: a second click while the dialog fades does nothing
  (`AlertDialog.answerable`).
- Check input beside its field (`AlertDialog.submit`); a dialog does not open
  another one to complain.

## Popovers and menus
- A click elsewhere closes a popover or menu and does nothing beneath it. Qt's
  non-modal `Popup` and `Menu` let that click through, so check it in the window.
- A click on the button that opened a popover closes it again.
- `MenuPicker` chooses a value (`largeList` for long lists), `Menu` runs actions.
  A context menu only repeats actions that can also be reached visibly.

## Panels and motion
- Side panels build on `SidePanel`; other surfaces that slide use
  `RevealTranslate`. Both move on `Spring.Snappy`, as crisp as the home sidebar,
  with no visible bounce.
- The lookup window grows out of each new word on `Spring.Snappy` as it fades in,
  once its entries are drawn, and closes the same way back. A word looked up
  inside it changes the results in place. Its text stays still and it stays solid
  (`src/views/reader/LookupCard.qml`).
- Motion that can be reversed midway uses a `Spring`, a one-way fade a
  `Theme.motion…` duration; a page writes no numbers of its own.
- A closing surface takes no input, and nothing waits for motion to end.
- The window's top strip moves the window whatever covers the page, except under
  a control, a menu or a dialog's dim. An open panel stays open while it moves.

## Focus and shortcuts
- A click never takes the keyboard. Tab reaches the controls and shows where it
  is, except in the player's bar, which has shortcuts instead.
- Closing a panel, dialog or lookup gives the keyboard back to the page.
- Escape closes only the topmost thing: the lookup, then the panel, then full
  screen. Shortcuts never fire while a text field has the keyboard.
- Every shortcut has a visible control too. An icon-only button has a tooltip and
  an accessible name (`ToolbarButton` and `ChromeButton` set both, `IconButton` and `GlyphButton`
  take the tooltip from the name).

## Lists
- Lists scroll by wheel and scroll bar, not by dragging (`acceptedButtons:
  Qt.NoButton`), so a click right after scrolling counts.
- Rows in settings are reordered by a handle with `ReorderArea`: dragging back
  undoes the move, and the row menu has Move Up and Move Down.

## Long work
- Nothing blocks the window: files, network and imports run off the interface
  thread. Work over a second shows progress, with a count when one is known.
- Long work can be cancelled and keeps what is finished. `LoadingOverlay` has no
  way out, so use it only when the page cannot be used meanwhile.
- One failure does not stop the rest; failures are listed together at the end.

## Errors and empty states
- Say what failed and what to do next in plain words. The title names the
  failure, not just "Error". Nothing the user started fails silently.
- Show an error where it happened: `FormError` in forms, `SheetMessage` in sheets.
- An empty page says how to fill it, with the button if there is one:
  `UnavailableView` for a page, `ListStatus` for a list.

## Text and numbers
- Buttons and titles use Title Case, sentences sentence case. Write "…" and "×",
  not "..." and "x". Names from files or the network are `Text.PlainText`.
- One formatter each: `PlayerKeys.formatTime` for a position in media,
  `PlayerKeys.formatDelay` for a delay, `PlayerSpeed.label` for speed,
  `StatisticsFormat` for reading time and characters. Other numbers, dates and
  file sizes follow the user's locale.

## Over video
- Text and controls read over a white and a black frame alike: on a solid
  `Theme.floatingBackground`, or `Theme.overlayForeground` on a dark scrim.
- Glass, if it comes, belongs to controls and never to content.

Common practice: [KDE HIG](https://develop.kde.org/hig/),
[GNOME on dialogs](https://developer.gnome.org/hig/patterns/feedback/dialogs.html),
[Apple on alerts](https://developer.apple.com/design/human-interface-guidelines/alerts),
[Nielsen's heuristics](https://www.nngroup.com/articles/ten-usability-heuristics/).
