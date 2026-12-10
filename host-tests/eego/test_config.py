"""The EEGO Reader A4 env, and every place a release must name it.

Nobody working on CrossPlay owns one (docs/eego.md), so the board is only ever
exercised by its build. That makes the plumbing the thing to pin: an env that
quietly drops a flag, or a release that forgets the image, would ship and
nobody would find out until a stranger's reader did not boot.
"""

import configparser
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
INI = configparser.ConfigParser(interpolation=None, inline_comment_prefixes=(";",))
INI.read(ROOT / "platformio.ini")
SIM = configparser.ConfigParser(interpolation=None, inline_comment_prefixes=(";",))
SIM.read(ROOT / "platformio.sim.ini")


def option(ini, section, key):
    if key not in ini[section]:
        return option(ini, ini[section]["extends"], key)
    return re.sub(
        r"\$\{([^}.]+)\.([^}]+)\}", lambda m: option(ini, m[1], m[2]), ini[section][key]
    )


class EegoConfig(unittest.TestCase):
    def test_board_matches_upstream_and_crossplay_screens(self):
        for env in ("eego_a4", "gh_release_eego_a4"):
            with self.subTest(env=env):
                section = "env:" + env
                flags = option(INI, section, "build_flags").split()
                self.assertEqual(option(INI, section, "board_build.mcu"), "esp32s3")
                self.assertEqual(
                    option(INI, section, "board_upload.flash_size"), "16MB"
                )
                # The N16R8 module: DIO flash, octal PSRAM (upstream's env).
                self.assertEqual(option(INI, section, "board_build.flash_mode"), "dio")
                self.assertEqual(
                    option(INI, section, "board_build.arduino.memory_type"), "dio_opi"
                )
                for flag in (
                    "-DBOARD_HAS_PSRAM",
                    "-DFREEINK_DEVICE_EEGO_A4=1",
                    "-DCROSSPOINT_RENDER_TASK_STACK=16384",
                    "-DEINK_DISPLAY_SINGLE_BUFFER_MODE=1",
                    "-DFREEINK_CAP_USB_MSC=1",
                ):
                    self.assertIn(flag, flags)
                self.assertEqual(
                    sum(f.startswith("-DFREEINK_DEVICE_") for f in flags), 1
                )
                # The SD card is on SPI, not SDMMC: the block-device path is
                # the X4 Pro's and PaperMono's, not this board's.
                self.assertNotIn("-DUSE_BLOCK_DEVICE_INTERFACE=1", flags)
                # Holds boot until a serial host attaches: a reader on a
                # shelf has none.
                self.assertNotIn("-DCROSSPOINT_WAIT_FOR_USB_SERIAL", flags)

    def test_release_reports_crossplay_version_and_excludes_serial_control(self):
        flags = option(INI, "env:gh_release_eego_a4", "build_flags").split()
        versions = [f for f in flags if f.startswith("-DCROSSPOINT_VERSION=")]
        self.assertEqual(len(versions), 1)
        self.assertEqual(
            versions[0].split("=", 1)[1].replace(chr(92), "").strip('"'),
            INI["crossplay"]["version"],
        )
        self.assertNotIn("-DCROSSPOINT_DEV_SERIAL_BRIDGE=1", flags)
        self.assertIn(
            "-DCROSSPOINT_DEV_SERIAL_BRIDGE=1",
            option(INI, "env:eego_a4", "build_flags").split(),
        )

    def test_update_asset_is_the_suffixed_name(self):
        tag = (ROOT / "src/network/FirmwareBoardTag.h").read_text()
        self.assertRegex(
            tag, r'FREEINK_DEVICE_EEGO_A4\n#define CROSSPOINT_BOARD_NAME "eego_a4"'
        )
        self.assertIn(
            '#define CROSSPOINT_RELEASE_ASSET "firmware-" CROSSPOINT_BOARD_NAME ".bin"',
            tag,
        )

    def test_release_is_built_and_published(self):
        ci = (ROOT / ".github/workflows/crossplay-ci.yml").read_text()
        self.assertRegex(ci, r"pio run[^\n]*-e gh_release_eego_a4(?: |$)")
        self.assertIn("--build-dir .pio/build/gh_release_eego_a4", ci)
        gate = (ROOT / "scripts_local/check.sh").read_text()
        self.assertRegex(gate, r'BUILD_ENVS="simulator_x4_pro x4pro[^"]* eego_a4 ')
        self.assertRegex(gate, r'BUILD_ENVS="[^"]*gh_release_eego_a4')
        self.assertRegex(gate, r"for _env in [^\n]*gh_release_eego_a4")
        ship = (ROOT / "scripts_local/ship.sh").read_text()
        self.assertRegex(ship, r"for env_name in [^\n]*gh_release_eego_a4")
        self.assertIn("$DIST/firmware-eego_a4.bin", ship)
        self.assertIn("$DIST/crossplay-$TAG-eego_a4-full.bin", ship)
        self.assertIn("$DIST/crossplay-$TAG-eego_a4.elf", ship)
        # The merged image is checked for its three magic numbers, and the
        # update image for the version the tag names.
        self.assertRegex(ship, r"for full in [^\n]*eego_a4-full\.bin")
        self.assertRegex(ship, r"for _img in [^\n]*firmware-eego_a4\.bin")

    def test_installer_and_download_servers_offer_it(self):
        for file in ("site/api/firmware.js", "site/serve.py"):
            with self.subTest(file=file):
                self.assertIn(
                    "crossplay-{tag}-eego_a4-full.bin", (ROOT / file).read_text()
                )
        html = (ROOT / "site/index.html").read_text()
        self.assertIn('value="eego_a4"', html)
        # Untested on hardware, and the page has to say so where people choose.
        self.assertRegex(html, r'value="eego_a4">[^<]*experimental')
        self.assertIn("eego_a4:", (ROOT / "site/assets/install.js").read_text())
        self.assertIn('"eego_a4"', (ROOT / "site/api/report.js").read_text())

    def test_simulator_profile_is_the_eego(self):
        flags = option(SIM, "env:simulator_eego_a4", "build_flags").split()
        for flag in (
            "-DSIMULATOR_DEVICE_EEGO_A4",
            "-UFREEINK_DEVICE_X4",
            "-DFREEINK_DEVICE_EEGO_A4=1",
            "-DBOARD_HAS_PSRAM",
        ):
            self.assertIn(flag, flags)

    def test_toybox_panel_size_is_every_shipped_board_s_panel(self):
        # The games derive their compile-time ladders from toybox::kPanelLong
        # and kPanelShort, not from the board profile, so the two could drift
        # without a build noticing. Every board that ships has to be the pair
        # ToyboxMetrics.h gives it.
        metrics = (ROOT / "src/apps_local/ui/ToyboxMetrics.h").read_text()
        eego, other = re.search(
            r"#if FREEINK_DEVICE_EEGO_A4\s*(.*?)#else\s*(.*?)#endif", metrics, re.S
        ).groups()

        def pair(block):
            return (
                int(re.search(r"kPanelLong = (\d+);", block)[1]),
                int(re.search(r"kPanelShort = (\d+);", block)[1]),
            )

        boards = (
            ROOT / "freeink-sdk/libs/hardware/BoardConfig/include/BoardConfig.h"
        ).read_text()
        shipped = {
            "XTEINK_X4_PRO": pair(other),
            "STICKY": pair(other),
            "PAPER_MONO": pair(other),
            "PICCO": pair(other),
            "EEGO_A4": pair(eego),
        }
        for name, expected in shipped.items():
            with self.subTest(board=name):
                body = boards.split("constexpr BoardProfile " + name + " = {", 1)[1].split("constexpr BoardProfile", 1)[0]
                long_side, short_side = map(
                    int, re.findall(r"^\s+(\d{3}),", body, re.M)[:2]
                )
                self.assertEqual((long_side, short_side), expected)


if __name__ == "__main__":
    unittest.main()
