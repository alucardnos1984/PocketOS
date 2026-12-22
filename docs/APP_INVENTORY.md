# PocketOS application inventory

Every application, watchface and test module in this tree, as of Phase 3.5,
with what it needs and a recommendation for the Waveshare ESP32-S3-Touch-AMOLED-1.91-M
(240 × 536). **Recommendations only: nothing has been removed, moved or
redesigned.** The product direction they follow, approved at the Phase 3.5
checkpoint and set out in [PRODUCT_REQUIREMENTS.md](PRODUCT_REQUIREMENTS.md):

- A standalone handheld entertainment and utility device, not a smartwatch.
  No iPhone notifications, no smartphone notification mirroring, no phone
  integration.
- Priorities: gaming and entertainment; retro emulation; a Zuma-inspired
  marble shooter; Wi-Fi and BLE discovery and authorized diagnostics; clock,
  calendar, timers and utilities; battery percentage, voltage and system
  monitoring; an app-oriented home screen.
- Plants vs Zombies and Angry Birds are excluded from the planned games.
- Watchfaces become apps, clock styles, widgets or screensavers; redundant
  ones are removed only after the owner approves each removal.
- Core firmware in flash; optional content on a microSD card of 8 GB or more.
  The device boots and its essential functions work without a card.

Totals: 20 built-in apps and 7 built-in watchfaces in the firmware;
74 loadable apps, 40 loadable watchfaces and 1 loader test module,
115 modules in all. (`faces/common` is the faces' shared code, not a module: it
is why an earlier count said 116.)

## How to read it

- **Needs** comes from each module's actual imports, recorded by
  `tools/check_module.py` against the firmware's symbol table:
  - *Wi-Fi/Internet*: HTTP, TCP, network state, scan or FTM.
  - *BLE*.
  - *ESP-NOW link*: two devices.
  - *Speaker*, *Beeper*, *Microphone*, *IMU*.
  - *Multitouch*.
  - *Card files*: the microSD.
  - *Notifications*: the phone's.
  - *JPEG*: hardware decoder.
- **Audio on the target (\*).** The target board's published
  specification (README) lists the display, touch, the QMI8658 IMU, microSD
  and the battery, but no speaker, microphone or audio codec. Speaker, beeper
  and microphone are therefore marked \* as *unconfirmed on the target*. This
  inventory does not assume them. The beeper uses the speaker today.
- **Build** is the Phase 3.5 module build with ESP-IDF 6.1.1, after every
  check, including the compatibility identifier and the hardware atomics.
  **Size** is the stripped `.so`.
- **Card assets** are the packs and portal pages a module brings beside its
  `.so`. All of them go on the microSD; faces are copied into the flash.
- **Display** is how much the layout must change from 368 × 448 to the
  much narrower 240 × 536. It is a static estimate from the number of
  hard-coded screen dimensions in the module's own sources:
  - *Reflow*: two or fewer; an LVGL layout to rearrange.
  - *Rework*: 3 to 9.
  - *Redesign*: 10 or more, a fixed playfield or canvas.
  - *Scale*: an emulator or renderer with a fixed internal resolution.
  Every module needs at least a layout pass: the aspect ratio goes from 0.82
  to 0.45. No module has been run on the target.

## Built-in apps (in the firmware, `components/aos_apps`)

| App (ID) | Purpose | Role | Recommendation | Notes |
|---|---|---|---|---|
| Actividad (`aos.activity`) | Steps today against a goal, and the week | Utility | **Keep in flash** | IMU step counter |
| Alarmas (`aos.alarm`) | Alarms | Utility | **Keep in flash** | must work without a card |
| Calculadora (`aos.calc`) | Calculator | Utility | **Keep in flash** |  |
| Calendario (`aos.calendar`) | Month calendar | Utility | **Keep in flash** |  |
| Conversor (`aos.convert`) | Unit converter | Utility | **Move to SD** | optional |
| Linterna (`aos.flashlight`) | A white screen at full brightness | Utility | **Keep in flash** |  |
| Nivel (`aos.level`) | Spirit level (IMU) | Utility | **Move to SD** | optional |
| Vida (`aos.life`) | Conway's Game of Life and Langton's ant | Toy | **Move to SD** | optional |
| Enlace (`aos.link`) | Pairing and the other devices around, over ESP-NOW | Wireless | **Keep in flash** | the link several games and apps use |
| Musica (`aos.music`) | Plays music from the card | Media | **Keep in flash, review** | the player lives in the HAL; needs a speaker or headphones |
| Notificaciones (`aos.notifs`) | Notifications received from the phone (Apple ANCS) | Phone | **Remove** | smartphone notification mirroring, outside the product direction |
| Pato goma (`aos.pato`) | Runs keyboard and mouse scripts the owner writes on a USB-attached computer | Utility | **Move to SD, review** | USB HID automation; confirmation on every run |
| Control PC (`aos.pcremote`) | The device as a USB keyboard and media controller for a computer | Utility | **Move to SD** | USB HID |
| Fotos (`aos.photos`) | Photos from the card | Media | **Keep in flash** |  |
| Pomodoro (`aos.pomodoro`) | Pomodoro work timer | Utility | **Move to SD** | optional |
| Control BT (`aos.remote`) | Controls the phone's music over BLE (Apple AMS) | Phone | **Remove** | smartphone integration, outside the product direction |
| Ajustes (`aos.settings`) | Settings, update, diagnostics, the portal | System | **Core (flash)** |  |
| Cronometro (`aos.stopwatch`) | Stopwatch with laps | Utility | **Keep in flash** |  |
| Temporizador (`aos.timer`) | Countdown timer | Utility | **Keep in flash** |  |
| Reloj mundial (`aos.worldclock`) | Times in other cities | Utility | **Move to SD** | optional |

