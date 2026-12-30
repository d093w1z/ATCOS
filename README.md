# ATCOS — Air Traffic Control Simulator

[![CI](https://github.com/d093w1z/atcos/actions/workflows/ci.yml/badge.svg)](https://github.com/d093w1z/atcos/actions/workflows/ci.yml)

A real-time approach-control game in modern C++17 with SFML 3. Aircraft enter the
sector from every edge or take off from the runway in use. Arrivals must be vectored
onto the ILS and landed; departures and overflights must leave over their exit fix at
their assigned level. You control them with the
mouse or typed ATC commands while keeping everyone separated.

![Playing recorded Heathrow traffic: typed as said, SHT9C descends to 7000 ft to clear an STCA alert, and IBE07HH is turned onto the 27L localiser](docs/demo.gif)

## Features

- **Flight model.** Per-type performance for B777, B737, A320, ATR72 and C172: speeds,
  climb and descent rates (700-2200 ft/min) and acceleration. Speeds you give are
  indicated; aircraft fly about 2% faster through the air per 1000 ft, and the wind
  (veering and doubling by 3000 ft) carries them, so the data block shows ground speed
  and the speed vector the track over the ground. On a heading an aircraft drifts; on
  its own navigation (routes, direct-to, holds, the localiser) it crabs into the wind.
  Fast aircraft turn wider (bank-angle limited); 250 kt at most below FL100; an approach more
  than 300 ft above the glideslope 3 NM out goes around.
- **Start menu.** Play at the built-in airport or any real one, watch or play recorded
  or live traffic, and set the game speed and mode. It remembers the last choice.
- **Tutorial.** From the start menu: one arrival and a prompt for each step (select it,
  slow it, clear it for the ILS, watch it land) that waits for you and highlights the
  control to use.
- **Sound.** Short tones made in code: a warble while separation is lost, a low buzz
  for an incident, a chime for points, two beeps for a go-around or a wind shift.
- **Two modes.** Endless (the default): no game over; an incident costs 5 points and a
  go-around 1, and as the score drops the traffic eases off. Challenge: three strikes
  and the game is over.
- **Realism.** A setting on the settings page (`MENU`), separate from the mode.
  Standard warns of a bad localiser join or a follower too close on final. Realistic
  turns on more of the real rules:
  - pilots act 3-8 game seconds after they read back;
  - a new flight takes no instructions until you accept it (`ACC`);
  - too close behind on final is an incident;
  - a localiser joined at more than 30° or from above the glideslope is a go-around.
- **Saved games.** The game saves every minute and when you leave it; `Continue` on the
  start menu carries on where you were (games with real traffic aren't saved).
- **Flight plans.** Every aircraft is an arrival (`ARR` in its data block), an
  overflight or a departure with an exit clearance (`BRA`, or `BRA120` in the full
  block = leave over BRAVO at FL120). Overflights enter at a different level than their
  exit level. Departures take off from the runway in use, climb straight ahead to 5000 ft
  and wait for a climb and a `DCT` to their gate, so every aircraft needs work from the
  controller. Generated aircraft fly for made-up airlines (`NRV412`); real traffic keeps
  its real callsigns. Each has an origin and a destination: real airports 80-500 NM away
  (at the built-in aerodrome, a fixed set), on the side it comes in from or leaves by.
- **Hand-offs.** A new flight is still the last sector's (or, for a departure, tower's):
  its data block is white and its strip says `NEW`. `ACC` (or the first instruction you
  give it) accepts it, and it turns green. When you're done with it, transfer it: an
  arrival to tower with `TWR` once it is on the localiser, an overflight or departure to
  centre with `HND` near the boundary. Transferred flights turn grey and take no more
  instructions; one that lands or leaves still on your frequency scores a point less.
- **Strips.** With nothing selected, the sidebar shows a strip for each flight that is
  yours or coming: callsign, type, origin-destination, and its entry gate or exit fix and
  level. Conflicts come first, then STCA and wake alerts, then flights not yet accepted,
  each marked on the right (`CNF`, `STCA`, `WAKE`, `NEW`). Click one to select it.
- **Routes.** Arrivals come in over a gate and fly an arrival route on their own: the
  gate, an initial approach fix inside it (`BRAAR`), downwind and base fixes when the
  runway needs them (`DN27`, `BN27`), and the intermediate fix 10 NM out on the
  centreline (`IF27`). They descend for each fix's level (at or below 8000 ft at the IAF,
  3000 ft at the IF) and slow for its speed, and hold over the IF, their clearance
  limit, until cleared for the ILS. Arrivals bound for the same fix are stacked 1000 ft
  apart in the order they will get there, and the stack steps down as the bottom one
  leaves (a level you give takes it out of the stack). A heading takes an aircraft off its route, `DCT` to
  a fix on it skips ahead, and `RES` puts it back on. A level or speed you give stands
  over the route's. The procedures are generated from the runway in use (real ones
  aren't in the open data), and change with it.
- **Holding.** `HOLD <fix>` (or HOLD AT in the panel) sends an aircraft to a racetrack
  over the fix: right turns, 1-minute legs (1.5 above FL140), at most 230 kt, with the
  direct, parallel or teardrop entry its heading calls for. At an IAF it holds inbound
  toward the airport, at the IF on the runway heading. The scope draws each racetrack
  and the stack at the fix, highest first; `RES` leaves the hold along the route, and
  an ILS clearance joins from it.
- **Scope tools.** Range/bearing lines (`Ctrl`+drag), data blocks you can drag out of
  the way or swing round on their leader line, and a ring of half the separation minimum around aircraft in proximity or
  conflict, so two rings touching means minimum separation.
- **Wind.** Shown in the sidebar and as an arrow at the top left of the scope. The
  runway in use is the one facing it. Every 20–40 game minutes it shifts, with a warning
  3 game minutes ahead that says whether the runway will change. After a change, ILS
  clearances are only accepted for the new runway, and arrivals holding at the old
  runway's fixes leave the hold and fly on to the new one.
- **Summary.** Pausing shows how the game is going, and game over how it went:
  landings, exits, go-arounds, hand-offs made and missed, incidents, and the average
  time a flight spent in the sector.
- **Pacing.** New aircraft arrive on the game clock, every 3 game minutes at first,
  faster as the score rises and slower as it falls.
- **Sidebar.** The airport and the mode (Endless / Challenge) at the top, score, strikes (Endless: incidents), game clock and speed (with `-`/`+`), traffic counts, Pause /
  Help / Menu buttons, the selected aircraft's clearances and the message log sit in a
  column on the left, so nothing covers the scope.
- **Settings during play.** `MENU` opens a settings page in the sidebar (the game waits
  while it is open): game speed, traffic (Light / Normal / Busy), the mode for the next
  game, trails, speed vectors, range rings, map brightness, label size and sound volume. Changes apply at once and are kept with the
  start menu's choice. `LEAVE GAME` goes back to the start menu.
- **Set up a clearance, then send it.** The selected aircraft's panel shows what it is
  doing now next to the new values. `-`/`+` (held: repeats), the mouse wheel, a typed
  value, the arrow keys and the DCT / ILS buttons all change
  the new clearance, and its predicted path shows where it would go. `SEND` (Enter) gives
  it as one command, `CANCEL` (Esc) drops it. Or type it: `NRV412 FL 40 HDG 120 ILS 27`
  works too. Dragging from an aircraft or right-clicking points it at once: at a fix, direct to it, else that heading. Either way the reply is a plain readback ("NRV412, descend 4000 ft, turn
  right heading 120, cleared ILS 27"), held to what the aircraft type can fly. Levels
  below FL100 are in feet.
- **ILS approaches.** Localizer intercept and tracking, a 3° glideslope descent,
  touchdown detection, and a go-around if the aircraft overshoots. Clear it anywhere
  ahead of the runway: outside the approach cone the clearance is armed and the aircraft
  keeps its heading until it meets the localiser, so give it a heading that crosses it.
  Clear it from at or below the glideslope: the extended centreline has a tick every
  2 NM and the glideslope's height every 4 NM (about 300 ft per NM). From higher up it
  cannot descend fast enough, the panel and the reply say so, and it goes around at the
  runway, climbs to FL030 and waits to be cleared again. Arrivals enter near the
  glideslope for their distance out.
- **Separation monitoring.** 3 nm / 1000 ft minima. Aircraft in conflict turn red with a
  filled blip and `CNF` over the data block; close ones turn amber with a double outline. A conflict that lasts 5 s is an incident.
- **Safety nets.** Short-term conflict alert: every aircraft is flown on as cleared
  (headings, routes, holds, approaches) two minutes ahead, and a pair that would lose
  separation turns amber with `STCA` over the blocks and a warning, before it turns red.
  On final, each arrival must be its wake turbulence spacing behind the one ahead
  (ICAO: 4 NM behind a heavy for a heavy, 5 for a medium, 6 for a light; 5 for a light
  behind a medium; 3 otherwise); a follower too close shows `WAKE 3.1/5`. Joining the
  localiser at more than 30° or from above the glideslope draws a warning too. The
  warnings cost nothing yet.
- **Alert list.** Every conflict, STCA, wake gap and close pair is listed at the bottom
  right of the scope, worst first: the pair, their distance and height apart, and for an
  STCA the time left before separation is lost. Click a line to select the aircraft.
  When a transfer is due, the data block says `TO TOWER` or `HAND OFF`.
- **Radar display.** Data blocks are text in fixed fields, as on a real scope, so they
  never change width:

  ```
  BAW81CB ARR        callsign; ARR / ARM / ILS for an arrival, else its exit fix
  063↓040 26         level in 100s of ft, climb/descent, cleared level, groundspeed / 10 kt
  >BN27  S210 A320/M full block (selected, or under the mouse): route fix, >FIX direct, Hhdg or HOLD; speed; type/wake
  ```

  Click the level, speed or heading in a block to type a new one, or turn the wheel
  over it to step it. Blocks sit on a leader line in one of eight directions, move
  only after overlapping something for a second, and keep clear of fix and runway
  labels. The selected aircraft also shows a 20-minute predicted path. 1-minute speed
  vectors (0–3 min on the settings page) and history trails.
- **Real airports.** Play at any of 2,800 airports with scheduled service: real runway
  layouts, landing in one direction like the real thing, with entry/exit gates on
  nearby VORs and NDBs.
- **Real traffic as the game.** With `--game`, real flights join the game as they enter
  the sector, under their real callsigns, and a ghost marker shows where each one
  really went while you were vectoring it.
- **Real traffic.** Live ADS-B traffic around any point on the same scope, polled from
  a public API on a worker thread, or a recorded session of Heathrow arrivals and
  departures played back with the same projection and display. Click an aircraft for
  its details; pause, speed up or seek a recording; press `G` to play the traffic.

## Building

Requirements: CMake ≥ 3.12, Ninja, and a C++17 compiler (GCC, Clang or MSVC). All
libraries are fetched automatically. On Linux, SFML also needs the X11/OpenGL
development packages and, for sound, FLAC, Vorbis and Ogg (`libflac-dev libvorbis-dev
libogg-dev`); see [`.github/workflows/ci.yml`](.github/workflows/ci.yml).
Live traffic needs libcurl (`libcurl4-openssl-dev`); without it the game builds with
`--live` disabled.

```bash
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build          # also builds and runs the unit tests
cd bin && ./ATCOS            # run from bin/ so config and assets are found
```

With no options ATCOS opens a start menu: play at the built-in airport, take the
tutorial, play at any real airport (type its ICAO code), watch or play a recording, or watch or play live traffic,
and set the game speed and mode (Endless or Challenge). `Continue` carries on with the
saved game. It remembers the last choice in `bin/StartMenu.toml`. The
command-line options below skip the menu; `--game` alone plays the game as configured.

![The start menu](docs/menu.png)

Window size, the time scale and the airport live in
[`GameConfiguration.toml`](GameConfiguration.toml). The simulation runs in real units
(nautical miles, knots, flight levels, standard-rate turns, real climb rates).
`TimeScale = 15` gives the arcade pace; `TimeScale = 1` is real time.
Text and the HUD grow with the window (`UiScale = 0`, automatic) or by a fixed
`UiScale` such as `1.5`.

By default you play at the built-in ATCOS aerodrome (one runway, fixes ALPHA–ECHO). Pick
Play at airport in the menu, or set `Airport` under `[Game]` (for `--game`), to an ICAO code (`"EGLL"`, `"KJFK"`, `"VABB"`, ...) to play at a
real airport instead. Its runways come from [OurAirports](https://ourairports.com/data/)
(public domain), and up to five entry/exit gates are chosen from nearby VORs and NDBs,
spread around the airport. Compass-point gates (`NORTH`, `EAST`, ...) fill any directions
with no suitable navaid. Then `DCT` takes the gate names and `ILS` the runway designators
(`ILS 27L`). As at a real airport, only one landing direction is in use: the longest
runway's end facing the wind, plus the runways within 30° of it (both 27s at Heathrow in
the usual westerly, which every game starts with). Only those runways have ILS cones and accept an ILS clearance. The bundled
database is `assets/airports.txt`; rebuild it from fresh OurAirports CSVs with
[`tools/make_airports.py`](tools/make_airports.py).

## How to play

| Input | Action |
|---|---|
| Click aircraft or its data block | Select (click empty space: deselect) |
| `Tab` / `Shift+Tab` | Select the next / previous aircraft (with nothing typed) |
| Clearance panel (sidebar) | `-`/`+` or the wheel step heading (5°), speed (10 kt) and level (1000 ft); click a value to type it (Tab: next value); DCT (the fixes ahead on its route, else the gates) / ILS / RESUME ROUTE / HOLD AT / ACCEPT / CONTACT TOWER / HAND OFF buttons; `SEND` / `CANCEL` |
| Drag from aircraft / right-click | Point it there at once: on (or near) a fix, direct to it; anywhere else, that heading. The line snaps to the fix and says which (sends anything else set up too) |
| Left / Right, Up / Down | New heading -/+ 5°, speed -/+ 10 kt (with nothing typed) |
| `Shift`+Up / Down | New level -/+ 1000 ft |
| `Enter` / `Esc` (nothing typed) | Send the new clearance / drop it |
| `Tab` (while typing) | Complete the verb, fix or runway; lists the choices when several fit. A hint over the command line shows what can come next |
| Up / Down, Left / Right | Command history, cursor (while typing, or with nothing selected) |
| Mouse wheel | Zoom around the cursor |
| Middle-drag / `Shift`+drag | Pan the scope (watch mode too) |
| `Ctrl`+drag | Range/bearing line; an end dropped on an aircraft follows it. A right-click with nothing selected clears them |
| Drag a data block | Move it; it stays there relative to its aircraft |
| `Ctrl`+Left / Right, `Ctrl`+Up / Down | Turn the selected aircraft's leader line, make it long / short |
| Click a level, speed or heading in a data block | Type a new one in the panel; the wheel over it steps it |
| `Home` / `Shift`+`Home` | Back to the whole sector / centre on the selected aircraft (with nothing typed) |
| Click a line of the alert list | Select the aircraft it is about |
| `F1` | Toggle help (the game waits while it is open) |
| `F2` | Pause / resume |
| `Esc` | Closes help or settings, drops typed text or a new clearance, else pauses / resumes. To leave, `MENU`, then `LEAVE GAME` |
| `PgUp` / `PgDn` | Faster / slower game (1x to 30x; fixed with live traffic) |
| `R` (game over) | Restart |

Type commands into the bar at the bottom and press Enter. Each command starts with
the aircraft's callsign: made-up airlines such as `NRV412` in a generated game, the real
ones (`BAW123`) with real traffic. Its 4-digit squawk code works too. Selecting an
aircraft types the callsign for you:

```
NRV412 HDG 270    turn to heading 270
NRV412 SPD 220    set speed to 220 kt
NRV412 FL 80      climb/descend to 8000 ft (FL 120: FL120)
NRV412 DCT ALPHA  fly direct to fix ALPHA (gates and route fixes are labelled on the scope)
NRV412 ILS 27     cleared ILS approach runway 27 (arrivals, ahead of the runway)
NRV412 HOLD BRAAR hold at a fix (published inbound course, right turns)
NRV412 RES        resume own navigation on its route (after a heading or a hold)
NRV412 ACC        accept a new flight (any instruction does too)
NRV412 TWR        transfer an arrival on the localiser to tower
NRV412 HND        transfer to centre (overflights and departures, near the boundary)
NRV412 TL 250     turn left heading 250 (TR: right), the long way round if need be
NRV412 FL 40 HDG 120 ILS 27   several at once, read back as one
```

The same instructions can be typed as a controller says them, and mixed with the short
forms: `NRV412 DESCEND 4000 TURN LEFT HEADING 250`, `CLIMB FL120`, `REDUCE SPEED 180`,
`PROCEED DIRECT ALPHA`, `HOLD AT ALPAR`, `CLEARED ILS APPROACH RUNWAY 27`,
`CONTACT TOWER`, `CONTACT CENTRE`, `RADAR CONTACT`, `RESUME OWN NAVIGATION`.

Scoring:

| Outcome | Points |
|---|---|
| Arrival landed on the ILS | +3 |
| ... without being sent to tower first (`TWR`) | +2 |
| Overflight or departure leaves over its exit fix at its exit level (±500 ft) | +2 |
| ... without being handed to centre first (`HND`) | +1 |
| Overflight or departure leaves off its clearance | 0 |
| Go-around | Endless: -1 |
| Arrival leaves the sector (incident) | Endless: -5, Challenge: strike |
| Loss of separation lasting 5 s (incident) | Endless: -5, Challenge: strike |

A new aircraft arrives every 3 minutes of game time at first, and more often as the score
rises: 5 s sooner per point, down to every 90 s (and in Endless, below zero points, up
to every 4 minutes), with at most 8 on the scope. The time scale speeds the traffic up
with everything else. Pausing shows the game's stats in the corner of the scope. In
Challenge, three strikes end the game; the game-over screen sums it up (`R` plays again,
`Esc` goes back to the menu) and the best score at each airport is kept in
`bin/best-scores.txt`. The game in progress is saved to `bin/saved-game.txt`.

## Real traffic

```bash
cd bin && ./ATCOS --live                   # live traffic (Heathrow by default)
./ATCOS --live --record my-session.txt     # ...and save it for replay
./ATCOS --watch                            # bundled 11-minute Heathrow recording
./ATCOS --watch my-session.txt --speed 4   # any recording, 4x faster
./ATCOS --watch --game --speed 5           # play the recording's traffic
./ATCOS --live --game                      # play today's real traffic, in real time
./ATCOS --help                             # all options
```

Without `--game` these modes only show the traffic, and `Esc` goes back to the menu. Click
an aircraft to see its callsign, type, level, climb rate, speed and track; `F1` lists the
keys and explains the data blocks, and `G` starts a game with the traffic you are
watching. In a recording, `Space` pauses, `+`/`-` change the speed and `Left`/`Right`
jump 30 s. In live mode, `R` starts and stops a recording into `bin/recordings/`.

![Watching the Heathrow recording, with one aircraft's details open](docs/watch.png)

With `--game`, the traffic becomes the game:
- **Joining.** Each real flight between FL015 and FL200 joins as it comes into the
  sector, with its callsign, nearest modelled type, track, ground speed and level. The
  game's 8-aircraft limit and spawn separation still apply.
- **Flight plans.** Flights descending toward the airport become arrivals. The rest are
  overflights, cleared to the gate most nearly ahead of them and to a level 5,000 ft up
  or down, the way they were heading.
- **Ghosts.** From then on the flight is yours, and the real aircraft carries on without
  you. A grey square shows where it really is, joined to your aircraft when it's
  selected, so you can compare your vectors with the real controller's.
- **Speed.** Everything runs at the traffic's speed: real time when live, `--speed` for
  a recording. The airport is the traffic's, unless `[Game] Airport` says otherwise.

![A game with the recorded Heathrow traffic: real callsigns, ghosts of the real aircraft](docs/screenshot.png)

When only watching, each data block shows the callsign,
aircraft type, level in hundreds of feet with a climb (`↑`) or descent (`↓`) mark, and
ground speed in tens of knots.
Positions between reports are dead-reckoned from track and ground speed.

Live mode polls a free ADS-B API every 5 s on a worker thread. The status line
shows the feed's state and any error. The data source is credited on screen, as its
licence requires. The centre point, radius and provider are in the `[Live]` section of
[`GameConfiguration.toml`](GameConfiguration.toml). When the centre is an airport, its
runways are drawn under the traffic, which is also true for recordings
named after an airport. To watch a private location such as
your home, put a `[Live]` section in `bin/GameConfiguration.local.toml` instead. That
file overrides the main config and is not tracked by git.

| Provider | Data terms |
|---|---|
| [adsb.lol](https://adsb.lol) (default) | [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/) |
| [adsb.fi](https://adsb.fi) | personal, non-commercial use |
| [OpenSky Network](https://opensky-network.org) (`"opensky"`) | non-commercial; polled every 10 s; daily credit limits |

adsb.lol and adsb.fi need no account. OpenSky works anonymously with low limits, or with
an API client from your OpenSky account, which gets higher limits. The game fetches an
OAuth2 token with the client credentials, keeps it until it expires, and requests a new
one if it's rejected. Put `OpenSkyClientId` and `OpenSkyClientSecret` under `[Live]` in
`bin/GameConfiguration.local.toml`, never in the tracked config. OpenSky doesn't send
aircraft types, so data blocks show the callsign alone.

Recordings are plain text (one position report per line) and carry their own reference
point; see [`assets/replays/`](assets/replays/README.md).

## Architecture

The game is split into a simulation library with no graphics dependency and a thin
SFML front end:

```
src/
├── lib/core/      ATCOS_lib: the game world, no SFML, fully unit-tested
│   ├── simulation      traffic, spawning, command execution, separation, scoring
│   ├── aircraft        flight model and autopilot (direct-to, ILS); a plain value type
│   ├── aircraft_type   performance table and turn-rate model
│   ├── command_parser  text command → ParsedCommand
│   ├── conflict_detector  pairwise separation check
│   ├── game_session    mode, score, strikes, spawn timer
│   ├── airspace        fixes, runways, ILS: the built-in aerodrome or a real airport
│                       from the database, with generated gates
│   ├── geometry        world-frame vectors and heading math
│   ├── geo             lat/lon ↔ local NM projection, great-circle distance
│   ├── traffic         real-traffic reports, merge + dead reckoning, replay files
│   ├── feed            ADS-B API parsers (readsb, OpenSky), providers, OpenSky OAuth2,
│                       polling worker thread,
│                       TrafficSource (replay or live, with its clock)
│   └── seed            real flight → game aircraft (type, arrival/overflight plan)
├── game/          ATCOS executable (SFML)
│   ├── atcos           app root, command line, main loop
│   ├── Http            HTTPS GET/POST via libcurl
│   └── graphics/       StartMenu, RadarControl (input → Simulation, Simulation → drawables),
│                       WatchControl (replay or live feed → LiveTraffic → drawables), HUD
└── utils/         logging (spdlog), config (toml++), timers
tests/             GoogleTest suites for the core library
tools/             make_airports.py: OurAirports CSVs → assets/airports.txt
```

The simulation works in a flat world frame in nautical miles around the aerodrome (x east,
y north). Only the rendering layer knows about pixels: a `ScreenTransform` maps the world
to the window and handles zoom. `LocalProjection` converts latitude/longitude into the
same frame, which is how real ADS-B traffic gets onto the scope: `LiveTraffic` keeps the
newest report per aircraft (keyed by transponder address, so several sources can feed
it), extrapolates between reports and drops aircraft not heard for 60 s.

`LiveFeed` polls on its own thread and hands reports over under a mutex. It takes the
HTTP request as a function, so the unit tests drive it with canned JSON and never touch
the network. Report times come from the server's clock (its time minus each report's
age), so the same report seen in two polls is recognised and recorded only once.

Each frame, `RadarControl` advances the `Simulation`, sends it any typed command, and
then syncs one `AircraftShape` per aircraft from the simulation state. Rendering never
changes game state. Because `Aircraft` is a value type, the predicted path for the
selected aircraft comes from flying a copy forward with the real flight model, so it
also shows direct-to turns and ILS intercepts.

Libraries: [SFML](https://www.sfml-dev.org/), [spdlog](https://github.com/gabime/spdlog),
[toml++](https://github.com/marzer/tomlplusplus), [nlohmann/json](https://github.com/nlohmann/json),
[Tracy](https://github.com/wolfpld/tracy) (on-demand profiling) and
[GoogleTest](https://github.com/google/googletest), all pulled in with CMake
`FetchContent`, plus the system libcurl.

## Tests

```bash
ctest --test-dir build --output-on-failure
./bin/atcos_tests --gtest_filter='CommandParser.*'
```
