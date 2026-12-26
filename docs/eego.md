# EEGO Reader A4 and A4 Lite

**Experimental.** Nobody working on CrossPlay owns one, so no CrossPlay image
has run on a real unit. Everything below is read from the pinned FreeInk SDK's
support for the board (`freeink-sdk/docs/eego-a4-support.md`), from CrossPoint's
own `eego_a4` environment, and from this fork's simulator. The SDK's own status
line for the board is "implemented; hardware validation remains incomplete", and
that is true of CrossPlay on it too. Asked for in GitHub #360; card #829.

Both models use the `eego_a4` firmware. The A4 has a frontlight and the A4 Lite
does not; `FrontlightManager` probes the LM3630A at start and the light settings
hide when it does not answer.

The reader's own firmware is itself a CrossPoint fork (the SDK doc traces its
lineage), so a CrossPlay install replaces one CrossPoint descendant with
another. It does not keep the maker's cloud push or WeChat pairing.

## Hardware

From the SDK's board profile:

- ESP32-S3 N16R8: 16 MB DIO flash, 8 MB octal PSRAM.
- UC8279C e-paper panel, 768x552 native, **552x768 in portrait**. Every other
  CrossPlay device is 480x800, so this is the one board where the apps lay out
  at a different size: 72 pixels wider and 32 pixels shorter.
- Bezel insets (top, right, bottom, left) 24/8/16/8 in portrait, per the SDK
  profile. Not measured on a unit by anyone here; the desktop simulator's own
  copy of the profile still says 24/24/8/24.
- GSLX680 touch, with a Home key drawn on the glass below the panel.
- Up, Down and Power keys. Like the X4 Pro there is no Back, Confirm, Left or
  Right button: Back is the edge swipe, as everywhere else in CrossPlay.
- SD card on its own SPI bus, not SDMMC, so the block-device interface the X4
  Pro and PaperMono build with is left out.
- PCF8563 RTC, CW2015 battery gauge on some units, GPIO4 power latch.

## Build and install

From an isolated worktree, `./scripts_local/check.sh` builds `eego_a4` beside
the other boards, and `check.sh --committed` builds `gh_release_eego_a4`, the
image that ships. `CROSSPOINT_SIM_ENV=simulator_eego_a4 ./scripts_local/sim-shot.sh`
photographs it at its own size.

Release assets:

| File                                   | Use                                    |
| -------------------------------------- | -------------------------------------- |
| `crossplay-<version>-eego_a4-full.bin` | First install over USB at offset `0x0` |
| `firmware-eego_a4.bin`                 | Wi-Fi or SD firmware update            |
| `crossplay-<version>-eego_a4.elf`      | Symbolizing a crash from that release  |

The full image carries this fork's partition table, like the X4 Pro's and the
PaperMono's; there is no vendor recovery partition to keep, unlike the BOOX
Picco. The browser installer on the site offers it, marked experimental.

**Back up the reader's own firmware before the first install.** It is the only
way back to the maker's software, and nobody here can give you a copy:

```bash
esptool.py --chip esp32s3 --baud 921600 read_flash 0x0 0x1000000 eego-a4-stock.bin
```

Then install:

```bash
esptool.py --chip esp32s3 --baud 921600 write_flash 0x0 crossplay-<version>-eego_a4-full.bin
```

To go back, write `eego-a4-stock.bin` the same way at `0x0`.

The firmware carries the `eego_a4` board tag, so both on-device updaters refuse
an image built for any other board, and the other boards refuse this one.

## What the simulator showed

Every shelf item was opened on the simulator's EEGO profile and photographed,
its menu and the first screen of play, beside the same shots from the X4 Pro
profile. Most of the games already laid out from the screen's size. Eight drew
past the panel, under their own controls or cut their own words at 552x768,
and now take their size from `toybox::kPanelLong` / `kPanelShort`:

| Game         | What went wrong at 552x768                   | What gives on the EEGO             |
| ------------ | -------------------------------------------- | ---------------------------------- |
| Connections  | The menu rose into the LAST 16 DAYS caption  | Up to 20px of air, then grid cells |
| Hearts       | Its landscape menu was laid out 800 wide     | Nothing; it reads the panel now    |
| Knucklebones | The ladder overran the status capsule        | Cells 73 to 68px                   |
| Sudoku       | The keypad overlapped the board              | Keys 69 to 59px; cells keep 50     |
| Yahtzee      | TOTAL sat under ROLL                         | Lines 36 to 33px; boxes keep 24    |
| Battleship   | The fleet roster was squeezed under the grid | The grid gives the roster its band |
| Go           | The YOU band ran into PASS                   | Board 448 to 416px, pitch derived  |
| Hex          | TOP TO BOTTOM was cut short                  | Seat cards keep their width        |

Each of those numbers is solved from the panel rather than typed. The four
that were compile-time ladders (Knucklebones, Sudoku, Yahtzee, Go) carry a
`static_assert` that the 800px boards keep exactly the value Mario passed; the
other four are computed when the screen is drawn and change nothing at
480x800. The X4 Pro shots before and after were compared pixel by pixel: every
menu identical, and every play screen identical except where the game deals,
rolls or places at random.

What the simulator does not settle:

- **The top bezel.** Most header titles' ink starts at row 22 or 23 (Study's
  at 20), and the SDK says the top 24 rows sit under the glass, so the top few
  rows of each title may be hidden. If a first owner sees clipped titles, the band needs a
  smaller cut on this board.
- **Touch.** Scripted taps in two games (Hearts, Insider) did not land where
  they were aimed in the simulator. That is the
  simulator's input path, not the panel, but touch alignment is item 2 below
  for a reason.

## The screen's own voltage

These panels do not all want the same drive voltage, and the wrong one shows as
ghosting or as blacks that fade while the screen sits still. The reader measures
its own: put it to sleep while it is on a USB cable and it takes about 9 seconds
longer, under the sleep popup. After three of those it uses the middle reading;
until then it uses the stock value.

Blacks can also fade from being driven too often. A small change on screen, such
as a letter or a game move, leaves the pixels that are already black alone, and
every tenth one in a row drives them again. A new screen, a repaint of the same
screen and a page turn always drive them.

## Hardware verification

What a first owner should check, in order, before trusting it with books:

1. It boots without a serial monitor attached, and the SD card mounts.
2. Touch lands where you tap, at all four corners and near the edges.
3. The Home key on the glass goes Home; Up and Down move through lists; Power
   sleeps and wakes.
4. Open Games and Apps, play a game, leave with the edge swipe, open a book.
5. On the A4, the frontlight turns on and changes brightness; on the A4 Lite the
   light settings are absent.
6. Sleep from a book and from a game; wake with Power; progress is kept.
7. **Settings > Check for updates** finds the next release over Wi-Fi.

A screenshot proves what was drawn, not that it reached the glass: ghosting,
grey levels and touch alignment need the device.