All of them are LVGL screens compiled into the firmware. They need a layout pass
for 240 × 536 with the rest of the UI (launcher, status bar, Settings).

## Built-in watchfaces (`components/aos_ui/aos_face_*.c`)

| Face (ID) | Recommendation |
|---|---|
| aos_face_analog.c (`analog`) | Clock style (flash) |
| aos_face_binary.c (`binary`) | Clock style (flash) |
| aos_face_digital.c (`digital`) | Clock style (flash) |
| aos_face_flip.c (`flip`) | Clock style (flash) |
| aos_face_minimal.c (`minimal`) | Clock style (flash) |
| aos_face_nixie.c (`nixie`) | Clock style (flash) |
| aos_face_rings.c (`rings`) | Clock style (flash) |

The seven built-in faces are the natural home-screen clock styles to keep in flash.

## Loadable apps (`apps/`, microSD)

| App (ID) | Purpose | Role | Needs | Build | Size | Card assets | Display | Recommendation | Notes |
|---|---|---|---|---|---|---|---|---|---|
| Hola (`demo.hello`) | The template to write an app of your own. | Developer | Beeper\* | ok | 3.2 KB | 3.2 KB html | Reflow | **SDK sample, not shipped** | the template for new apps |
| Lua (`aos.lua`) | A Lua interpreter: a text file on the card is an app. | Developer | Beeper\*, Multitouch, Card files | ok | 146.5 KB | 18.4 KB html | Redesign | **Keep (SD)** | Lua interpreter: scripts on the card are apps |
| Python (`aos.python`) | MicroPython on the watch: scripts are written in the portal and every .py in python/apps runs on the watch. | Developer | Beeper\*, Multitouch, Card files | ok | 318.3 KB | 24.6 KB html | Rework | **Keep (SD)** | MicroPython: the largest module after DOOM |
| ARKANOS (`demo.arkanos`) | Brick breaking: twelve walls. | Game | Beeper\*, IMU | ok | 33.6 KB | — | Rework | **Keep (SD)** |  |
| Asteroides (`demo.asteroides`) | Rocks in space, in neon: turn, thrust with inertia and shoot, with bosses, upgrades and a twelve-sector campaign. | Game | Speaker\*, IMU, Multitouch, Card files | ok | 113.6 KB | — | Rework | **Keep (SD)** |  |
| Atasco (`demo.atasco`) | A sliding-block puzzle: 25 levels, each with its least number of moves. | Game | Beeper\* | ok | 21.4 KB | — | Reflow | **Keep (SD)** |  |
| Blackjack (`demo.blackjack`) | Blackjack against the house: six decks, insurance, doubling and splitting, and a basic-strategy hint. | Game | Beeper\* | ok | 41.3 KB | — | Rework | **Keep (SD)** |  |
| Bolos (`demo.bolos`) | Ten-pin bowling thrown with a swing of the arm: the watch reads the speed, the line and the turn of the wrist, in the hand or on the wrist. Ten pins with physics and a ten-frame sheet. | Game | Speaker\*, Beeper\*, IMU, Card files | ok | 77.0 KB | — | Reflow | **Keep (SD)** | thrown with the arm (IMU) |
| Burbujas (`demo.burbujas`) | A bubble shooter in three modes: endless, levels with a ceiling coming down, and two minutes against the clock. | Game | Beeper\* | ok | 38.7 KB | — | Rework | **Keep (SD)** |  |
| Buscaminas (`aos.mines`) | Minesweeper, with two-finger zoom. | Game | Beeper\* | ok | 12.9 KB | — | Rework | **Keep (SD)** |  |
| Caños (`demo.canos`) | Join the tank to the drain before the liquid runs: six plants with their own liquid, turning pipes or completing the run. | Game | Speaker\*, Beeper\*, Card files | ok | 73.5 KB | — | Rework | **Keep (SD)** |  |
| Cauce (`demo.cauce`) | Wooden pieces carrying stretches of groove, slid until the ball has a way through. 24 levels, each with its least. | Game | Beeper\* | ok | 32.1 KB | — | Reflow | **Keep (SD)** |  |
| Chatarra (`demo.chatarra`) | A turn-based robot RPG: eight zones, 61 rooms, 64 parts, a team of three and fights against the other watch. | Game | — | ok | 189.8 KB | — | Rework | **Keep (SD)** | inherited warning fixed in Phase 3.5 |
| Claude Jump (`demo.cjump`) | A vertical platformer with five zones, coins and sixteen costumes. | Game | Beeper\*, IMU | ok | 32.3 KB | — | Rework | **Keep (SD)** |  |
| Claudito (`demo.claudito`) | A virtual pet in hand-drawn pixel art. | Game | Beeper\* | ok | 33.8 KB | — | Reflow | **Keep (SD)** | virtual pet |
| Criaturas (`demo.criaturas`) | A sanctuary of mythical creatures on a floating island that grows a little at a time and keeps producing while the watch sleeps: ten 3D species from the phoenix to the yeti that evolve through four forms, eggs, crosses that give 90 rare creatures, a 10x10 bestiary and three short games with them: duel, flight and runes. | Game | Beeper\*, IMU, Card files | ok | 49.5 KB | 3415.9 KB pak | Rework | **Keep (SD)** | 3.4 MB of packs |
| Crucigrama (`demo.crucigrama`) | A 5x5 mini crossword a day in Spanish, English or German, with its own big-key keyboard, hints, the time and the streak. | Game | Beeper\*, Card files | ok | 27.6 KB | 144.7 KB pak | Rework | **Keep (SD)** |  |
| Dados (`aos.dice`) | Dice with any number of sides, rolled by shaking the watch. | Game | Beeper\*, IMU | ok | 7.5 KB | — | Reflow | **Keep (SD)** |  |
| Doom (`demo.doom`) | Doom at 35 fps, with sound and music. Bring the WAD to the card (the shareware DOOM1.WAD works). | Game | Speaker\*, Multitouch, Card files | ok | 428.3 KB | — | Scale | **Keep (SD)** | needs the WAD on the card; 320x200 scales to 240x150 |
| Espectros (`demo.espectros`) | Neon ghosts float all around you and the screen is a window: turn and move the watch to find them and catch them in the sight. Standing or seated, easy or normal, by levels or endless. | Game | Speaker\*, IMU | ok | 49.4 KB | — | Rework | **Keep (SD)** | motion-aimed (IMU) |
| Flappy (`demo.flappy`) | One button, one bird, the usual pipes. | Game | Beeper\* | ok | 8.0 KB | — | Reflow | **Keep (SD)** |  |
| Flipper (`demo.flipper`) | An upright 2D pinball in neon: bumpers, a ramp, drop targets, multiball; a tap per flipper, and shaking the watch nudges the table. | Game | Beeper\*, IMU, Multitouch, Card files | ok | 54.2 KB | — | Rework | **Keep (SD)** | a tall playfield suits 240x536 |
| Fusión (`demo.fusion`) | Slide the numbered tiles: two equal ones that meet fuse into one of double the value. Goals, time attack and stones. | Game | Beeper\*, Card files | ok | 41.4 KB | — | Rework | **Keep (SD)** |  |
| 2043 (`demo.2043`) | A vertical shooter, an homage to 1943, with a different boss on every planet. | Game | Beeper\*, IMU | ok | 42.6 KB | — | Rework | **Keep (SD)** | vertical shooter: suits 240x536 |
| Game Boy (`demo.gameboy`) | A Game Boy and Game Boy Color emulator for your own games on the card, with the cross and the buttons on screen, battery saves, a quick save and sound. It brings no games. | Game | Speaker\*, Multitouch, Card files | ok | 77.0 KB | — | Scale | **Keep (SD), priority** | emulator; 160x144 scales 1.5x to 240x216 with room for controls |
| Gecko (`demo.gecko`) | A gecko runs without end along a causeway over the jungle, the temple and the desert: lanes, jumps and corners with a twist of the wrist. | Game | Beeper\*, IMU, Card files | ok | 69.2 KB | 1326.3 KB pak | Reflow | **Keep (SD)** | 1.3 MB of packs |
| Gemas (`demo.gemas`) | Match three, with jewels drawn in code. | Game | Beeper\* | ok | 34.9 KB | — | Reflow | **Keep (SD)** |  |
| Generala (`demo.generala`) | Generala, the five-dice game with Argentine rules: three rolls, the kept dice in the tray and the score sheet. Alone, against the watch or 2 to 4 passing it around; shake it to roll. | Game | Beeper\*, IMU | ok | 38.3 KB | — | Rework | **Keep (SD)** |  |
| Golf (`demo.golf`) | Golf with a golfer made in Blender: three eight-hole courses, a 3D view and a map, a tournament and a clothes shop. | Game | ESP-NOW link, Speaker\*, Beeper\*, Card files | ok | 145.5 KB | 1097.8 KB pak | Redesign | **Keep (SD)** | 1.1 MB of packs |
| Hockey (`demo.hockey`) | Table air hockey to 7 goals: against the watch at four levels, or across two watches with half the table on each screen. | Game | ESP-NOW link, Beeper\* | ok | 44.2 KB | — | Reflow | **Keep (SD)** | two devices over ESP-NOW |
| Laberinto (`aos.maze`) | A ball through a generated maze, by tilting the watch. | Game | Beeper\*, IMU | ok | 12.8 KB | — | Reflow | **Keep (SD)** |  |
| Lumbre (`demo.lumbre`) | A turn-based roguelike in pixel art: go down twelve floors of a well with the only thing you have, your light, to the ember that keeps the sun alight. | Game | Speaker\*, Card files | ok | 111.0 KB | 1030.7 KB pak | Redesign | **Keep (SD)** | 1 MB of packs |
| Mate en dos (`demo.mate`) | Chess puzzles from the Lichess database: mate in 1, 2 and 3, tactics by score and a puzzle of the day with its streak. | Game | Beeper\*, Card files | ok | 34.2 KB | 260.7 KB pak | Redesign | **Keep (SD)** |  |
| Mila (`demo.mila`) | A Sokoban with Mila, a black kitten: forty levels around the house, and her little house to play with her. | Game | ESP-NOW link, Speaker\*, Beeper\*, Card files | ok | 103.5 KB | 6490.6 KB pak | Rework | **Keep (SD)** | 6.5 MB of packs |
| Monster Hop (`demo.monsterhop`) | Tommy hops cell by cell through 24 levels of monsters collecting keys, with bosses, a shop and an album. | Game | ESP-NOW link, Speaker\*, Beeper\*, Card files | ok | 135.3 KB | 17324.1 KB pak | Rework | **Keep (SD)** | 17 MB of packs: the largest card footprint |
| Neon Snakes (`demo.neon`) | Neon snakes: the classic, or a battle of four against bots or the other watch. | Game | ESP-NOW link, Beeper\*, IMU | ok | 33.5 KB | — | Rework | **Keep (SD)** |  |
| NES (`demo.nes`) | A NES emulator with the d-pad and buttons on the screen, battery saves and a quick save. You bring the games, in the card's nes/ folder. | Game | Speaker\*, Multitouch, Card files | ok | 156.5 KB | — | Scale | **Keep (SD), priority** | emulator; 256x240 scales to 240x225 |
| Palabra (`demo.palabra`) | Guess the five-letter word in six tries, in Spanish, English or German: the word of the day, the same on every watch, and free games. | Game | Card files | ok | 25.0 KB | 90.3 KB pak | Reflow | **Keep (SD)** |  |
| Parejas (`demo.parejas`) | The memory game: turn two cards over and find the pairs, against the clock, against the machine or against the other watch over the link. | Game | ESP-NOW link, Beeper\* | ok | 57.2 KB | — | Reflow | **Keep (SD)** |  |
| Pong (`aos.pong`) | Pong across two watches: the ball leaves the top of one and comes down the other. | Game | ESP-NOW link, Beeper\* | ok | 8.3 KB | — | Rework | **Keep (SD)** | two devices over ESP-NOW |
| Ruedas (`demo.ruedas`) | Wheels of beads that touch and cross: every colour to its wheel, the pearls to the crossings. 24 levels, each with its least. | Game | Beeper\* | ok | 29.2 KB | — | Reflow | **Keep (SD)** |  |
| Simon (`aos.simon`) | The colour-and-sound memory game. | Game | Beeper\* | ok | 6.4 KB | — | Reflow | **Keep (SD)** |  |
| Solitario (`demo.solitario`) | TriPeaks, Golf, FreeCell and Pyramid, with solvable hands, undo, hints and statistics. | Game | Beeper\*, Card files | ok | 57.0 KB | — | Rework | **Keep (SD)** | card layouts need the most rework |
| Sudoku (`demo.sudoku`) | Sudoku in five levels graded by technique, 6×6, Diagonal, Killer and a daily challenge, with notes and hints that explain. | Game | Card files | ok | 77.7 KB | — | Redesign | **Keep (SD)** | a square grid: fits 240 wide with smaller cells |
| Tablero (`demo.tablero`) | Four in a row, reversi and draughts, against the watch at five levels or against the other watch over the link. | Game | ESP-NOW link, Beeper\* | ok | 58.9 KB | — | Reflow | **Keep (SD)** |  |
| Topos (`demo.topos`) | Whack-a-mole in three modes. The one in a hard hat takes two taps, the golden one is worth a lot, the bomb is not touched. | Game | Beeper\* | ok | 45.7 KB | — | Reflow | **Keep (SD)** |  |
| Truco (`aos.truco`) | Argentine truco against the machine or the other watch, with the cards drawn and the matchsticks. | Game | ESP-NOW link, Beeper\* | ok | 27.9 KB | — | Reflow | **Keep (SD)** |  |
| Turbo (`demo.turbo`) | An arcade racer in pseudo-3D: seven stages, steered by tilting the watch, a garage with twelve paints. | Game | ESP-NOW link, Speaker\*, Beeper\*, IMU, Card files | ok | 93.8 KB | 4024.6 KB pak | Rework | **Keep (SD)** | 4 MB of packs; steered by tilting (IMU) |
| Vitral (`demo.vitral`) | Pieces of coloured glass fall into a window of lead; a row of a single colour is a vitral and scores triple. | Game | Beeper\*, IMU | ok | 57.7 KB | — | Redesign | **Keep (SD)** |  |
| Radio (`aos.radio`) | Internet radio on a sixties front panel: nine keys, the dial and the cover art. | Media | Wi-Fi/Internet, Speaker\*, Radio, Card files, JPEG | ok | 23.7 KB | 36.6 KB html | Rework | **Keep (SD)** | internet radio; needs a speaker |
| Grabadora (`app.recorder`) | Voice memos to WAV on the card, with a live waveform. | Media | Speaker\*, Beeper\*, Microphone\*, Card files | ok | 19.1 KB | — | Reflow | **Keep (SD)** | needs a microphone |
| Video (`aos.video`) | MJPEG videos from the card, with sound. | Media | Speaker\*, Card files, JPEG | ok | 16.8 KB | — | Reflow | **Keep (SD)** | MJPEG at 368x448 today: re-encode for 240x536 |
| Visor 3D (`demo.visor3d`) | 3D models from the card, turned with one finger and zoomed with two. | Media | — | ok | 23.5 KB | 25.1 KB html | Reflow | **Keep (SD)** | inherited symlink removed in Phase 3.5 |
| Cámaras (`aos.camaras`) | IP cameras live, RTSP H.264 or MJPEG, added from the portal. | Network | Wi-Fi/Internet, Card files, JPEG | ok | 36.8 KB | 10.5 KB html | Reflow | **Keep (SD)** | IP cameras over Wi-Fi; configured from the portal |
| Clima (`aos.clima`) | The weather from Open-Meteo, with the city chosen from the portal. | Network | Wi-Fi/Internet, Beeper\*, Card files | ok | 31.3 KB | 7.4 KB html | Rework | **Keep (SD)** | Open-Meteo over Wi-Fi |
| Cotizaciones (`aos.cotiz`) | Exchange rates, chosen from the portal. | Network | Wi-Fi/Internet | ok | 13.0 KB | 9.2 KB html | Rework | **Keep (SD)** | exchange rates over Wi-Fi |
| Mapas (`demo.mapas`) | OpenStreetMap drawn by the watch, with search and offline zones. | Network | Wi-Fi/Internet, Card files | ok | 75.5 KB | 41.8 KB html | Reflow | **Keep (SD)** | OpenStreetMap; offline zones on the card |
| Remoto (`aos.remoto`) | A Home Assistant remote: pages of buttons, gestures and a dial turned with the wrist. | Network | Wi-Fi/Internet, Beeper\*, IMU, Card files | ok | 28.5 KB | 48.3 KB html | Rework | **Keep (SD)** | Home Assistant remote |
| Sensores (`aos.sensores`) | Up to four Home Assistant sensors with three hours of chart. | Network | Wi-Fi/Internet | ok | 10.7 KB | 11.8 KB html | Reflow | **Keep (SD)** | Home Assistant sensors |
| Afinador (`aos.tuner`) | A chromatic tuner and a sound level meter. | Utility | Beeper\*, Microphone\* | ok | 17.7 KB | — | Reflow | **Keep (SD)** | needs a microphone |
| Hábitos (`demo.habitos`) | Habits, weight or mood: a day is marked with one tap, with the streak and two weeks in a chart. On the portal, the long history. | Utility | Card files | ok | 29.5 KB | 39.0 KB html | Reflow | **Keep (SD)** |  |
| Marcador (`aos.marcador`) | A scorekeeper for the wrist: truco's matches, beans, tennis and padel with their rules, and a tally counter the side button clicks. | Utility | Beeper\*, Card files | ok | 49.2 KB | — | Rework | **Keep (SD)** |  |
| Metrónomo (`aos.metronome`) | A metronome with a pendulum, time signatures and accents, keeping time by the speaker's samples. | Utility | Speaker\*, Beeper\* | ok | 17.2 KB | — | Rework | **Keep (SD)** | needs a speaker |
| Notas (`demo.notas`) | Notes and lists, like the shopping list, written from the phone in the portal and ticked on the watch with a touch. | Utility | Beeper\*, Card files | ok | 20.5 KB | 30.2 KB html | Reflow | **Keep (SD)** | edited from a browser through the portal |
| Pixel Art (`aos.pixel`) | 8x8 and 16x16 drawings with frames that become a GIF. | Utility | ESP-NOW link, Beeper\*, Card files | ok | 33.2 KB | 28.8 KB html | Reflow | **Keep (SD)** | pixel art editor |
| QR (`aos.qr`) | QR codes for someone else to scan: your Wi-Fi without reading out the password, your contact and your links, set up from the portal. | Utility | Wi-Fi/Internet | ok | 11.6 KB | 11.9 KB html | Reflow | **Keep (SD)** | shows codes, e.g. Wi-Fi sharing |
| Reloj de ajedrez (`aos.chessclock`) | A chess clock for the table: each half of the screen is a player, with increment, Bronstein, delay, time per turn and hourglass. | Utility | Beeper\* | ok | 21.0 KB | — | Rework | **Keep (SD)** | two halves of the screen: suits a tall display |
| Respirar (`demo.respirar`) | Guided breathing: a flower that opens and closes with 4-7-8, box, coherence or your own pattern, and a streak of days. | Utility | Beeper\* | ok | 19.1 KB | — | Reflow | **Keep (SD)** |  |
| Sorteos (`demo.sorteos`) | A coin, a wheel and names drawn from your lists: shake the watch and out it comes. The lists, from the portal. | Utility | Beeper\*, IMU, Card files | ok | 20.8 KB | 8.6 KB html | Reflow | **Keep (SD)** |  |
| BLE (`aos.ble`) | A Bluetooth LE scanner and analyser: who is around, what it seems to be and what it says. | Wireless | Wi-Fi/Internet, BLE, Beeper\*, Card files | ok | 180.5 KB | — | Reflow | **Keep (SD), priority** | BLE scanner and analyser: core of "wireless exploration" |
| Escaner (`aos.netscan`) | The wifi networks around, and the hosts and ports of the network. | Wireless | Wi-Fi/Internet | ok | 7.4 KB | — | Reflow | **Keep (SD), priority** | Wi-Fi networks, hosts and ports |
| Radar (`aos.radar`) | Where the other watch is, by its signal and by time of flight. | Wireless | Wi-Fi/Internet, ESP-NOW link, Beeper\* | ok | 9.7 KB | — | Reflow | **Keep (SD), priority** | distance to another device by RSSI and Wi-Fi FTM |
| Vuelos (`aos.vuelos`) | The aircraft passing near, live on a radar: altitude, speed and route (data from adsb.fi). | Wireless | Wi-Fi/Internet, Card files | ok | 43.2 KB | 305.9 KB pak | Rework | **Keep (SD)** | aircraft nearby from adsb.fi over Wi-Fi |
| Walkie (`aos.walkie`) | A walkie-talkie between two watches: hold to talk. | Wireless | ESP-NOW link, Speaker\*, Microphone\* | ok | 8.8 KB | — | Reflow | **Keep (SD)** | two devices over ESP-NOW; needs a microphone and a speaker |

