"""Bring the CrossPoint simulator up to this branch.

The simulator library (crosspoint-reader/crosspoint-simulator) tracks
CrossPoint's `develop`, which lags this fork's device HAL. main.cpp and lib/hal
use methods and symbols the fetched simulator does not have yet, and header
stubs in sim-stubs/ cannot supply them: a library's own include path wins over
the project's -I, so the simulator's own HalStorage.h / Arduino.h / BoardConfig.h
always shadow ours. Patching the fetched copy is the only thing that works, so
this runs as a `pre:` hook on every simulator build.

Deliberately NOT sent upstream as a PR. Mario wants to see how CrossPoint solves
the same problem and compare, and a merged PR would make their answer ours.

WRITING A PATCH

Every edit is idempotent (keyed on `marker`, a symbol the insertion leaves
behind for good -- never on the replacement text; see patch()). Two rules keep
a patch robust across a re-fetch:

  * Anchor on text the PRISTINE simulator package already contains, never on a
    line another patch inserts later in the same file. A warm tree hides the
    difference -- the other patch already ran -- and a fresh tree does not: the
    anchor is missing, the patch silently no-ops, and the build breaks 30s later
    as an undefined symbol in a file the patch never touched.
  * Keep the anchor inside the replacement, so the order patches run in cannot
    matter.

WHEN A PATCH STOPS APPLYING

A patch whose anchor is gone is NEVER harmless: either the simulator caught up
and the patch is dead (delete it), or its anchor drifted and the build is about
to break somewhere unrelated. So a non-applying patch is collected and FAILS the
build at the end (require_all_applied), loudly and by name -- not a one-line
warning mid-scroll, which is how three dead patches taught everyone to ignore
the line a real one needed (card #140). "Already applied" (the marker is present)
is silent and fine; only a missing anchor or a missing file is the failure.
"""

import pathlib

try:
    Import("env")  # noqa: F821  (SCons injects this)
except NameError:
    # Imported outside a SCons build -- host-tests/simcatchup drives patch() and
    # require_all_applied() against a fixture. The build wiring below is skipped.
    env = None

# Patches whose anchor (or file) was not found this run. Collected rather than
# only printed, so require_all_applied() can fail the build with the whole list
# at once instead of one easily-missed line each.
_UNAPPLIED = []


def patch(path, anchor, replacement, what, marker=None):
    """Insert `replacement` in place of `anchor`, once.

    `marker` is how "already applied" is decided, and it needs to be something
    the insertion leaves behind for good -- a symbol name, not the replacement
    text. Keying on the replacement looks equivalent and is not: two patches
    sharing an anchor each stop matching once the other inserts itself in the
    middle, so both re-apply on every build and the file collects duplicate
    declarations until it will not compile. Editing a patch has the same
    effect on a tree already patched by the old version.
    """
    if not path.exists():
        _UNAPPLIED.append((what, f"{path.name} is not in the simulator package"))
        print(f"[sim-catchup] !! DID NOT APPLY '{what}': {path.name} is missing")
        return
    text = path.read_text()
    if (marker or replacement) in text:
        return  # already applied
    if anchor not in text:
        # Upstream changed shape: they fixed it (the patch is dead -- delete it),
        # or the anchor drifted (the build is about to break unrelated). Either
        # way this is collected and fails the build in require_all_applied(),
        # rather than scrolling past as one more warning.
        _UNAPPLIED.append((what, f"anchor not found in {path.name}"))
        print(
            f"[sim-catchup] !! DID NOT APPLY '{what}': anchor not found in {path.name}"
        )
        return
    path.write_text(text.replace(anchor, replacement, 1))
    print(f"[sim-catchup] applied: {what}")


def require_all_applied():
    """Fail the build when any patch did not apply.

    A non-applying patch is never harmless (see the module docstring), and the
    whole point of card #140 is that a real one must not read like the dead ones
    that scrolled past for weeks. So this is a hard, named failure at the end of
    the run -- the one moment the whole list is known -- not a per-patch warning.
    Raising SystemExit is how the parity check below already fails a build.
    """
    if not _UNAPPLIED:
        return
    lines = [
        "",
        "[sim-catchup] BUILD STOPPED: %d patch(es) did not apply." % len(_UNAPPLIED),
        "",
        "  Each is either landed upstream (delete the patch() call) or its anchor",
        "  drifted (the build is about to break in an unrelated file). Neither is",
        "  safe to ignore -- that is exactly the silence this failure replaces.",
        "",
    ]
    for what, why in _UNAPPLIED:
        lines.append(f"    - {what}: {why}")
    lines.append("")
    raise SystemExit("\n".join(lines))


