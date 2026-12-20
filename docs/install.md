# Installing CrossPlay

The README covers the one-click browser install, which is what almost
everybody wants. This file is the rest: installing by hand, updating a device
you already flashed, and reflashing with no cable at all.

Everything here is for the **Xteink X4 Pro**, **Seeed reTerminal Sticky**,
**M5Stack PaperMono / PaperMono-Lite** and, where it says so, the **BOOX Picco**
and the **EEGO Reader A4 / A4 Lite**.
All are ESP32-S3. The plain X4 and the X3 are
ESP32-C3, these binaries are not for them, and flashing one there is a
cross-chip flash. Install [CrossPoint](https://crosspointreader.com/) on those
instead: it is excellent, and it is what this is built on.

Between the supported S3 devices the firmware protects you. Every image carries its
board name and both updaters refuse an image built for the other board.

You do not need to have installed CrossPoint first.

## By hand, over USB

1. Download your device's full image from the
   [releases page](https://github.com/ma-r-s/crossplay/releases):
   `crossplay-<version>-x4pro-full.bin` for the X4 Pro,
   `crossplay-<version>-sticky-full.bin` for the Sticky, or
   `crossplay-<version>-papermono-full.bin` for PaperMono / Lite. Each is the whole
   firmware: second-stage bootloader at `0x0`, partition table at `0x8000`,
   application at `0x10000`, in one file.
2. Plug the device into a computer over USB.
3. Install [esptool](https://github.com/espressif/esptool) if you have not
   (`pip install esptool`, same on Windows, macOS and Linux) and run the line
   for your device:

   ```bash
   esptool.py --chip esp32s3 --baud 921600 write_flash 0x0 crossplay-<version>-x4pro-full.bin
   ```

   ```bash
   esptool.py --chip esp32s3 --baud 921600 write_flash 0x0 crossplay-<version>-sticky-full.bin
   ```

For PaperMono / Lite, use:

```bash
esptool.py --chip esp32s3 --baud 921600 write_flash 0x0 crossplay-<version>-papermono-full.bin
```

To enter its download mode, hold the power button for about two seconds until
the red LED flashes, then release it. If it does not restart after flashing, double-click the power button to turn
it off, then press it once to start. PaperMono and Lite use the same image; the Lite omits NFC and LoRa,
which CrossPlay does not use. See [PaperMono support](papermono.md) for build and
hardware verification details.

### EEGO Reader A4 / A4 Lite

Experimental, and untested on hardware by anyone working on CrossPlay; see
[EEGO Reader A4 support](eego.md). Back up the reader's own firmware once and
keep the file, since it is the only way back to the maker's software:

```bash
esptool.py --chip esp32s3 --baud 921600 read_flash 0x0 0x1000000 eego-a4-stock.bin
esptool.py --chip esp32s3 --baud 921600 write_flash 0x0 crossplay-<version>-eego_a4-full.bin
```

Both models take the same image. After that it updates like the X4 Pro, from
`firmware-eego_a4.bin`, as in [Updating an install you already have](#updating-an-install-you-already-have).

### BOOX Picco

Experimental, and untested on hardware by anyone working on CrossPlay; see
[BOOX Picco support](picco.md) for what is and is not known.

The Picco keeps its maker's bootloader, partition table, NVS and `safeboot`
recovery partition, so nothing above applies to it: there is no full image and
no write at `0x0`. Its file in each release is `firmware-picco.bin`, and it goes
at `0xE0000`, the one app slot, and nowhere else. Read the whole flash first and
keep the file; it is the only copy of the vendor's partitions you will have:

```bash
esptool.py --chip esp32s3 read_flash 0 0x1000000 picco-stock.bin
```

Two ways to write the slot:

- **[CrossPoint's web flasher](https://crosspointreader.com/)**: choose BOOX
  Picco, then Custom .bin, and give it `firmware-picco.bin`. Its BOOX Picco
  install reads the device's partition table and writes only the app partition
  the bootloader boots, no bootloader, table, otadata or NVS (`flashAppOnly` in
  its source, crosspoint-tools `flasher.js`).
- **esptool**: turn the device off, then hold **Power** and **Volume Up**
  together while connecting USB, for about ten seconds, to enter the ROM
  bootloader. Then:

  ```bash
  esptool.py --chip esp32s3 --baud 921600 write_flash 0xE0000 firmware-picco.bin
  ```

From a source checkout, `pio run -e gh_release_picco -t upload` makes the same
write. It refuses to run if any other offset would be written, and refuses
`-t erase`, `erase_upload`, `uploadfs`, `uploadfsota` and `pio debug`, which
would write outside the slot. It also deletes the build's
`firmware.factory.bin`, which for this board is 0xFF up to `0xE0000` and then
the app: written at `0x0` it would erase the vendor's boot region.

The sections below do not apply. A Picco has one app slot, so Check for updates
and the SD-card update are not offered on it, Developer Mode's Wi-Fi flash
refuses it, and every update is this same write over USB. The browser installer
and `scripts_local/usb-flash.sh` read the device's partition table and refuse a
Picco rather than lay this fork's table over the vendor's. The way back to
stock is the backup above, written whole at `0x0`.

If a flash goes wrong, [fix-bricked-xteink.md](fix-bricked-xteink.md) is the
way back.

## Updating an install you already have

The release also carries application-only images: `firmware.bin` for X4 Pro,
`firmware-sticky.bin` for Sticky, and `firmware-papermono.bin` for PaperMono / Lite.
Use the file for your device. Updating needs no cable: **Settings > Check for updates** fetches it over Wi-Fi, or you can copy
it onto the SD card and choose it from the same screen. The updater matches
that exact filename, so do not rename it.

`-full.bin` is for the USB install only. Do not hand it to the on-device
updater: that would be writing a bootloader into a slot meant for the
application.

**Do not follow the install steps on the v1.0.0 or v1.0.1 release pages.** Those
two releases published the application image alone and told you to write it to
`0x0`, which on an ESP32-S3 is where the second-stage bootloader lives. Every
release since publishes a `-full.bin`, and the steps above are the current ones.

**A device first installed before v1.5.3 has smaller firmware slots, and may
refuse the update.** The partition table is written by a USB flash and never by
an update over the air, so those devices keep 6.25MB slots for life while newer
installs get 7.94MB. Whether a given release still fits the smaller slot
changes release to release, and [open-items.md](open-items.md) carries the
current measurement rather than this file. When it does not fit, the device
says so and stops before erasing anything. The remedy is one USB flash using
the steps above, which rewrites the table and moves the device to the larger
slots permanently.

## A USB-locked X4 Pro

Some X4 Pros sold through third-party stores (AliExpress among them) ship
with USB flashing locked. The browser installer and `esptool` cannot reach
one: the serial device picker never shows it. Units bought from xteink.com
are not locked.

The route that works, reported by a user on
[issue #206](https://github.com/ma-r-s/crossplay/issues/206) (2026-09-23):

1. Install stock CrossPoint with the
   [Xteink Unlocker](https://crosspointreader.com/unlocker), which delivers
   it through the device's own update mechanism over Wi-Fi. Use CrossPoint's
   stable release.
2. Download CrossPlay's **`firmware.bin`** from the
   [releases page](https://github.com/ma-r-s/crossplay/releases). The
   app-only file, exactly that name: not the `-full.bin`, not the `.elf`.
3. Copy it to the root of the SD card, then on the device:
   **Settings > System > SD Card Firmware Update**, and pick it.

From then on **Settings > Check for updates** works over Wi-Fi like on any
other unit, and the same SD Card Firmware Update screen takes CrossPoint's
own `firmware.bin` if you ever want to go back.

What the updater's refusals mean, on CrossPoint and on CrossPlay alike:

- **Invalid firmware file**: the file is not an application image. The
  `.elf` from the releases page, a download that stopped early, or a file
  that was renamed from something else. Download `firmware.bin` again.
- **Firmware is for a different device**: the Sticky's `firmware-sticky.bin`
  on an X4 Pro, or the other way round.
- **Firmware too large for partition**: the device's partition table has
  smaller application slots than the image needs (CrossPlay's `firmware.bin`
  passed 6.25MB at v1.12.51). A USB flash would rewrite the table, and on a
  USB-locked unit that is the one thing nobody can do, so that release does
  not fit that device.

Read CrossPoint's own warning before you start: the unlock tool officially
supports only CrossPoint and CrossInk, and a USB-locked device has no way
back except over the air or from the card. CrossPlay keeps both doors open
(the update check and the SD updater are CrossPoint's), but a firmware that
loses them would be the end of the road on that unit.

## Reflashing without a cable

**Settings > System > Developer Mode** turns any device into one you can flash
over Wi-Fi, including a device that has only ever run shipped releases: it is a
setting, not a build flag. Pair once with the six-digit code the screen shows,
then every flash after that is one command.

```bash
./scripts_local/wifi-flash.sh --pair 123456
./scripts_local/wifi-flash.sh
./scripts_local/wifi-flash.sh --disable
```

It is off until you turn it on, it says on the panel that the device will not
sleep while it is on, and `--disable` closes it again. It also serves the last
panic, its backtrace and the log lines from before the reset at
`GET /api/dev/crash`, which otherwise needs a cable to read. A device in a
multiplayer match is off Wi-Fi and cannot be flashed.

[developer-mode.md](developer-mode.md) has the rest, including what protects
it.

## What a flash does not touch

Flashing replaces the firmware, not the SD card. Your library, your reading
positions and your fonts are files on that card and are left alone. Installing
stock CrossPoint over the top puts the device back where it was, which makes
this cheap to try.