## Loadable watchfaces (`faces/`, copied from the card into flash)

All faces draw into the shared 368 × 448 canvas of `faces/common/face_common.h`
(`FC_W`, `FC_H`). One header holds the size, but every composition assumes the
current aspect ratio and needs redesign for 240 × 536.

Recommendation vocabulary:

- **Clock style**: a selectable look for the home or lock screen clock.
- **Widget**: information shown on the home screen.
- **Screensaver**: an ambient animation.
- **App candidate**: an interactive toy better as an app.
- **Remove**: depends on a phone.

| Face (ID) | Purpose | Needs | Build | Size | Card assets | Recommendation | Notes |
|---|---|---|---|---|---|---|---|
| face_acuario (`face.acuario`) | An aquarium whose fish come for the food you drop with a tap. | IMU | ok | 15.0 KB | — | **App candidate (toy)** | interactive aquarium |
| face_agua (`face.agua`) | The battery as water that stays level when you tilt the watch. | IMU | ok | 12.5 KB | — | **Screensaver** | battery as tilting water |
| face_agujas (`face_agujas`) | The time written by twenty-four small clocks whose hands all turn together when the minute changes; colours and dance from its page. | IMU, Card files | ok | 14.5 KB | 17.2 KB html | **Clock style** |  |
| face_arena (`face.arena`) | An hourglass of sand that piles on the digits. | IMU | ok | 10.8 KB | — | **Screensaver** |  |
| face_avisos (`face_avisos`) | The time is a sun and every iPhone notification still on the watch's list is a planet going round it, in its app's colour; the phone's battery is a moon with its phase. Touch a planet to see what it is. Solar system, neon or minimal on its page. | BLE, Card files, Notifications | ok | 23.7 KB | 20.2 KB html | **Remove** | shows iPhone notifications |
| face_bloques (`face_bloques`) | The time built of pieces of four squares: when the minute turns, the digits that change come apart and fall, and new pieces drop in turning until they fit into the new digit. A tap builds it all again. Palette, speed and seconds from its page. | IMU, Card files | ok | 18.1 KB | 25.6 KB html | **Clock style** |  |
| face_casa (`face_casa`) | Four things of your house from Home Assistant, with a tap to switch a light. | Wi-Fi/Internet, Card files | ok | 12.1 KB | 7.1 KB html | **Widget** | Home Assistant |
| face_cielo (`face_cielo`) | The real sky over your city right now, with the time: the stars with their brightness and colour, the constellations, the planets and the Moon in its phase, worked out on the watch with no network. Tilt the watch to look elsewhere. Lines, names, colours (all red, for the dark) and field on its page. | IMU, Card files | ok | 38.0 KB | 15.8 KB html | **Widget** | the sky over a city |
| face_criatura (`face_criatura`) | A little creature that lives on the watch's battery: charged it hops and plays, low it crawls and yawns, on the charger it eats lightning and if the watch runs warm it sweats; Spark, Battery or Caterpillar, with its colours from its page. | IMU, Card files | ok | 28.3 KB | 28.1 KB html | **App candidate (toy)** | a pet fed by the battery |
| face_crono (`face_crono`) | A dress chronograph on the whole screen, round or in its shape, with a tachymeter bezel, subdials and six backgrounds; the chronograph starts, stops and resets from the edge. | Card files | ok | 29.1 KB | 20.0 KB html | **Clock style** |  |
| face_eco (`face_eco`) | Lines round the time that move with the sound of the place; colours and style from its page. | Speaker\*, Microphone\*, Card files | ok | 21.0 KB | 20.5 KB html | **Screensaver** | reacts to sound: needs a microphone |
| face_esqueleto (`face_esqueleto`) | A skeletonised mechanical watch with a one-minute tourbillon at 6: the whole train turns at its ratios and the balance swings at 4 Hz with its hairspring, pallet fork and escape wheel. Metal and background from its page. | Card files | ok | 39.6 KB | 15.6 KB html | **Clock style** |  |
| face_ferro (`face_ferro`) | A black, glossy drop of ferrofluid behind the time: it slides as you tilt the watch and grows spikes that beat with the sound of the place; colour and shape from its page. | Speaker\*, Microphone\*, IMU, Card files | ok | 19.4 KB | 18.2 KB html | **Screensaver** | reacts to tilt and sound |
| face_foto (`face_foto`) | A photo from the card behind the time; the photos are uploaded from its page. | Card files, JPEG | ok | 14.9 KB | 26.9 KB html | **Clock style** | a photo from the card behind the time |
| face_fuego (`face.fuego`) | Flames that rise and lick the time, and lean with the watch. | IMU | ok | 10.8 KB | — | **Screensaver** |  |
| face_gecko (`face_gecko`) | The game's gecko walks on the glass, clings to the edge when you tilt the watch and catches the fly a tap lets go. | IMU, Card files | ok | 168.1 KB | 4.5 KB html | **App candidate (toy)** | tie-in with the Gecko game; 170 KB |
| face_generativo (`face_generativo`) | Figures that draw themselves round the time and change as it goes: spirographs, Lissajous curves that come from the time, a slow dive into the Mandelbrot set, a tree that grows and blossoms, or threads of colour on a field of noise. Style, colours, speed and how often it renews on its page. | Card files | ok | 19.8 KB | 25.6 KB html | **Screensaver** |  |
| face_glow (`face_glow`) | A black screen with the time: wherever you touch or drag a finger a neon trace lights up and fades slowly, like a UV lamp on photoreactive paper. Colour, width and fade on its page. | Card files | ok | 12.9 KB | 15.2 KB html | **Screensaver** | touch-drawn neon |
| face_hello (`face.hello`) |  | IMU | ok | 4.3 KB | — | **SDK sample, not shipped** | the template for new faces |
| face_horizonte (`face_horizonte`) | A cockpit's attitude indicator with the time in the middle: sky and ground lean with the watch, the turn indicator reads the gyroscope and a tap levels it; analog or glass cockpit from its page. | IMU, Card files | ok | 24.1 KB | 23.9 KB html | **Screensaver** | attitude indicator (IMU) |
| face_info (`face_info`) | Much at a glance round the time: the weather, the watch's and the iPhone's batteries, the steps, the next alarm, the notifications, the Moon or the seconds, in four small gauges with their arcs and two wide places. What goes where, the colours and the background on its page. | Wi-Fi/Internet, BLE, IMU, Card files, Notifications | ok | 28.5 KB | 18.3 KB html | **Widget, review** | drop the iPhone battery and notification parts |
| face_jardin (`face_jardin`) | A potted plant that grows with the day's steps: it sprouts in the morning, adds leaves as you walk and flowers at the goal; it wilts a little if you sit still for long and sleeps at night. Below, a shelf with the last six days. Sunflower, bonsai or cactus, colours and goal from its page. | IMU, Card files | ok | 26.8 KB | 31.7 KB html | **Widget** | grows with the day's steps |
| face_kaleido (`face.kaleido`) | A kaleidoscope that turns with the wrist and changes colour under your finger. | IMU | ok | 10.5 KB | — | **Screensaver** |  |
| face_lava (`face_lava`) | A lava lamp behind the time: the wax rises, stretches, melts together and sinks again, and the pool slides where you tilt the watch. Colours and speed from its page. | IMU, Card files | ok | 16.2 KB | 17.6 KB html | **Screensaver** |  |
| face_lcd (`face_lcd`) | A liquid-crystal digital watch of the eighties, of its own design: seven-segment digits with the ones that are off faintly visible, the day and the date, alarm, hourly chime, Bluetooth and battery. A tap lights its greenish glow; MODE goes to the date and the stopwatch. Four colours, 12 or 24 h and the case on its page. | BLE, Beeper\*, Card files | ok | 23.6 KB | 19.9 KB html | **Clock style** | drop the phone connection indicator |
| face_lluvia (`face.lluvia`) | The time amid falling code that lights up as it crosses the digits. | — | ok | 10.7 KB | — | **Screensaver** |  |
| face_luna (`face.luna`) | Today's Moon as your hemisphere sees it, with the rising and setting of the Sun and the Moon. | Card files | ok | 20.3 KB | — | **Widget** | moon phase, sunrise and sunset |
| face_mascota (`face_mascota`) | A pet you can stroke, that sleeps at night and eats while the watch charges. | IMU, Card files | ok | 18.0 KB | 5.1 KB html | **App candidate (toy)** | merge with Claudito or Criatura |
| face_mundo (`face_mundo`) | A map of the world with the night drawn where it really is right now, worked out on the watch with no network: a soft twilight, the city lights on the dark side, a sun where it is overhead and a ring on your city. Below, the time in two more cities with their summer time. Realistic, minimal or neon from its page. | Card files | ok | 65.7 KB | 28.9 KB html | **Widget** | world map with the night |
| face_navidad (`face_navidad`) | A Christmas tree with twinkling lights on a snowy night, with the time and how long until Christmas and New Year; the snow piles up on the ground and the branches, slides when you tilt the watch and flies when you shake it. Lights, snow and scene from its page. | IMU, Card files | ok | 27.9 KB | 15.1 KB html | **Screensaver** | seasonal |
| face_ojos (`face_ojos`) | Two eyes over the time that look where you tilt the watch, blink when touched, squint at a loud noise and sleep at night; human, cat, robot, cartoon or owl. | Speaker\*, Microphone\*, IMU, Card files | ok | 24.3 KB | 28.3 KB html | **App candidate (toy)** | eyes that follow tilt |
| face_orbitas (`face.orbitas`) | A solar system with stars in parallax. | IMU | ok | 10.8 KB | — | **Screensaver** |  |
| face_paisaje (`face.paisaje`) | A landscape with the hour's sky and the forecast's weather, of a city or a beach. | Wi-Fi/Internet, Card files | ok | 26.6 KB | 5.3 KB html | **Widget** | weather landscape |
| face_palabras (`face.palabras`) | The time written out in words, in Spanish, English or German. | — | ok | 7.6 KB | — | **Clock style** | time in words |
| face_pendulo (`face_pendulo`) | A pendulum clock with the time on its dial: the pendulum swings with real physics and hangs towards the ground however you turn the watch; shake it and it knocks the case and calms down. Wood, bronze or modern from its page. | Speaker\*, Beeper\*, IMU, Card files | ok | 26.7 KB | 24.8 KB html | **Clock style** |  |
| face_plasma (`face.plasma`) | Colours that ripple behind the time and change as you tilt the watch. | IMU | ok | 10.4 KB | — | **Screensaver** |  |
| face_radar (`face_radar`) | A sonar with the time in the middle whose sweep shows the WiFi networks and Bluetooth devices around as blips: nearer the stronger the signal, shaped by what they are. It looks only with the screen lit. Colours and what it shows from its page. | Wi-Fi/Internet, BLE, Card files | ok | 19.0 KB | 21.5 KB html | **Widget, priority** | Wi-Fi and BLE sweep: wireless exploration |
| face_sismografo (`face_sismografo`) | A pen writes how the watch moves on a strip of paper, with the time in the same ink; a swipe shows the whole day as a seismogram. Paper, ink and scale from its page. | IMU, Card files | ok | 19.9 KB | 20.8 KB html | **Screensaver** | motion trace (IMU) |
| face_terminal (`face_terminal`) | A console that writes the time and the watch's state as commands: at the top the output of date with the time large, below battery, steps, uptime, weather and notif typed letter by letter, with their output and a blinking cursor. Green, amber, white or blue phosphor, scan lines and glow, the commands and the prompt's name on its page. | Wi-Fi/Internet, IMU, Card files, Notifications | ok | 49.2 KB | 20.1 KB html | **Clock style** | state as console text; drop the notification line |
| face_zen (`face_zen`) | A zen garden round the time: raked sand with stones under a grazing light; your finger rakes furrows that fade by themselves over the hours. Sand, pattern and stones from its page. | Card files | ok | 20.7 KB | 23.5 KB html | **Screensaver** |  |