def main(env):
    src = (
        pathlib.Path(env.subst("$PROJECT_LIBDEPS_DIR"))
        / env.subst("$PIOENV")
        / "simulator"
        / "src"
    )

    # HalStorage has no way to add to an existing file: openFileForWrite carries
    # O_TRUNC on both the device and here. lib/hal gained openFileForAppend for the
    # xkcd pack, which grows by a few records when the device fetches the comics
    # published since the pack was built -- the alternative was rewriting a 90MB
    # file to add 30KB. The simulator ships its own HalStorage, and a library's own
    # headers shadow ours, so it needs the same method.
    # lib/hal gained freeBytes so an app can refuse a large write instead of
    # discovering the card was full halfway through it. The simulator ships its own
    # HalStorage and a library's own headers shadow ours, so without this the
    # method exists on the device and NOT in the simulator -- and the build stays
    # green until some app actually calls it, at which point the error names a file
    # that app never touched. Trivia was the first caller and found exactly that.
    #
    # The implementation is real rather than a stub. The simulator's card is a host
    # directory, so statvfs is the honest answer, and its failure is a genuine
    # "could not answer" -- which means the Unknown branch, the one carrying the
    # whole safety argument, can actually be exercised here. A stub returning true
    # would make that branch permanently untestable.
    patch(
        src / "HalStorage.h",
        "  bool removeDir(const char *path);",
        "  bool freeBytes(uint64_t &out);\n  bool removeDir(const char *path);",
        "HalStorage::freeBytes (header)",
        marker="freeBytes",
    )

    # The 2026-09-04 upstream sync brought USB Drive (mass storage) in: lib/hal
    # gained prepareForDeepSleep(), beginUsbDrive(), disconnectUsbDriveHost(),
    # endUsbDrive() and usbDriveState(), plus the UsbDriveState enum they answer
    # with. The simulator ships its own HalStorage that shadows lib/hal, so it
    # needs all six or the build stops dead -- which is exactly what happened.
    #
    # These ARE stubs, unlike freeBytes above, and deliberately so: there is no
    # USB host attached to a host-side simulator, so the honest answer is
    # Unsupported. That is a real state the enum already carries and the UI
    # already has to handle, not a pretend success. beginUsbDrive() returning
    # false means "this board cannot", which is the truth here.
    # Simulator dep drift, 2026-09-04: upstream crosspoint changed
    # HalGPIO::verifyPowerButtonWakeup() to take no arguments (it reads the settings
    # itself now), and main.cpp calls it that way. The published simulator package
    # still declares the older two-argument form, so the sim build fails on a call
    # that is correct for lib/hal. Bring the simulator's copy to the current
    # signature; its body was already a constant true, because the host wake path is
    # synthetic and there is no button to hold.
    patch(
        src / "HalGPIO.h",
        "  bool verifyPowerButtonWakeup(uint16_t requiredDurationMs,\n"
        "                               bool shortPressAllowed);",
        "  bool verifyPowerButtonWakeup();",
        "HalGPIO::verifyPowerButtonWakeup (drop the removed arguments)",
        marker="verifyPowerButtonWakeup();",
    )

    patch(
        src / "HalGPIO.cpp",
        "bool HalGPIO::verifyPowerButtonWakeup(uint16_t /*requiredDurationMs*/,\n"
        "                                      bool /*shortPressAllowed*/) {",
        "bool HalGPIO::verifyPowerButtonWakeup() {",
        "HalGPIO::verifyPowerButtonWakeup impl (drop the removed arguments)",
        marker="verifyPowerButtonWakeup() {",
    )

    # Upstream's X4 Classic support (2026-09-04 sync) calls BoardConfig::isX4Classic()
    # from the reader. The simulator ships its own BoardConfig.h that shadows the
    # SDK's, and its Board enum has no XteinkX4Classic at all -- the simulator is an
    # X4 Pro. So the honest answer here is a constant false, not a board test: there
    # is no X4 Classic to be.
    patch(
        src / "BoardConfig.h",
        "inline bool hasTouch()",
        "inline bool isX4Classic() { return false; }  // no X4 Classic profile in the simulator\n"
        "inline bool hasTouch()",
        "BoardConfig::isX4Classic (simulator has no such board)",
        marker="isX4Classic",
    )

    patch(
        src / "HalStorage.h",
        "class HalFile;",
        "class HalFile;\n"
        "\n"
        "enum class UsbDriveState : uint8_t {\n"
        "  Unsupported,\n"
        "  WaitingForHost,\n"
        "  Connected,\n"
        "  Ejected,\n"
        "  Disconnected,\n"
        "  IoError,\n"
        "};",
        "UsbDriveState enum (header)",
        marker="enum class UsbDriveState",
    )

    patch(
        src / "HalStorage.h",
        "  bool removeDir(const char *path);",
        "  void prepareForDeepSleep();\n"
        "  bool beginUsbDrive();\n"
        "  bool disconnectUsbDriveHost();\n"
        "  void endUsbDrive();\n"
        "  UsbDriveState usbDriveState() const;\n"
        "  bool removeDir(const char *path);",
        "HalStorage USB Drive + deep sleep (header)",
        marker="usbDriveState",
    )

    patch(
        src / "HalStorage.cpp",
        "bool HalStorage::begin() {",
        "void HalStorage::prepareForDeepSleep() {}\n"
        "bool HalStorage::beginUsbDrive() { return false; }\n"
        "bool HalStorage::disconnectUsbDriveHost() { return false; }\n"
        "void HalStorage::endUsbDrive() {}\n"
        "UsbDriveState HalStorage::usbDriveState() const {\n"
        "  return UsbDriveState::Unsupported;\n"
        "}\n"
        "\n"
        "bool HalStorage::begin() {",
        "HalStorage USB Drive + deep sleep (impl)",
        marker="HalStorage::usbDriveState",
    )

    # Upstream's new Library index asks every book for a modification time, to
    # skip re-reading one whose bytes have not changed
    # (lib/LibraryIndex/LibraryBuilder.cpp). The simulator's HalFile has no such
    # method.
    #
    # Real, not a stub, and the same reasoning as freeBytes above: the
    # simulator's card is a host directory, so fstat is the honest answer and
    # the index's skip path actually gets exercised here.
    #
    # The ENCODINGS DIFFER AND THAT IS FINE, which is worth saying out loud
    # because it looks like a bug. The device packs a FAT date and time into one
    # uint32 (HalStorage.cpp: date << 16 | time); this returns epoch seconds.
    # Nothing decodes the value: LibraryBuilder only compares it for equality
    # against the one it stored last time, and treats 0 as "unknown" and
    # re-reads. The contract is "stable while the file is unchanged, different
    # after a write, non-zero when known", and both satisfy it.
    patch(
        src / "HalStorage.h",
        "  uint64_t fileSize64();",
        "  uint64_t fileSize64();\n  uint32_t modificationTime();",
        "HalFile::modificationTime (header)",
        marker="modificationTime",
    )

    patch(
        src / "HalStorage.cpp",
        "uint64_t HalFile::fileSize64() { return size(); }",
        "uint64_t HalFile::fileSize64() { return size(); }\n"
        "uint32_t HalFile::modificationTime() {\n"
        "  if (!impl || impl->fd < 0)\n"
        "    return 0;\n"
        "  struct stat st;\n"
        "  if (fstat(impl->fd, &st) != 0)\n"
        "    return 0;\n"
        "  return static_cast<uint32_t>(st.st_mtime);\n"
        "}",
        "HalFile::modificationTime (impl)",
        marker="HalFile::modificationTime",
    )

    # CrossPoint 1.6.5 replaced the raw UTC-offset setting with real timezones,
    # and src/util/Timezones.cpp pushes the chosen POSIX rule into the clock
    # through HalClock::setTimezone(). The simulator's HalClock predates that
    # and still takes an explicit utcOffsetQuarterHoursBiased in its formatters.
    #
    # The body is the device's, minus one line. On device, setTimezone() also
    # clears _lastPollMs so local time is re-derived under the new rule on the
    # next read; the simulator's HalClock has no such cache and its formatters
    # are handed an offset per call, so there is nothing to invalidate. What
    # DOES carry over is setenv+tzset: the simulator runs against a real libc,
    # so the process TZ it sets is the same mechanism the device uses, and
    # anything reading localtime() here behaves as it does on hardware.
    patch(
        src / "HalClock.h",
        "#include <cstddef>\n#include <cstdint>",
        "#include <cstddef>\n#include <cstdint>\n#include <cstdlib>\n#include <ctime>",
        "HalClock.h cstdlib/ctime for setTimezone",
        marker="#include <ctime>",
    )

    patch(
        src / "HalClock.h",
        "  bool syncFromNTP();",
        "  void setTimezone(const char *posixTz) {\n"
        '    ::setenv("TZ", posixTz && posixTz[0] != \'\\0\' ? posixTz : "UTC0", 1);\n'
        "    ::tzset();\n"
        "  }\n"
        "  bool syncFromNTP();",
        "HalClock::setTimezone",
        marker="setTimezone",
    )

    # ...and three ESP.* accessors the simulator's ESPMock does not have.
    # ESPMock carries the heap family (getFreeHeap and friends) and nothing
    # about the chip, because until this screen existed nothing sim-compiled
    # asked. Every OTHER ESP.* the firmware names -- getEfuseMac, getPsramSize,
    # getFreePsram -- sits behind `#if defined(ARDUINO_ARCH_ESP32) &&
    # !defined(SIMULATOR)` and never reaches this build, which is why ESPMock
    # has gone without them for so long.
    #
    # The values describe the device the simulator stands in for, not the Mac
    # running it: ESP32-S3 and the 16MB flash every fork env declares
    # (board_build.flash_size in platformio.ini). That is the same convention
    # BoardProfile already follows here -- the simulator reports the simulated
    # board's panel, controller and name, not the host's. Reporting the host's
    # actual CPU would make the About screen a different screen in the
    # simulator than on hardware, which is the opposite of what it is for.
    patch(
        src / "Arduino.h",
        "  void restart() {}",
        "  void restart() {}\n"
        '  const char *getChipModel() { return "ESP32-S3"; }\n'
        "  uint8_t getChipRevision() { return 0; }\n"
        "  uint32_t getFlashChipSize() { return 16u * 1024u * 1024u; }",
        "ESPMock chip/flash accessors",
        marker="getChipModel",
    )

    # The same About screen reads three BoardProfile members the simulator's
    # copy of the struct does not have -- displayWidth, displayHeight and
    # touch.controller -- and names all six values of a TouchController enum the
    # simulator does not declare at all.
    #
    # The three members are APPENDED, after viewableInsets: every profile in the
    # package is aggregate-initialised positionally, so a member added anywhere
    # but the end silently shifts the values of the ones after it, and adding
    # them with defaults keeps all nine existing initialisers compiling
    # untouched.
    #
    # 800x480 mirrors the SDK's XTEINK_X4_PRO profile, and is right for every
    # board this package carries -- they are all the same panel size. It is a
    # literal only because BoardConfig.h here includes <cstdint> and nothing
    # else, deliberately, so HalDisplay::DISPLAY_WIDTH cannot be referenced from
    # it without giving the native build the display dependency the package
    # author kept out.
    #
    # touch.controller defaults to None, which is the truthful answer for a host
    # process: the simulator has no touch CHIP, and its taps are synthetic. The
    # About screen therefore reads "No" for Touch in the simulator while touch
    # input still works, and that is the honest reading rather than a hardware
    # fact invented for a debug screen.
    patch(
        src / "BoardConfig.h",
        "struct ViewableInsets {",
        "enum class TouchController : uint8_t { None, Chsc6x, Gt911, Ft5x06, Ft6336u, Gslx680 };\n"
        "\n"
        "struct TouchConfig {\n"
        "  TouchController controller = TouchController::None;\n"
        "};\n"
        "\n"
        "struct ViewableInsets {",
        "BoardConfig::TouchController + TouchConfig",
        marker="enum class TouchController",
    )

    patch(
        src / "BoardConfig.h",
        "  ViewableInsets viewableInsets = {};\n};",
        "  ViewableInsets viewableInsets = {};\n"
        "  uint16_t displayWidth = 800;\n"
        "  uint16_t displayHeight = 480;\n"
        "  TouchConfig touch = {};\n"
        "};",
        "BoardProfile displayWidth/displayHeight/touch",
        marker="uint16_t displayWidth",
    )

    # Upstream's new About screen names every display controller the SDK knows
    # (src/activities/settings/AboutActivity.cpp switches on all eight). The
    # simulator ships a four-value copy of the enum -- SSD1677, UC8253, UC8279,
    # UC8179 -- so ED2208, LgfxEpd, IT8951 and UC8279C do not exist there and the
    # switch stops the build.
    #
    # Mirrored from the SDK exactly, explicit values included
    # (libs/hardware/BoardConfig/include/BoardConfig.h), rather than appending
    # the four missing names. The simulator's implicit numbering had ALREADY
    # drifted -- its UC8253 is 1 where the SDK's is 2, its UC8279 is 2 where the
    # SDK's is 6 -- so appending would have left that divergence in place and
    # added four more names on top of it. Safe to renumber because every use of
    # this enum, in the simulator package and in src/ and lib/ alike, is by NAME:
    # the one comparison outside the About screen is HalGPIO.cpp's
    # `displayController == DisplayController::UC8279`. Nothing stores or
    # transmits the number.
    patch(
        src / "BoardConfig.h",
        "enum class DisplayController {\n"
        "  SSD1677,\n"
        "  UC8253,\n"
        "  UC8279,\n"
        "  UC8179,\n"
        "};",
        "enum class DisplayController : uint8_t {\n"
        "  SSD1677 = 0,\n"
        "  UC8253 = 2,\n"
        "  ED2208 = 3,\n"
        "  LgfxEpd = 4,\n"
        "  IT8951 = 5,\n"
        "  UC8279 = 6,\n"
        "  UC8179 = 7,\n"
        "  UC8279C = 8\n"
        "};",
        "BoardConfig::DisplayController (the SDK's full list)",
        marker="UC8279C",
    )

    # The same SDK bump added a third grayscale mode. The SDK declares
    # `enum class GrayscaleMode : uint8_t { Overlay, Absolute, Direct }`
    # (libs/display/FreeInkDisplay/include/GrayscaleCapabilities.h), lib/hal
    # aliases it, and upstream's SleepActivity now asks for Direct and falls back
    # to Absolute when the panel cannot do it. The simulator declares its OWN copy
    # of the enum with only the first two values, so the sleep screen stops the
    # build on "no member named 'Direct'".
    #
    # Appended, never inserted: these are uint8_t values an on-disk or on-wire
    # format could carry, and putting Direct anywhere but last would renumber
    # Absolute. It matches the SDK's own order, which is what makes the two
    # enums interchangeable at all.
    patch(
        src / "HalDisplay.h",
        "  enum class GrayscaleMode : uint8_t { Overlay, Absolute };",
        "  enum class GrayscaleMode : uint8_t { Overlay, Absolute, Direct };",
        "HalDisplay::GrayscaleMode::Direct",
        marker="Absolute, Direct",
    )

    # The 2026-09-19 SDK bump added UsbMassStorage::hostSuspended(), and lib/hal
    # exposes it as HalStorage::usbDriveHostSuspended(). It needs its OWN patch
    # rather than a line in the USB Drive block above, because that block is
    # skipped now: the published simulator package ships usbDriveState() itself,
    # so its marker matches and nothing inside it is reached. A method appended
    # to a patch whose marker already matches is a method that never gets added,
    # and the failure is silent until the sim build stops compiling.
    #
    # false is the honest answer, not a stub: a host-side simulator has no USB
    # host attached, so the host is never suspended. Same reasoning as
    # usbDriveState() answering Unsupported.
    patch(
        src / "HalStorage.h",
        "  bool removeDir(const char *path);",
        "  bool usbDriveHostSuspended() const;\n  bool removeDir(const char *path);",
        "HalStorage::usbDriveHostSuspended (header)",
        marker="usbDriveHostSuspended",
    )

    patch(
        src / "HalStorage.cpp",
        "bool HalStorage::begin() {",
        "bool HalStorage::usbDriveHostSuspended() const { return false; }\n"
        "\n"
        "bool HalStorage::begin() {",
        "HalStorage::usbDriveHostSuspended (impl)",
        marker="HalStorage::usbDriveHostSuspended",
    )

    patch(
        src / "HalStorage.cpp",
        "#include <sys/stat.h>",
        "#include <sys/stat.h>\n#include <sys/statvfs.h>",
        "HalStorage::freeBytes (statvfs include)",
        marker="sys/statvfs.h",
    )

    # storageRoot() is the simulator's own (crosspoint_simulator::storageRoot,
    # pulled in by a using-declaration); before 4c78f3ff it was a file-local
    # configuredStorageRoot().
    patch(
        src / "HalStorage.cpp",
        "bool HalStorage::begin() {",
        "bool HalStorage::freeBytes(uint64_t &out) {\n"
        "  struct statvfs st {};\n"
        "  if (statvfs(storageRoot().c_str(), &st) != 0) return false;\n"
        "  out = static_cast<uint64_t>(st.f_bavail) *\n"
        "        static_cast<uint64_t>(st.f_frsize);\n"
        "  return true;\n"
        "}\n"
        "\n"
        "bool HalStorage::begin() {",
        "HalStorage::freeBytes (impl)",
        marker="HalStorage::freeBytes",
    )

    patch(
        src / "HalStorage.h",
        "  bool removeDir(const char *path);",
        "  bool openFileForAppend(const char *moduleName, const char *path,\n"
        "                         HalFile &file);\n"
        "  bool removeDir(const char *path);",
        "HalStorage::openFileForAppend (header)",
        marker="openFileForAppend",
    )

    patch(
        src / "HalStorage.h",
        "  bool removeDir(const char *path);",
        "  bool openFileForUpdate(const char *moduleName, const char *path,\n"
        "                         HalFile &file);\n"
        "  bool removeDir(const char *path);",
        "HalStorage::openFileForUpdate (header)",
        marker="openFileForUpdate",
    )

    patch(
        src / "HalStorage.cpp",
        "std::vector<String> HalStorage::listFiles(",
        "bool HalStorage::openFileForAppend(const char *moduleName, const char *path,\n"
        "                                   HalFile &file) {\n"
        "  (void)moduleName;\n"
        "  file = open(path, O_RDWR | O_CREAT | O_APPEND);\n"
        "  return file.isOpen();\n"
        "}\n"
        "\n"
        "std::vector<String> HalStorage::listFiles(",
        "HalStorage::openFileForAppend (implementation)",
        marker="HalStorage::openFileForAppend(",
    )

    patch(
        src / "HalStorage.cpp",
        "std::vector<String> HalStorage::listFiles(",
        "bool HalStorage::openFileForUpdate(const char *moduleName, const char *path,\n"
        "                                   HalFile &file) {\n"
        "  (void)moduleName;\n"
        "  file = open(path, O_RDWR);\n"
        "  return file.isOpen();\n"
        "}\n"
        "\n"
        "std::vector<String> HalStorage::listFiles(",
        "HalStorage::openFileForUpdate (implementation)",
        marker="HalStorage::openFileForUpdate(",
    )

    # main.cpp:788 gates the idle downclock on HalPowerManager::IDLE_POWER_SAVING_MS,
    # which is this fork's own constant (lib/hal/HalPowerManager.h). The simulator
    # ships its own HalPowerManager and `lib_ignore = hal` means its copy is the one
    # that compiles, so the constant has to exist there too. Upstream has since
    # split the idea into IDLE_DOWNCLOCK_MS and IDLE_LIGHT_SLEEP_MS and dropped the
    # name we still use, which broke the simulator build in every freshly created
    # worktree while trees with an older cached libdeps kept working.
    #
    # Same value as lib/hal's, so the simulator idles on the same schedule the
    # device does rather than on a number picked to make it compile.
    patch(
        src / "HalPowerManager.h",
        "  static constexpr unsigned long IDLE_DOWNCLOCK_MS = 500;",
        "  static constexpr unsigned long IDLE_POWER_SAVING_MS = 3000;\n"
        "  static constexpr unsigned long IDLE_DOWNCLOCK_MS = 500;",
        "HalPowerManager::IDLE_POWER_SAVING_MS (mirrors lib/hal)",
        marker="IDLE_POWER_SAVING_MS",
    )

    # lib/hal/HalSystem.h gained panicReasonRecorded() so the heartbeat can tell a
    # fresh panic reason from a stale one (the capture marker, read before
    # checkPanic() clears it). The simulator ships its own HalSystem, and its
    # copy never panics: no reason is ever recorded, so it answers false.
    patch(
        src / "HalSystem.h",
        "bool isRebootFromPanic();",
        "bool isRebootFromPanic();\nbool panicReasonRecorded();",
        "HalSystem::panicReasonRecorded (header)",
        marker="panicReasonRecorded",
    )

    patch(
        src / "HalSystem.cpp",
        "bool HalSystem::isRebootFromPanic() { return false; }",
        "bool HalSystem::isRebootFromPanic() { return false; }\n"
        "bool HalSystem::panicReasonRecorded() { return false; }",
        "HalSystem::panicReasonRecorded (impl)",
        marker="HalSystem::panicReasonRecorded",
    )

    # lib/hal/HalSystem.h has getEegoUid(), which the About screen calls on an
    # EEGO A4 build to show the unit's eFuse ID. The simulator's EEGO profile
    # (simulator_eego_a4) has no eFuse to read, so it answers that there is none.
    patch(
        src / "HalSystem.h",
        "bool panicReasonRecorded();",
        "bool panicReasonRecorded();\nbool getEegoUid(uint32_t& uid);",
        "HalSystem::getEegoUid (header)",
        marker="getEegoUid",
    )

    patch(
        src / "HalSystem.cpp",
        "bool HalSystem::panicReasonRecorded() { return false; }",
        "bool HalSystem::panicReasonRecorded() { return false; }\n"
        "bool HalSystem::getEegoUid(uint32_t& uid) {\n  uid = 0;\n  return false;\n}",
        "HalSystem::getEegoUid (impl)",
        marker="HalSystem::getEegoUid",
    )

    # The 2026-09-30 sync brought CrossPoint's SD plugin system, whose web-server
    # code the simulator package (20e73803, the same day) does not compile yet.
    # Three gaps, each stubbed to the honest host answer rather than a pretend
    # success. The fourth, ArduinoJson reading a String, is a define in
    # platformio.sim.ini: the simulator's String was written for ArduinoJson's
    # Arduino-string mode (its concat() says so) but nothing turned it on.
    #
    # Arduino's WebServer keeps parsed request arguments in _currentArgs and
    # _postArgs, and CrossPointHttpServer frees them between requests to hand
    # the memory back to TLS. The host shim keeps its arguments in its own Impl,
    # so these stay empty and freeing them is a no-op.
    patch(
        src / "WebServer.h",
        "  HTTPUpload &upload();\n\nprivate:\n  struct Impl;",
        "  HTTPUpload &upload();\n\n"
        "protected:\n"
        "  // sim-catchup: see scripts_local/sim_catchup.py (SD plugins, 2026-09-30).\n"
        "  struct RequestArgument {\n    String key;\n    String value;\n  };\n"
        "  RequestArgument *_currentArgs = nullptr;\n"
        "  int _currentArgCount = 0;\n"
        "  RequestArgument *_postArgs = nullptr;\n"
        "  int _postArgsLen = 0;\n\n"
        "private:\n  struct Impl;",
        "WebServer request-argument members",
        marker="_currentArgCount",
    )
    # String::begin/end (the plugin endpoints walk a String character by
    # character) came off this list in the CrossPoint 2.0 sync: the simulator
    # at 4c78f3ff has its own, and a second pair no longer compiles.
    # Upstream's per-book content keys (lib/DeviceSecret, lib/Epub/BookKey,
    # 2026-10) keep a device secret in NVS. The simulator's nvs.h and
    # esp_random.h shadow sim-stubs/, so they are patched here. A blob read
    # FAILS rather than reporting not-found: deviceSecret() then gives up
    # instead of minting a fresh secret every launch, so protected books are
    # visibly unsupported in the simulator rather than silently re-keyed.
    patch(
        src / "nvs.h",
        "inline void nvs_close(nvs_handle_t /*handle*/) {}",
        "inline void nvs_close(nvs_handle_t /*handle*/) {}\n"
        "#ifndef ESP_ERR_NVS_NOT_FOUND\n#define ESP_ERR_NVS_NOT_FOUND 0x1102\n#endif\n"
        "inline esp_err_t nvs_get_blob(nvs_handle_t, const char *, void *, size_t *) { return ESP_FAIL; }\n"
        "inline esp_err_t nvs_set_blob(nvs_handle_t, const char *, const void *, size_t) { return ESP_FAIL; }",
        "nvs blob calls (device secret unavailable on a host)",
        marker="nvs_get_blob",
    )
    patch(
        src / "esp_random.h",
        "inline uint32_t esp_random() { return std::random_device{}(); }",
        "inline uint32_t esp_random() { return std::random_device{}(); }\n"
        "inline void esp_fill_random(void *buf, size_t len) {\n"
        "  auto *p = static_cast<uint8_t *>(buf);\n"
        "  for (size_t i = 0; i < len; i++) p[i] = static_cast<uint8_t>(esp_random());\n"
        "}",
        "esp_fill_random",
        marker="esp_fill_random",
    )
    # /api/status lowercases ?plugin= before hashing it (upstream, 2026-10).
    patch(
        src / "WString.h",
        "  void trim() {",
        "  void toLowerCase() {\n"
        "    for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));\n"
        "  }\n"
        "  void trim() {",
        "String::toLowerCase",
        marker="void toLowerCase()",
    )
    # lib/TrustedTime (same sync) sets the clock with settimeofday(). The ESP32
    # Arduino core reaches <sys/time.h> through Arduino.h; the simulator's
    # Arduino.h does not, and on a macOS host nothing else declares it.
    patch(
        src / "Arduino.h",
        "#include <cstdlib>\n",
        "#include <cstdlib>\n#include <sys/time.h>\n",
        "Arduino.h includes <sys/time.h> (settimeofday)",
        marker="<sys/time.h>",
    )
    # /api/status reports the factory MAC when the chip has one. A host has no
    # eFuse, so the honest answer is "none" and the field is simply left out.
    patch(
        src / "HalGPIO.h",
        "  bool hasTouch() const;",
        "  bool hasTouch() const;\n"
        "  bool getFactoryMac(char (&)[18]) const { return false; }",
        "HalGPIO::getFactoryMac (none on a host)",
        marker="getFactoryMac",
    )
    # On the device NetworkClient is a Print (Client -> Stream -> Print), and
    # upstream's WebDAV GET (#3410) streams a file into it through
    # HalStorage::readFileToStream(path, Print&). The simulator's is a bare class.
    patch(
        src / "NetworkClient.h",
        "class NetworkClient {\n",
        '#include "Print.h"\n\nclass NetworkClient : public Print {\n',
        "NetworkClient is a Print, as on the device",
        marker="class NetworkClient : public Print",
    )
    # A scripted run (sim-shot.sh) opens no visible window. A shown window is
    # activated by macOS whatever SDL is told (SDL_MAC_BACKGROUND_APP and
    # SDL_WINDOW_NO_ACTIVATION_WHEN_SHOWN both measured: the simulator still
    # took the front for ~2s), which pulled Mario off whatever he was looking
    # at on every screenshot an agent took. Hidden, it still renders and
    # SDL_RenderReadPixels still reads the 2x frame. dev.sh and sim.sh do not
    # set it, so the interactive window is unchanged.
    patch(
        src / "HalDisplay.cpp",
        "SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI);",
        '(std::getenv("CROSSPOINT_SIM_HIDDEN") ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN) |\n'
        "                                SDL_WINDOW_ALLOW_HIGHDPI);",
        "HalDisplay: CROSSPOINT_SIM_HIDDEN opens the window hidden",
        marker="CROSSPOINT_SIM_HIDDEN",
    )
    # main.cpp steps a BQ27220 design-capacity load on every loop until it
    # reports done (upstream, 2026-10). A host has no gauge: done at once.
    patch(
        src / "BatteryMonitor.h",
        "  int getPercentage() { return 100; }",
        "  int getPercentage() { return 100; }\n"
        "  static bool loadDesignCapacity() { return false; }",
        "BatteryMonitor::loadDesignCapacity (no gauge on a host)",
        marker="loadDesignCapacity",
    )
    # The reader branches on the EEGO A4 (upstream, 2026-10); the simulator's
    # BoardConfig has no such board, and is never one.
    patch(
        src / "BoardConfig.h",
        "inline bool isPaperMono() { return ACTIVE.board == Board::PaperMono; }",
        "inline bool isPaperMono() { return ACTIVE.board == Board::PaperMono; }\n"
        "inline bool isEegoA4() { return false; }",
        "BoardConfig::isEegoA4 (never, on a host)",
        marker="isEegoA4",
    )
    # Upstream's power-button classifier (#4407, 2026-11-15) asks the board how
    # its buttons report: CrossPointSettings::hasPowerDoubleClick() and
    # MappedInputManager compare BoardConfig::ACTIVE.inputStyle with
    # DigitalConfirmPowerHold, the Sticky's shared key. The simulator at
    # 84c3421d (2026-11-10) predates it. The enum is the SDK's, names and order;
    # the member is APPENDED with a default, like displayWidth above, so every
    # positional profile initialiser keeps compiling. DigitalButtons is the X4
    # Pro's own value (XTEINK_X4_PRO in the SDK), the board this simulator is.
    patch(
        src / "BoardConfig.h",
        "struct BoardProfile {",
        "enum class InputStyle : uint8_t {\n"
        "  XteinkAdcLadder,\n"
        "  DigitalButtons,\n"
        "  DigitalConfirmBackHold,\n"
        "  DigitalConfirmPowerHold,\n"
        "  DigitalFiveKey,\n"
        "  DigitalTwoButton,\n"
        "  OnePageAdcLadder,\n"
        "};\n"
        "\n"
        "struct BoardProfile {",
        "BoardConfig::InputStyle (enum)",
        marker="enum class InputStyle",
    )
    patch(
        src / "BoardConfig.h",
        "  float uiScale = 1.0f;\n};",
        "  float uiScale = 1.0f;\n  InputStyle inputStyle = InputStyle::DigitalButtons;\n};",
        "BoardProfile inputStyle (the X4 Pro's DigitalButtons)",
        marker="InputStyle inputStyle",
    )
    # Two HalDisplay calls upstream added after the simulator's 84c3421d: the
    # reader's ReaderRefreshScope (#4362) tells the panel a book page is up, so
    # a panel with a reading waveform can use it, and the Picco's charge strip
    # paints through a retained grayscale overlay. A host window has neither
    # waveform nor retained overlay, so the first does nothing and the second
    # answers false, which is the "not shown" both callers already handle by
    # falling back to a plain refresh.
    patch(
        src / "HalDisplay.h",
        "  const char* controllerName() const;",
        "  const char* controllerName() const;\n"
        "  void setReaderRefresh(bool) {}\n"
        "  bool displayRetainedGrayscaleOverlay(uint16_t, uint16_t, uint16_t, uint16_t, bool) { return false; }",
        "HalDisplay::setReaderRefresh + displayRetainedGrayscaleOverlay (no waveform on a host)",
        marker="setReaderRefresh",
    )
    # main.cpp powers the panel controller down between inputs (EEGO A4, #4494);
    # a host window has no controller to rest.
    patch(
        src / "HalDisplay.h",
        "  const char* controllerName() const;",
        "  const char* controllerName() const;\n  void controllerIdle() {}",
        "HalDisplay::controllerIdle (no controller on a host)",
        marker="controllerIdle",
    )
    # The EEGO A4 wake-hold check (#4407) reads the power key directly, past the
    # debounce. lib/hal answers isPressed(BTN_POWER) when emulated; so does this.
    patch(
        src / "HalGPIO.h",
        "  bool isPressed(uint8_t buttonIndex) const;",
        "  bool isPressed(uint8_t buttonIndex) const;\n"
        "  bool isPowerButtonPhysicallyPressed() const { return isPressed(BTN_POWER); }",
        "HalGPIO::isPowerButtonPhysicallyPressed (the debounced key, on a host)",
        marker="isPowerButtonPhysicallyPressed",
    )
    # OPDS reads WWW-Authenticate through getCombinedHeader(), which joins
    # repeated headers with ", " (the SDK's SecureHttpClient). The simulator's
    # client keeps one value per name, so the joined value is that one value.
    patch(
        src / "SecureHttpClient.h",
        "  std::string getHeader(const std::string& name) const { return http_.getHeader(name); }",
        "  std::string getHeader(const std::string& name) const { return http_.getHeader(name); }\n"
        "  std::string getCombinedHeader(const char* lowercaseName) const { return http_.getHeader(lowercaseName); }",
        "SecureHttpClient::getCombinedHeader (one value per name on a host)",
        marker="getCombinedHeader",
    )
    # A request the caller can abandon. On the device SecureClient asks the abort
    # callback through the handshake, the wait for the status line and every
    # body read, so Back ends a hung request at once (RssFetch, the Weather
    # fetch). The simulator's curl ran to its own timeout with the callback
    # asked only before and after, so a hung host held the app for the whole
    # timeout and no simulator run could show the difference. Now the request
    # in flight carries the callback (abortPoll), curl's output is read without
    # blocking, the callback is asked every 50ms, and an abort ends curl.
    # "echo $$; exec curl" hands back curl's own pid: exec keeps the shell's.
    patch(
        src / "SimHttpFetch.h",
        '#include "SimHttpRoutes.h"',
        "#include <fcntl.h>\n"
        "#include <poll.h>\n"
        "#include <signal.h>\n"
        "\n"
        "#include <functional>  // simAbortIncludes\n"
        "\n"
        '#include "SimHttpRoutes.h"',
        "SimHttpFetch.h includes for an abortable curl",
        marker="simAbortIncludes",
    )
    patch(
        src / "SimHttpFetch.h",
        "inline bool fetchWithCurl(",
        "// The abort callback of the request in flight; one request runs at a time.\n"
        "inline std::function<bool()>& abortPoll() {\n"
        "  static std::function<bool()> poll;\n"
        "  return poll;\n"
        "}\n"
        "\n"
        "// Reads curl's output, its pid first, asking shouldAbort every 50ms. On an\n"
        "// abort curl is ended and nothing it printed is kept.\n"
        "inline void readAbortable(FILE* pipe, const std::function<bool()>& shouldAbort, std::string& out) {\n"
        "  const int fd = fileno(pipe);\n"
        "  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);\n"
        "  std::string raw;\n"
        "  pid_t pid = 0;\n"
        "  for (;;) {\n"
        "    struct pollfd ready = {fd, POLLIN, 0};\n"
        "    if (::poll(&ready, 1, 50) > 0) {\n"
        "      char buffer[256];\n"
        "      const ssize_t n = read(fd, buffer, sizeof(buffer));\n"
        "      if (n == 0) break;\n"
        "      if (n > 0) raw.append(buffer, static_cast<size_t>(n));\n"
        "    }\n"
        "    if (pid == 0) {\n"
        "      const size_t newline = raw.find('\\n');\n"
        "      if (newline != std::string::npos) {\n"
        "        pid = static_cast<pid_t>(std::atol(raw.substr(0, newline).c_str()));\n"
        "        raw.erase(0, newline + 1);\n"
        "      }\n"
        "    }\n"
        "    if (shouldAbort()) {\n"
        "      if (pid > 0) kill(pid, SIGTERM);\n"
        "      raw.clear();\n"
        "      break;\n"
        "    }\n"
        "  }\n"
        "  out = raw;\n"
        "}\n"
        "\n"
        "inline bool fetchWithCurl(",
        "SimHttpFetch abortPoll + readAbortable (a hung host can be left)",
        marker="readAbortable(FILE*",
    )
    patch(
        src / "SimHttpFetch.h",
        '  FILE* pipe = popen(cmd.c_str(), "r");',
        "  const std::function<bool()> shouldAbort = abortPoll();  // simAbortCmd\n"
        '  if (shouldAbort) cmd = "echo $$; exec " + cmd;\n'
        '  FILE* pipe = popen(cmd.c_str(), "r");',
        "fetchWithCurl runs curl so its pid is known when a request can be abandoned",
        marker="simAbortCmd",
    )
    patch(
        src / "SimHttpFetch.h",
        "  while (fgets(statusBuffer.data(), static_cast<int>(statusBuffer.size()), pipe)) {\n"
        "    statusText += statusBuffer.data();\n"
        "  }",
        "  if (shouldAbort) readAbortable(pipe, shouldAbort, statusText);  // simAbortRead\n"
        "  while (!shouldAbort && fgets(statusBuffer.data(), static_cast<int>(statusBuffer.size()), pipe)) {\n"
        "    statusText += statusBuffer.data();\n"
        "  }",
        "fetchWithCurl reads curl without blocking when a request can be abandoned",
        marker="simAbortRead",
    )
    patch(
        src / "ResumableFetch.h",
        "    result.status = http.GET();",
        "    sim_http_fetch::abortPoll() = shouldAbort;  // simAbortHook\n"
        "    result.status = http.GET();\n"
        "    sim_http_fetch::abortPoll() = nullptr;",
        "fetchResumable hands its abort callback to the request in flight",
        marker="simAbortHook",
    )
    # Upstream's capacitive page keys (Metalio E-Ink 4, 2026-10): MappedInputManager
    # asks for them on every board, and a host has none.
    patch(
        src / "HalGPIO.h",
        "  bool hasTouch() const;",
        "  bool hasTouch() const;\n"
        "  bool wasCapacitivePagePressed() const { return false; }\n"
        "  bool isCapacitivePagePressed(uint8_t) const { return false; }",
        "HalGPIO capacitive page keys (none on a host)",
        marker="wasCapacitivePagePressed",
    )

    # -- the seam, checked rather than remembered -------------------------------
    #
    # lib/hal/HalStorage.h declares one surface; the simulator ships a SECOND
    # implementation of the same class, and platformio.sim.ini's `lib_ignore = hal`
    # means a library's own headers shadow ours. Nothing in lib/hal says so. Add a
    # method there and the device gets it, the simulator does not, and the build
    # stays green until some app calls it -- at which point the error names a file
    # that app never touched. That is how freeBytes shipped (2026-08-31); Trivia
    # found it by being the first caller.
    #
    # The knowledge lived in two places neither reachable from the file you edit.
    # Now the two surfaces are compared here, after the patches above have run,
    # which is the one moment both exist in their final form. Divergence is zero
    # today, so this cannot go red on anything but a real one.
    def _public_methods(path):
        import re

        text = path.read_text()
        m = re.search(
            r"class HalStorage\b.*?public:(.*?)(?:\n\s*private:|\n\};)", text, re.S
        )
        body = m.group(1) if m else text
        names = set()
        for hit in re.finditer(
            r"^\s*(?:static\s+)?[A-Za-z_][\w:<>,\s\*&]*?\b(\w+)\s*\(", body, re.M
        ):
            name = hit.group(1)
            if name not in ("if", "for", "while", "return", "HalStorage"):
                names.add(name)
        return names

    _ours = pathlib.Path(env.subst("$PROJECT_DIR")) / "lib" / "hal" / "HalStorage.h"  # noqa: F821
    _theirs = src / "HalStorage.h"
    if _ours.exists() and _theirs.exists():
        _mine, _sim = _public_methods(_ours), _public_methods(_theirs)
        if not _mine or not _sim:
            # A parity check that parsed nothing reports parity forever. That is the
            # failure this whole file keeps meeting, so it is loud rather than quiet.
            raise SystemExit(
                "[sim-catchup] HalStorage parity check parsed "
                f"{len(_mine)} of ours and {len(_sim)} of theirs -- it is not "
                "checking anything. Fix the parser before trusting a green build."
            )
        _missing = sorted(_mine - _sim)
        if _missing:
            raise SystemExit(
                "[sim-catchup] lib/hal/HalStorage.h declares methods the simulator's "
                f"HalStorage does not have: {', '.join(_missing)}.\n"
                "  The simulator ships its own HalStorage and shadows lib/hal, so a "
                "fork-only method needs a patch() above -- see freeBytes for the "
                "shape.\n"
                "  Without one this builds green and breaks the first app that calls it."
            )
        print(
            f"[sim-catchup] HalStorage parity: {len(_mine)} methods, both sides agree"
        )

    # AnimatedGIF paces playFrame(bSync=true) with Arduino's millis()/delay(),
    # guarded only by __MACH__ and __LINUX__ (a macro no compiler defines). So
    # the macOS simulator skips the pacing and builds, while a Linux or browser
    # simulator build calls functions nothing declares there and stops. The
    # simulator gets the macOS behaviour everywhere; the device is untouched
    # (SIMULATOR is a simulator-only define).
    gif = (
        pathlib.Path(env.subst("$PROJECT_LIBDEPS_DIR"))
        / env.subst("$PIOENV")
        / "AnimatedGIF"
        / "src"
        / "AnimatedGIF.cpp"
    )
    patch(
        gif,
        "#if !defined( __MACH__ ) && !defined( __LINUX__ )\nlong lTime = millis();",
        "#if !defined( __MACH__ ) && !defined( __LINUX__ ) && !defined( SIMULATOR )\nlong lTime = millis();",
        "AnimatedGIF: no millis() in the simulator (start of a frame)",
        marker="!defined( SIMULATOR )\nlong lTime",
    )
    patch(
        gif,
        "#if !defined( __MACH__ ) && !defined( __LINUX__ ) \n        lTime = millis() - lTime;",
        "#if !defined( __MACH__ ) && !defined( __LINUX__ ) && !defined( SIMULATOR )\n        lTime = millis() - lTime;",
        "AnimatedGIF: no millis()/delay() in the simulator (end of a frame)",
        marker="!defined( SIMULATOR )\n        lTime = millis() - lTime",
    )
    require_all_applied()


if env is not None:
    main(env)
