# Pocket Underground: game design

The full brief is the owner's master specification (version 1.0). This page
records how it maps onto this device and the decisions taken so far; it
grows phase by phase.

## Premise

The player inherits Grandpa's Chronos D88: damaged (65 %), stock, no NOS. It
can never be sold and stays competitive when upgraded. Starting cash $500,
REP 0. The career must never lock: there is always a recoverable low-cost
event or another source of income.

## Controls on PocketOS

| Action | Input | Notes |
| --- | --- | --- |
| Steer | tilt | landscape, held like a wheel or flat; calibrated at the countdown and in Controls |
| Accelerate | automatic | |
| Brake | touch and hold anywhere | engages 60 ms after touch-down |
| NOS | double tap | one 2.5 s burst; refused with "NO NOS KIT" or "NOS EMPTY" |
| Pause | the on-screen button, top right; or the board's button / back | never brakes or fires NOS |

## Cars (fictional; initial balancing values)

| Car | Price | REP | Character |
| --- | ---: | ---: | --- |
| Chronos D88 | Grandpa's gift | 0 | rear-engined stainless wedge, heavy, weak stock, huge tuning ceiling, exclusive legacy parts |
| Kairo EK-R | $5,000 | 250 | light FWD hatch, revs high, nimble |
| Mizuno Roadster | $7,500 | 750 | light RWD roadster, best handling, low power |
| Shinobi S13 | $12,000 | 1,500 | RWD coupe, the drifter |
| Tora GT-R | $35,000 | 5,000 | heavy RWD GT, turbo straight-six character, top speed |

Physics values (Phase 2, fictional, for balancing; measured by the game at
100 % condition):

| Car | Layout | Mass | Peak power | 0–100 | Top speed | Character in the model |
| --- | --- | ---: | ---: | ---: | ---: | --- |
| Chronos D88 | rear-engined V6, RWD, 5-speed (5th an overdrive) | 1,230 kg | 98 kW | 8.4 s | 202 km/h | 36 % on the front, tired tyres, low redline, torque low down; tuning potential 1.0 |
| Kairo EK-R | front-drive 1.6, cam change | 1,070 kg | 140 kW | 6.4 s | 229 km/h | revs to 8,900; wheelspin in first |
| Mizuno Roadster | front-engined 1.6, RWD | 950 kg | 92 kW | 7.5 s | 201 km/h | the most grip and steering |
| Shinobi S13 | 2.0 turbo, RWD | 1,220 kg | 154 kW | 6.2 s | 241 km/h | boost lag, power oversteer |
| Tora GT-R | 3.0 twin turbo, RWD, 6-speed | 1,510 kg | 225 kW | 5.5 s | 267 km/h | torque in the middle, downforce |

## Driving (Phase 2)

- Steering is a request for "this much turn", the same at any speed; the
  tyres cap it, and asking for more is understeer. Bends push a car with a
  straight wheel to the outside.
- Off the road (beyond the rumble strips) grip falls to 62 % and rolling
  resistance rises five times.
- Lamps, palms, signs and bend markers are solid: a hit keeps 30 % of the
  speed. Highway barriers are walls you scrape along; a hit at an angle
  keeps 75 %. Traffic can be rear-ended, can rear-end you, and side-swipes.
- Every hit is counted with its closing speed, for damage in Phase 8.

## Ranks

Street Rookie 0–499, Night Racer 500–1,499, Street Specialist 1,500–3,999,
Underground Elite 4,000–9,999, Street Legend 10,000+.

## Decisions so far

- **One device, one finger.** All race touch input is a single surface; the
  pause button is the only zone.
- **Police appear only in Police Escape events** (enforced by the mission
  generator in Phase 9).
- **No audio on PocketOS**; the core issues sound events for Android.
- **Every number is data.** Cars, parts, prices and events will live in JSON
  under `data/` on the card, validated at load, so balancing does not need a
  rebuild.
