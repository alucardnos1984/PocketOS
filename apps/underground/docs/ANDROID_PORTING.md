# Pocket Underground: Android porting notes

**State: preparation only.** No Android code exists; the core is written so
that one can be added without touching it.

## What a port needs

1. **A backend** implementing `pu_platform_t` (`main/pu_platform.h`):
   - `time_ms`: `clock_gettime(CLOCK_MONOTONIC)`;
   - `alloc`/`release`: `calloc`/`free`;
   - storage: stdio under the app's private files directory
     (`Context.getFilesDir()`), the same relative layout as the card;
   - `sfx`/`engine`: an AAudio or Oboe stream with the synthesiser that
     PocketOS lacks;
   - `entropy`: `getrandom()`.
2. **Input**: `MotionEvent` → `pu_game_touch()` (first pointer), the
   accelerometer at ~60 Hz → `pu_game_accel()` with `lat_axis`/`lat_sign` for
   the device's landscape orientation.
3. **Frames**: an `ANativeWindow` in RGB565 (or a GL texture); call
   `pu_game_frame()` with a surface of the window's logical size. The layout
   adapts by itself (`u = min(w, h) / 120`); higher-resolution assets come
   from the 2× masters.
4. **Lifecycle**: `onPause` → `pu_game_suspend()`; back → `pu_game_back()`.

## Saves

Saves are little-endian, field by field, with schema numbers and CRCs, so the
files in `saves/` copied from the card load on Android as they are.

## Things to keep true in the core

- Only the C standard library and `float` math.
- No absolute pixel positions; no assumptions about the frame rate (the
  simulation steps at a fixed 60 Hz regardless).
- No global mutable state except the developer font's table.
