# Pointer input in QML views

Rules for clicks, hover and the wheel in `src/views/`, so that a control or a
surface drawn over other content keeps its input instead of passing it to
what lies beneath (the chapter, the video stage, the tool buttons).

The Qt documentation matching the installed Qt (6.12.1) is in
`/usr/share/doc/qt6/` (package `qt6-doc`), as HTML. The pages behind these
rules:

- `qtquick/qtquickhandlers-index.html`, section "Pointer Grab"
- `qtquick/qml-qtquick-taphandler.html`, `gesturePolicy`
- `qtquick/qml-qtquick-hoverhandler.html`, `blocking`
- `qtquick/qml-qtquick-mousearea.html`, `propagateComposedEvents`
- `qtquickcontrols/qml-qtquick-controls-abstractbutton.html`

Search them with `rg` rather than relying on memory; Qt's input behaviour has
changed between releases.

## How a press is delivered

A press visits the items under the point from the top of the Z order down:
first each item's handlers, then the item. An item can only take an
exclusive grab, and an item that accepts the press ends the delivery. A
handler can also take a passive grab, which does not end the delivery; a
handler holding a passive grab is guaranteed the move and release events
even when an item or handler above takes a grab. While no exclusive grab is
taken, the handlers beneath see the press as well and react to the same
click. So whatever should stop the layers below must accept the press
itself, at the moment of the press.

## Rules

1. A button or clickable row is a Qt Quick Controls button (an item that
   accepts the press), or a `TapHandler` with
   `gesturePolicy: TapHandler.ReleaseWithinBounds`, which takes an exclusive
   grab on press and cancels when released outside. The default
   `DragThreshold` policy only takes a passive grab; use it only to add
   behaviour to an item that already handles the press, never as the whole
   of a control. The Qt overview page shows a button with a default
   `TapHandler`; the `TapHandler` page is the one that applies.
   - Rows and cards inside a `ListView`, `GridView` or `Flickable` take the
     same policy. The view filters its children's events and takes the grab
     once a press moves past the drag distance in a direction it scrolls, so
     a press-drag on a row still scrolls the view (and a `DragHandler` on
     the view still starts), while a click that slides across the row still
     clicks. Verified on Qt 6.12.1 for every policy; the default only loses
     the sliding click.
   - A handler for a button the item does not otherwise take (the right
     button on a `Button`, which only takes the left) is the whole control
     for that button and takes the same policy.
   - Put the handler on a plain `Item`, not on a `Text` or `Label`: those
     take the press for their links and drop it, so an item beneath or an
     enclosing `Flickable` then takes the grab from the handler and the
     click is lost.
   - Two `ReleaseWithinBounds` handlers cannot share one press: give the
     left button one handler with `onTapped` and `onDoubleTapped`. `tapped`
     is emitted on every click at once; `exclusiveSignals:
     TapHandler.SingleTap | TapHandler.DoubleTap` holds a single click back
     for the double-click interval.
2. A surface drawn over interactive content (a side panel, a popup or card,
   a sheet over the stage) declares `InputShield {}` from the control kit as
   its first child, so it sits below the surface's own controls. The shield
   takes presses of every button and the wheel, and takes hover as an item
   (`hoverEnabled`) without accepting the event, so hover and
   tooltips beneath stay off while the surface's own `HoverHandler`s still
   report. Do not add `HoverHandler { blocking: true }` to a surface: it
   also silences the surface's own hover handlers. Bind its
   `enabled` when the surface lets input through in some state, as the
   compact video bar does. Do not spell the parts out in a page. A shield
   only covers what lies beneath its surface. An area with `hoverEnabled`
   declared above others takes their hover even with
   `acceptedButtons: Qt.NoButton`: one over the video stage kept hover from
   the subtitles and the lookup card. To watch the pointer over content, put
   a `HoverHandler` on the item that holds it.
   The strip along the window's top (`ChromeWindow.titleBarHeight`) keeps
   moving the window under every such surface: an `InputShield` drags it
   there itself (`WindowDragArea`), and a press that stays in place is still
   the surface's click. So a surface's own click, such as the one that closes
   it, is the shield's `onClicked`; a `TapHandler`, or a bare `MouseArea` as
   large as the page, holds the window in place. Where a shield must not take
   hover, use `WindowDragArea`. Only what is modal covers the strip: a menu or
   popover, whose first click outside just closes it, and a dialog's dim (a
   `ModalSheet` lies on shields, so it does not).
3. An empty `TapHandler` blocks nothing. Do not use one as a guard.
4. A surface that takes hover as an item (an `InputShield`, a modal
   dialog's dim) clears hover beneath it, both a `HoverHandler`'s `hovered`
   and a `MouseArea`'s `containsMouse`, so a covered control's tooltip goes
   away.
5. A click never takes the keyboard (`focusPolicy: Qt.TabFocus`, see
   AGENTS.md); opening a panel over content that held the keyboard moves it
   to the page, whose key handling knows the panel is open.
6. A menu or popover is `modal` with a clear `Overlay.modal: Item {}`, so the
   click that closes it does nothing else; the style's `Menu` and `ComboBox`
   already are. `dim: false` does not do: the click then still reaches
   handlers beneath.
7. A disabled control passes its click to what lies beneath. Over content that
   reacts to clicks, put an `InputShield` under it.
8. A surface that closes over content that reacts to clicks has a
   `SecondClickShield` in its page, for a double click on its Close.
9. What hands a press to the window manager goes through
   `ChromeWindow.startMove` or `startResize`. The button's release may never
   come back from there, and an item left pressed swallows the window's next
   click; both end the press.

## Tests

A control or surface that lies over interactive content gets an end-to-end
test in its real window: a click on the control and on a blank part of the
surface, a hover across it, and a wheel over it where the content beneath
scrolls, each checked against what the layer beneath would have done (a
page turn, a playback toggle, a tool request, a tooltip). First show that
the layer beneath does react to the same input when nothing covers it, so
the check cannot pass because the input never arrives.
