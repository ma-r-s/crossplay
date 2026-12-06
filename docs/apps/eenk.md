# EENK

Interactive fiction player for compiled [Ink](https://www.inklestudios.com/ink/)
stories on ESP32-S3 / PSRAM CrossPlay devices, backed by the shared
[`eenk`](https://github.com/t0mg/eenk) `lib/EenkCore` core and
[`t0mg/inkcpp`](https://github.com/t0mg/inkcpp) (`eenk-patches`).

## Shelf & SD layout

EENK lives as a single row inside **APPS** (`src/apps_local/Shelf.cpp`), with
its own paged Story Library as the front door. It shares the SD card layout of
the standalone eenk firmware so one card works on both firmwares:

- `/stories/<folder>/story.bin`: compiled Ink binary with the 128-byte eenk
  `StoryMetadata` header.
- `/stories/<folder>/story.media`: optional `ENKM` 1-bpp image sidecar supplying
  inline story images (streamed pixel plots), 1:1 152x152 `@thumbnail` library
  artwork (falling back to `@cover`), and full-screen `@cover` sleep artwork.
- `/stories/<folder>/<stem>.ttf` (plus `-bold`, `-italic`, `-bolditalic`):
  optional `@font` TrueType/OpenType font streamed via CrossPlay's `TtfEpdFont`,
  falling back to `/.fonts/`, `/fonts/`, and CrossPlay's reader font.
- `/.eenk_saves/<folder>.sav`: ENK3 saves (logical styled paragraphs +
  inkcpp snapshot + named/auto checkpoints); flushed on sleep/exit and when
  `@autocheckpoint` or an explicit `# CHECKPOINT` / `# CHAPTER` tag fires, and
  reads legacy ENK1/ENK2 saves.
- `/.crosspoint/eenk/session.cfg`: last open story path for cold-boot and
  sleep/wake (`shelf::resumeFromWake`) resume.
- `/.crosspoint/eenk/settings.cfg`: app font size, margin preset, and story
  font override.
- `/.crosspoint/eenk/cover.bmp`: cached top-down 1-bpp BMP exported on demand
  from the open story's `@cover` for CrossPlay's Cover, Cover + Custom, and
  Cover + Transparent sleep screen modes.

## Installing stories

1. **USB serial (same UX as standalone eenk):** open **EENK** to its Library
   screen and connect from the eenk website Device Manager or `eenky` over Web
   Serial. While the Library is open, `EenkActivity::ownsSerialStream()` yields
   `logSerial` so `EenkSerialServer` speaks protocol v2
   (`OK EENK 2 0 crossplay-eenk <chunk> host=crossplay fonts=ttf`). On HWCDC
   boards, `EenkSerialServer` grows `rx_queue` to 4096 B during a transfer and
   restores 256 B + CrossPlay's `setTxTimeoutMs(1)` on exit.
2. **On-device `.eenk` ZIP unpack:** drop a `.eenk` package into `/stories/` or
   `/stories/inbox/` (via CrossPlay's Web File Manager, WebDAV, or USB Drive).
   Opening the EENK Library unpacks `story.bin`, `story.media`, and `.ttf`/
   `.otf`/`.ttc`/`.cpfont` entries into `/stories/<folder>/` (skipping
   `.epdfont` and rejecting path traversal), verifies `story.bin`, and deletes
   the archive. Corrupt archives are quarantined to `.eenk.bad`.

## Architecture & vendoring

- `lib/inkcpp/` and `lib/EenkCore/` are vendored at pinned SHAs via
  `tools_local/eenk/sync_inkcpp.sh` and `tools_local/eenk/sync_core.sh` (never
  hand-edited inside CrossPlay).
- `src/apps_local/eenk/EenkLayout.{h,cpp}` is the single adapter over
  CrossPoint's `ParsedText` and `TextBlock`, handling inline bold/italic runs,
  RTL auto-alignment via `ParsedText`/`MiniBidi`, halftone-dimmed history,
  choice hit-testing, and inline `.media` bitmaps.
- **Note on Arabic/Thai shaping:** RTL word ordering and right-alignment follow
  CrossPlay's EPUB reader (`ParsedText` + `MiniBidi` + `TtfEpdFont`); complex
  Thai/Arabic glyph shaping depends on CrossPlay's reader stack rather than
  eenk's standalone shapers.
- **Upstream seams:**
  - `Activity::ownsSerialStream()` (default `false`) in
    `src/activities/Activity.h`, `ActivityManager.{h,cpp}`, and one guard in
    `src/main.cpp` around `devbridge::update()` and the release `CMD:SCREENSHOT`
    reader.
  - One `eenksleep::isActiveStoryOpen()` / `prepareCoverBmp()` hook in
    `src/activities/boot_sleep/SleepActivity.cpp` so an open EENK story supplies
    its `@cover` in CrossPlay's Cover, Cover + Custom, and Cover + Transparent
    sleep modes.
  - Both seams are documented in `LOCAL_SCOPE.md` and pinned by
    `host-tests/eenk/run.sh`.

## Verification

- Host tests: `./host-tests/eenk/run.sh` (vendored `inkcpp` smoke, freestanding
  `EenkCore` `-fno-exceptions -fno-rtti -Werror`, `EenkScreens`, `EenkSession`,
  `EenkSettings`, `EenkSerialProtocol`, `EenkMediaBmp`, and the upstream seam
  pins).
- Simulator: `CROSSPLAY_AUTOSTART=EENK ./scripts_local/sim-shot.sh ...`.
