# Host display continuity / DPI / player folding

Baseline: `eacead6cb11696a3720d46bec29af0868a2436ce` (1.0.53.4).

## Camera-only display path

- Ordinary image workers use the already published world models to rasterize an independent world-anchored map layer (special actors, enemy/own markers, unit labels, status buffs, cargo bubbles, crates and world lines). Screen-fixed toast, summary, sidebar UI and exact-camera gestures are not baked into these pixels. The old mixed `movable` rejection no longer gates the map layer.
- The Runtime's existing independent 60 Hz viewport publication is unchanged. `Client::tryCamera` reads only the small camera/geometry/visibility fields from its stable mapped slot under a try-lock. No new game memory reads, demand renewal, graph import, hooks, command admission or transport ABI changes.
- In native-scene presentation a dedicated passive Host window consumes the newest verified camera independently of Tactical sampling and HUD rendering. It uploads each new immutable raster once; subsequent camera-only updates move the window and recompute its destination clipping region (including a current radar exclusion when applicable), without copying/re-rasterizing its pixels. Source-camera-relative translation at every step prevents accumulating rounding error. A small 96-game-pixel coverage band from existing records avoids replacement raster jobs for camera-only motion within the band; data/pose changes and movement beyond its coverage still request a normal replacement. New areas not covered by the available source are transparent, never invented.
- When a replacement scene is composed, store the map raster as a distinct `WorldMap` compositor surface and resolve its placement against the scene's committed camera. An opaque scene or exact-camera input feedback is never reprojected by this rule. Other layers and statistics retain their existing Z ordering.
- A confirmed hidden UI, disconnected world, transform/geometry change or focus loss revokes the cached image. A brief torn camera observation retains the last verified camera; after 500 ms without new viewport publications the independent HWND hides. No failed read extends that hold.
- `overlay-camera-fast` records position-only moves, bitmap uploads, clip updates, viewport races and hides separately.

## Game canvas scale (corrected after e1b98d6)

- Native tooltip raster, fallback font, padding, border and relative offsets use output width/game width and output height/game height. Absolute cursor coordinates are not scaled again. Wrap/clamp in the actual output rectangle.
- Selected-unit panel converts the tactical canvas rectangle to client pixels once, preserving the bottom anchor. Panel dimensions, margins, drawing and inverse hit tests use the same exact canvas ratio, not Windows DPI. On constrained viewports fit uniformly. Desktop settings remain DPI-aware.
- 2560x1440 on a 2560x1440 output is 1x at every system DPI; 2560x1440 on 3840x2160 is 1.5x. Native 4K is 1x; 1080p stretched to 4K is 2x.

## Player statistics

Every visible player has a nonactivating, independently clickable header button. Cycle: expanded -> production-only (hide owned-only rows and owned counts; retain in-production/queued entries, player name and money) -> compact (no panel raster, only player-colored expand icon at the display's upper edge) -> expanded. Fully compact columns occupy only a button-width slot. Fold state belongs to the house identity, not array/column position; primary and secondary views share this local per-match state. A new match or demo resets it. Draw completion is accepted only for the current fold revision. Non-button overlay areas remain click-through (the secondary view retains its existing drag behavior).

## Verification boundaries

Portable fixtures exercise source-camera translation, clipping and radar masks, cached image reuse, fixed/scene identity, DPI 96–240 and inverse hit tests, player identity/reorder/rapid clicks/fold states, and the production wiring. Cross-compilation is not a live Windows/DWM or actual game test.
