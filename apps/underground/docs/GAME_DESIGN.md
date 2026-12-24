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
| NOS | double tap | ignored when NOS is not installed or empty (Phase 2 race logic) |
| Pause | the on-screen button, top right; or the board's button / back | never brakes or fires NOS |

## Cars (fictional; initial balancing values)

| Car | Price | REP | Character |
| --- | ---: | ---: | --- |
| Chronos D88 | Grandpa's gift | 0 | rear-engined stainless wedge, heavy, weak stock, huge tuning ceiling, exclusive legacy parts |
| Kairo EK-R | $5,000 | 250 | light FWD hatch, revs high, nimble |
| Mizuno Roadster | $7,500 | 750 | light RWD roadster, best handling, low power |
| Shinobi S13 | $12,000 | 1,500 | RWD coupe, the drifter |
| Tora GT-R | $35,000 | 5,000 | heavy RWD GT, turbo straight-six character, top speed |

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
