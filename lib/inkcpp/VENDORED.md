# Vendored inkcpp runtime

- Source: https://github.com/t0mg/inkcpp (branch `eenk-patches`)
- Commit: `1f49f9c975fc81e2e25028e33d750802c7587352`
- Synced by: `tools_local/eenk/sync_inkcpp.sh`

Only `inkcpp/` and `shared/` are copied (no compiler, tests or bindings),
rearranged so every public header sits in `src/inkcpp/include/` (include them
as `<inkcpp/include/runner.h>`; the generic names must not meet CrossPlay's
include path unqualified).
The vendored content patches (all applied and verified by this script) are:
- The INKCPP_NO_* block at the top of `src/inkcpp/include/config.h`.
- Two cppcheck fixes (`src/inkcpp/include/system.h` disabling the unused
  `INK_ENABLE_UNREAL` macro branch and `src/inkcpp/runner_impl.cpp`
  `danglingTemporaryLifetime` inline suppression) so
  `pio check --fail-on-defect high` passes without editing `platformio.ini`.
Do not edit files here by hand: change t0mg/inkcpp and re-run the script.

The compiled story format (`.bin`) and save snapshots must come from the same
inkcpp commit as eenky's `inkcpp_cl` and the eenk firmware.
