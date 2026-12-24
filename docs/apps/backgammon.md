# Backgammon

Open **Games > Backgammon**. Choose **Play** and then **Easy**, **Medium** or
**Hard** for a game against the device, or **Play Nearby** to search for
another device running the same Backgammon protocol version. **How to Play**
provides a short introduction on the device.

The opening roll and saved-game update changes the nearby protocol. Both devices
must run the updated firmware to find each other for Backgammon.

## Playing

In a solo game you play white. At the start, each side rolls one die; ties are
rerolled, and the higher roller plays first using both opening dice. This also
applies to nearby games. Tap a movable checker and one of the marked destination
points. On subsequent turns, tap **Roll** first. Repeat for each available die;
doubles give four moves. The computer displays its remaining dice, the selected
checker, the possible destinations and the move it makes.

White travels toward the lower-right home board; black travels toward the
upper-right. A single opposing checker on a destination is hit and placed on
the bar. Tap the bar to re-enter a checker before moving any other checker.
Once all your checkers are in your home board, tap a checker and then the right
edge marked **OFF** to bear it off. A blocked roll is shown with a pass notice
before the turn passes automatically. In nearby games both players see the
notice. The first player to bear off all 15 checkers wins.

Back returns to the menu. An unfinished game is saved on the SD card, including
the remaining dice and difficulty, and **Continue Game** resumes it after
returning to the menu or waking the device. There is one save slot; starting a
new game replaces the previous saved game. For a nearby game, both players
choose **Continue Game** to reconnect; the devices check that their saved games
match and synchronize the newer position. Completed games are removed from the
slot.

**Stats** shows completed wins and losses across solo and nearby games. It also
shows total points earned by **You**, **Computer** and **Nearby** (all nearby
opponents combined). A normal win scores one point; a gammon scores two when
the loser has borne off no checkers; a backgammon scores three when the loser
has borne off none and still has a checker on the bar or in the winner's home
board. The winner receives the points. **Reset** followed by **Confirm Reset**
clears these statistics without deleting a saved game. The older win/loss-only
statistics are reset because they do not contain the results needed to calculate
points.

## Current limitations

- There is no doubling cube or target match score.
- The move generator does not enforce the rule requiring the maximum possible
  number of dice to be played, or the higher die when only one can be played.
- Easy selects the first available move. Medium evaluates the resulting board;
  Hard also looks ahead through the remaining dice with a bounded search. These
  are heuristics, not calibrated ratings or an expert backgammon engine.
- The board is laid out for an 800 x 480 landscape display. A complete solo game
  was reported working on a physical Seeed reTerminal Sticky. Nearby discovery,
  turn exchanges, hitting, re-entry, a blocked roll and leaving were tested with
  two Sticky simulator instances; nearby play and other devices have not been
  verified on hardware.

## Implementation and tests

Rules and state are in `BackgammonCore.h`, selection and the computer-turn
sequence in `BackgammonFlow.h`, rendering and hit-testing in
`BackgammonScreens.cpp`, and device interaction in `BackgammonActivity.cpp`.
The computer advances after its last frame has reached the display, so rolls
and moves remain visible on a slow e-ink refresh. Nearby games exchange the
state only after a turn finishes; their protocol ID is in `LinkPlay.h`.

Run `host-tests/backgammon/run.sh` for the rules and computer-turn tests and
`host-tests/ui/run.sh` for board rendering, geometry and touch-hit tests.
