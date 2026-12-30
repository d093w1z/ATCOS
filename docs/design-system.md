# ATCOS design system

The rules the game's screen follows, so that new UI looks like the rest of it. The
values live in code: colours and scaling in
[`Theme.hpp`](../src/game/graphics/Theme.hpp), the button in
[`Widgets.hpp`](../src/game/graphics/Widgets.hpp), the font in
[`UiFont.hpp`](../src/game/graphics/UiFont.hpp). If this page and the code disagree, the
code is right and this page needs fixing.

## Principles

1. **The scope comes first.** The controls sit in a sidebar on the left, and nothing is
   drawn over the middle of the scope for long. Banners are short and go at the top. The
   alert list goes at the bottom right.
2. **Colour means state, never decoration.** Green is normal, amber needs a look, red
   needs action now, cyan is what you selected or are about to send. Aircraft, strips,
   alerts and messages use the same colours for the same meanings.
3. **Text in fixed fields.** Data blocks, strips and lists keep their columns. A value
   changes, but its position doesn't, so the eye can find it again.
4. **One way to see, several ways to act.** You can click, drag, use the keyboard or
   type a command (with phraseology). All of them build the same clearance, and the
   reply is the same readback.

## Colour tokens

| Token | RGB | Use |
|---|---|---|
| `kBackground` | 10 14 20 | the scope |
| `kPanel` | 8 12 20 | sidebar, boxes, data block backgrounds (with alpha) |
| `kBorder` | 0 130 90 | panel and button outlines |
| `kText` | 210 225 215 | body text, info messages, aircraft not yet accepted |
| `kTextMuted` | 140 175 155 | secondary figures, hints, labels |
| `kCredit` | 125 160 145 | data attribution (always visible) |
| `kGood` | 0 210 120 | normal state, our aircraft, command carried out, points |
| `kWarning` | 255 200 50 | proximity, STCA, wake, wind shift, paused |
| `kAlert` / `kAlertText` | 255 80 75 / 255 115 105 | conflict, incidents, errors (the text variant reads better on dark) |
| `kSelected` | 0 200 255 | selection, drag lines, predicted path, active buttons |
| `kUnconcerned` | 105 115 112 | traffic handed on, or not ours |
| `kMap*`, `kIls` | dim greens, blue | rings, sector, fixes, runways, approach cones |

Text is at least 4.5:1 against the background (WCAG AA). Map lines stay quieter than
the traffic, and the Map setting (Dim 0.6×, Normal, Bright 1.4×) scales every `kMap*`
colour through `theme::Map()`.

## Typography

One font: DejaVu Sans Mono Bold. A monospaced font keeps the fixed fields lined up
(data blocks, strips, the alert list, the help table) without layout code, and the bold
weight stays readable at 10 px on a dark scope. Sizes in px at UI scale 1:

| Size | Use |
|---|---|
| 22 | game over title |
| 14–15 | incident banners, point pop-ups |
| 13 | separation and pause banners |
| 12 | sidebar body text, buttons, command line, message log |
| 11 | data blocks, strips' second line, alert list, typing hint |
| 10 | map labels, ring distances, attribution, timers |
| 9 | procedure fix labels |

Nothing goes below 9 px. Hierarchy comes from size, colour and position, not from other
typefaces.

## Space and scale

- Sizes and gaps are written in px at scale 1 and go through `theme::Px()` /
  `theme::TextPx()`. The UI scale is 1 up to a 720 px high window, then rises in 0.25
  steps up to 3. Zooming the scope is separate from the UI scale.
- Common gaps: 4 px between bars and the window edge, 6 px inside boxes, 8 px between
  a box and the scope edge.
- The sidebar is 272 px wide, but never more than 42% of the window. The scope gets the
  rest.
- The smallest window is 720 × 560. A small window zooms the scope out, and the
  sector never shrinks below ±14 NM.

## Components

- **Button** (`ui::Button`): a 1 px outline in `kBorder` and a centred label. Under the
  mouse it fills with `kSelected` at alpha 60. When active it draws in `kSelected`; when
  disabled it is dim and can't be clicked.
- **Data block**: text only, in fixed fields, with a leader line in 8 directions and 2
  lengths. The selected block, or the one under the mouse, opens to its full form. An
  alert tag (`CNF`, `STCA`, `WAKE 3.1/5`) or a transfer cue (`TO TOWER`, `HAND OFF`)
  goes on the line above it.
- **Strip**: two lines (callsign, type, origin-destination; then the route), with a
  marker on the right: `CNF` in red, `STCA` or `WAKE` in amber, `NEW` while the flight
  is not yet accepted.
- **Alert list**: at most 5 lines plus "+N more", worst first. Each line gives the tag,
  the pair, the distance and height between them, and for an STCA the time left.
  The outline takes the colour of the worst alert. Click a line to select the aircraft.
- **Clearance panel**: "now" and "new" columns side by side. A clearance set but not
  yet sent is spelt out on one amber line (`= NRV412 FL 40 HDG 120`) until SEND (Enter)
  or CANCEL (Esc). The ILS row says whether the aircraft can join from there.
- **Message log**: replies and events, newest at the bottom, fading after 6 s,
  coloured by tone (info, good, warning, alert).

## States and alerts

From least to most urgent:

| Level | Colour | Examples | Sound |
|---|---|---|---|
| Normal | green | our traffic, readbacks | none |
| Advisory | text | close pair (`PROX`), flight not yet accepted (white) | none |
| Warning | amber | STCA, wake gap, bad intercept, wind shift ahead | warning tone |
| Critical | red | conflict (`CNF`), incident, missed arrival | conflict tone every few seconds, incident tone, banner |

An alert shows in several places, in the same colour each time: on the aircraft (blip,
block tag, half-separation ring), in the alert list, on the strip, and once in the log.
An alert that lasts (a conflict) gets a countdown bar under the banner.

## Interaction patterns

- **Select**: click an aircraft, its block, its strip or an alert line, or use Tab and
  Shift+Tab.
- **Set up, then send**: `-`/`+`, the wheel, arrow keys, typed values and the DCT/ILS
  buttons build one pending clearance, and the predicted path shows it. Enter sends it;
  Esc drops it.
- **Point**: drag from an aircraft, or right-click. Near a fix (16 px) this means direct
  to the fix; anywhere else, a heading. It is sent at once.
- **Type**: the callsign plus clauses (`FL 40 HDG 120`) or phraseology. Tab completes,
  and a hint above the command line shows what can come next.
- **Pause**: Esc or F2 pause the game and Esc resumes it. You leave a game only through
  MENU, then LEAVE GAME, so a stray key can't end it.

## Kept on purpose

- **One monospaced font.** A second, proportional face for headings was considered. It
  would break the fixed fields and add a font to ship, for little gain on a radar
  screen.
- **Sidebar on the left, not panels over the scope.** Panels over the scope hide
  traffic. The sidebar costs width but never covers an aircraft.
- **No sweep line or phosphor afterglow.** Modern displays draw from processed tracks.
  A sweep would only add motion that competes with the alerts.
- **Desktop only.** The game needs a precise pointer and a keyboard to type commands.
  There is no touch or phone layout.
