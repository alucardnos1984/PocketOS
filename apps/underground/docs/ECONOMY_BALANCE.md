# Pocket Underground: economy balance

**State: not started (Phase 5 and 6).** Recorded here so far: the starting
values and the rules the balance must keep.

## Starting values

Cash $500, REP 0, Chronos D88 at 65 % condition, stock, no NOS.

## Rules

- No permanent bankruptcy: at every point at least one event with no entry
  fee and a payout above the cheapest repair is available.
- Damage never blocks progress: a repair to drivable condition always costs
  less than that event pays.
- Menu refreshes are not a reward source: the event board rotates on a seed
  derived from the career's seed and the number of races run, not on time or
  on opening the menu.
- Replaying a completed event pays, at a reduced rate.

## Tooling (planned)

A host program (`tests/economy_sim.c`) that plays careers with a scripted
player of three skill levels against the generated events, and reports the
races needed for each car, each stage of each part, and each legacy chapter.
Its output table goes here.