## Test modules (`tools/so_tests/`)

| Module (ID) | Purpose | Build | Size | Recommendation |
|---|---|---|---|---|
| globtest (`test.globtest`) | checks the loader's GLOB_DAT relocation with an addend | ok | 1.8 KB | **Test only, never shipped** |

## Summary of the recommendations

- **Built-in apps:** 1 core (flash), 10 keep in flash, 7 move to sd, 2 remove. Remove the two
  phone integrations, Notifications (ANCS) and Control BT (AMS). Moving optional
  tools to the card frees flash for the core.
- **Loadable apps by role:** 3 developer, 46 game, 4 media, 6 network, 10 utility, 5 wireless.
  73 keep (sd), 1 sdk sample. Every
  loadable app fits the product direction: none depends on a phone.
- **Watchfaces:** 5 app candidate, 9 clock style, 1 remove, 1 sdk sample, 16 screensaver, 8 widget. Plus the 7
  built-in clock styles.
- **Wireless exploration**, the area with the most direct product fit:
  BLE scanner, network scanner, Radar (RSSI/FTM), Vuelos, the radar face and
  the ESP-NOW link.
- **Gaps against the product requirements** (new work, not in this tree):
  - the Zuma-inspired marble shooter (Burbujas, a bubble shooter, is the
    closest existing game; the marble shooter is a new, original game);
  - a battery and system monitor app (percentage, voltage, charge state,
    memory and storage); today this is spread over Settings and several
    watchfaces.
- **Hardware to confirm before deciding:** speaker and microphone on the
  1.91-M.
  - 17 loadable apps and 4 faces import the speaker.
  - 6 modules import the microphone: Afinador, Grabadora, Walkie, face_eco, face_ferro, face_ojos.
  - 53 of 74 loadable apps use the beeper for feedback.
- **Largest card footprints:**
  - Monster Hop, 17 MB.
  - Mila, 6.5 MB.
  - Turbo, 4 MB.
  - Criaturas, 3.4 MB.
  - An 8 GB card holds all of them many times over.

Generated by `docs/internal/esp-idf-phase35/make_inventory.py` from the tree and
the Phase 3.5 module build. The recommendations are the author's proposal for
review, not decisions.
