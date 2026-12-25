# Liquid Glass map

Which surfaces of the application are glass, and why.

## Rules

From Apple's guidance:

1. Glass is the layer of controls and navigation above content, never the
   content itself. [HIG, Materials](https://developer.apple.com/design/human-interface-guidelines/materials)
2. Use it sparingly, for the most important functional elements.
   [HIG, Materials](https://developer.apple.com/design/human-interface-guidelines/materials),
   [Adopting Liquid Glass](https://developer.apple.com/documentation/technologyoverviews/adopting-liquid-glass)
3. The clear variant only over visually rich content such as photos and video;
   the regular, more diffuse one wherever a component holds much text: alerts,
   sidebars, popovers.
   [HIG, Materials](https://developer.apple.com/design/human-interface-guidelines/materials)
4. No glass on top of glass.
   [Adopting Liquid Glass](https://developer.apple.com/documentation/technologyoverviews/adopting-liquid-glass)
5. Neighbouring glass is one group with one capture, and few pieces are on
   screen at once.
   [Applying Liquid Glass to custom views](https://developer.apple.com/documentation/swiftui/applying-liquid-glass-to-custom-views)
6. People can reduce or remove the effect.
   [Adopting Liquid Glass](https://developer.apple.com/documentation/technologyoverviews/adopting-liquid-glass)

Our own: where the background is always plain, glass shows nothing, so the
surface stays solid.

## Map

Glass: follows the slider. Tinted: glass that stays near the tinted end.

| Surface | Glass | Reason |
|---|---|---|
| Player bar | glass | Controls over video, the case the clear variant is for (1, 3) |
| Player on-screen message | glass | Two words and a meter over video, gone in a second (1) |
| Window buttons over video | glass | Controls floating over content (1); part of no other glass |
| Window buttons over a page | tinted | The same, over text as the reader's buttons below |
| Gallery: Close, the preview's Close, Previous and Next, the window buttons | glass | Controls over pictures (1, 3). The Gallery's title scrolls away, and its images pass beneath the window buttons |
| Speed panel | tinted | Controls with labels and numbers over video (3) |
| Player Inspector | tinted | Much text over video (3); its cards are flat tones on the one plate (4) |
| Card-added toast | tinted | Text over video, a page or results, short-lived (3) |
| Reader top info | tinted | Text over the book's text: clear glass breaks the characters beneath into pieces among its own (1, 3) |
| Reader bottom buttons | tinted, one group a side | Neighbouring controls share one piece (5), over text as above |
| Reader side panels | tinted | Much text over text (3); their cards are flat tones on the one plate (4) |
| Library menus, cover size popover | tinted | Transient controls that open over covers (3) |
| Reader selection menu, player Open menu | tinted | The same, over the book's text and over video (3) |
| Bookshelf and video library toolbars, their search fields | tinted | Glass lets the covers scroll beneath the row; the groups share one capture (1, 5) |
| Main window's buttons over those two pages | tinted | Beside the toolbar groups, over the same covers (1, 5) |
| Study sidebar | no | Stands beside the video, with nothing beneath it |
| Main sidebar, its floating toggle, shelf column | no | Beside the page, on the plain window |
| Other page toolbars and search fields, the main window's buttons there | no | Content scrolls below the row, not beneath it |
| Other menus and pickers | no | Over forms, lists and the plain window |
| Sheets and alerts | no | Over a dimmed window: nothing left to see through, and all text |
| Notices with Undo, the import card | no | Short text to be read at once, often over plain lists or on a glass panel (2, 4) |
| Tooltips, preview bubbles, combo box lists | no | Small text; more pieces than sparing use allows (2) |
| Compact player bar | no | Its dark scrim is the dimming layer over video already |
| Lookup window | no | Read closely; it only fades, by the owner's choice |
| Reader statistics line at the bottom | no | Bare text in the page's own colour, without a surface |
| Book text, cards, lists, settings, the Gallery's thumbnails and headings | no | Content (1) |

## Building with it

`GlassPlate` (src/views/components) is the only place that chooses between
glass and solid; `GlassBackdrop` is a capture that neighbouring plates share.
Their headers say how. Inside a panel of text on glass the kit's cards,
pickers, fields and buttons draw flat tones instead of surfaces:
`Theme.fills(Ground.glass)` holds both sets. On glass, a
button that is on shows it by its glyph alone (the accent, and the `chosen`
weight of `icon_map.js`), a picked tab, segment or value by an accent label on a
neutral capsule darker than the bar around it; there is no accent fill.
`Theme.chosenAccent` and `Theme.chosenInk()` hold the shades, picked for
contrast. The choice is `InterfaceGlass`'s, kept in `settings.json` and changed
in Settings, Appearance.
