What was new in every tagged release from 1.12.1 onward, newest first.
Anything older is on the GitHub releases page and was never in this file.

**1.12.14 and 1.12.15 are absent because their tags are.** They are the two
releases that published a `-full.bin` with `bootloader.bin`, `firmware.bin` and
`partitions.bin` missing; no `v1.12.14` or `v1.12.15` ref exists in this
repository or on the remote, so there is nothing here to quote them from.

This file is NOT the release page: `docs/release-body.md` is what a tag
publishes, and it carries this release only plus a link back here. They were
one file until 2026-09-04, which is why v1.12.21's release page was 20,402
characters and opened with six previous releases.

Entries from 1.12.13 down to 1.12.16 were backfilled out of the tags
themselves, verbatim, including the "Plus N changes nothing on the device can
see." lines those releases actually published. A history that edits the past to
match today's rules stops being one.

`scripts_local/release_notes.py --write` prepends a block below the marker.
Everything above the marker is written by hand.

<!-- releases, newest first -->

### 1.16.8

- xkcd: long titles and hover text are shown whole, and the front screen always names the newest comic. Thanks, jkusa-jr
- EEGO A4: blacks in games no longer fade while the screen sits still. Thanks, fedede

### 1.16.7

- Instapaper: joins your saved Wi-Fi by itself and downloads long reading lists in one sync. Thanks, sarefo

### 1.16.6

- Instapaper: articles use your reader's line spacing, and the last page no longer repeats lines you already read. Thanks, sarefo

### 1.16.5

- Wikipedia: CLEAR empties the recent articles. Thanks, squirrel1029284756
- xkcd: the download shows what it is doing from the first second. Thanks, joshuacarmack
- Sketchpad: a new app in Apps. Draw with your finger, undo and redo, and keep your drawings in a gallery. Thanks, sarefo
- Instapaper: articles use your reader's font, size and margins, open where you left off, and can be archived straight from the list. Thanks, sarefo

### 1.16.4

- More free memory: downloading books (OPDS), plugins, fonts and Instapaper articles works again on the X4 Pro, where it could stop with a memory error. Thanks, t0mg
- EEGO A4: darker blacks and less ghosting. To let the reader tune its own screen, put it to sleep three times while it is plugged in.

### 1.16.3

- Sign: a new app in Apps. BUSY, MEETING, AWAY or your own words, full screen for your desk or door. Thanks, michikrug
- Pomodoro: a new app in Apps. A focus timer for 15, 25 or 60 minutes or your own time, counting down inside a ring. Thanks, michikrug
- Train Tracks: a new puzzle game in Games. Lay one railway between the two stations; the numbers say how many pieces of track each row and column holds. Thanks, bhaggs

### 1.16.2

- CrossPlay on the EEGO Reader A4 / A4 Lite (experimental)

### 1.16.1

- Go between two devices: a small fix to the game the two devices share. Nothing changes in play

### 1.16.0

- Weather: a new app in Apps. Today and the next six days for your city, read only when you open it
- Wikipedia in German: 50,000 articles, installed from the same page as English
- Wikipedia: with two languages on the card it opens on a chooser, and German search has ä, ö, ü and ß keys
- Reading Stats: a new app in Apps. Minutes read each day for two weeks, this week's total, your streak and the books you finished this year
- Study: a long answer under a nearly full question opens on its own page
- Study: the chart on the deck screen no longer crowds the line above it
- Wikipedia: article titles wrap to two lines instead of being shortened
- Lists: the scroll bar ends with the last row
- Keyboard: a key label that does not fit is no longer drawn cut short

### 1.15.1

- RSS: the last page of a list shows its posts again
- Study: the card count no longer covers the back arrow in the Classic theme
- Study: a short question and a long answer share a page instead of leaving one nearly empty
- Wikipedia, RSS and Study keep the page margins
- Study: a wrong clock now says WRONG DATE instead of "nothing to review", and Sync sets it
- Wordle and Connections open today's puzzle even when the clock is months behind
- Notes: the menu says EDIT ON YOUR PHONE
- BOOX Picco support (experimental, untested by us): firmware-picco.bin goes into its app slot only
- The Install button no longer writes over a BOOX Picco's recovery partition

### 1.15.0

- CrossPoint 2.0: Settings in sections, OPDS 2.0 catalogs, GIF pictures in books, deeper dictionary lookup; Noto Serif is now an SD-card font, so Study and Wikipedia use Noto Sans
- From CrossPoint since 2.0: the OPDS browser also opens from File Transfer, Show File Extensions and Orient Side Buttons settings, a vocabulary history for dictionary lookups, SD card space in About, and actions for a power-button double click
- RSS: a new app in Apps. Add feeds from your phone; they refresh when you open it
- Study: a long card pages with the side buttons instead of stopping at "...", and a long answer opens on its own page
- Study: word lists made by the deck converter no longer show up as books (thanks jokot)
- Wikipedia: the install screen stays readable once the cable is connected (thanks jokot)
- Wikipedia and Study: header titles sit beside the back button instead of running into it

### 1.14.4

- Sudoku: the lines between the 3x3 boxes are heavier, so the boxes are easier to tell apart.

### 1.14.3

- Solitaire: in a long column, the top open card always shows its rank and suit.

### 1.14.2

- Sync CrossPoint develop (18 commits)

### 1.14.1

- Study long cards and header, Home row after the shelf, and a simulator that stays out of the way

### 1.14.0

- Sync CrossPoint develop (22 commits)

### 1.13.34

- Study sync: decks failed for a stray font, and the reader never said why

### 1.13.33

- Games and Apps open the right shelf under RoundedRaff

### 1.13.32

- Stop crashing when the player is winning

### 1.13.31

- Offer a 19x19 board

### 1.13.30

- Create /study before saving the pairing
- Stop web server before radio teardown

### 1.13.29

- Every Home theme fits, keeps its margins and was reviewed blind

### 1.13.28

- Sync CrossPoint develop (50 commits), retire Get Books

### 1.13.27

- Wordle: the daily word, in Connections' shape (#202)

### 1.13.26

- Underhand's menu says TUTORIAL while the tutorial is next, and that it comes back until you win it.

### 1.13.25

- Hex, the connection game: join your two edges before your opponent joins theirs. Against the device at three levels, across the table, or over PLAY NEARBY. On the Games shelf.

### 1.13.24

- Notes: put a note on the sleep screen (#198)

### 1.13.23

- Live: a brief wake re-sleeps with Live's alarm, not with none

### 1.13.22

- Underhand, the 2017 cult card game: summon a god before the cult falls. On the Games shelf, with a nine-page How to Play.

### 1.13.21

- M5Stack PaperMono / Lite support (carries #208)

### 1.13.20

- Notes: the phone page shows long items whole, and keeps a note a note
- Notes: strike every line of a wrapped item, and never shrink a list

### 1.13.19

- Live: the reader's battery on the website, and thirty days of it behind a tap
- Install: the route onto a USB-locked X4 Pro, and each SD refusal by its own name

### 1.13.18

- Live: the board fits a phone, the history is shared, and a schedule can be a time of day

### 1.13.17

- Wallpapers: the upload route ends with the picture you sent

### 1.13.16

- Live: a scheduled refresh shows nobody anything

### 1.13.15

- Setting up Live works by scanning the square on the reader. It used to carry a code that was never real, so scanning could not work and you had to type the digits instead. The square and the digits now always match.
- Live says when the reader will next look, on the website and on the reader, from the moment you connect it. There was no time shown anywhere until it had checked in once, which is when you most want to know it worked.
- Sending your own picture over Wi-Fi has a way in again: tap Your phone on the Wallpapers screen. It had become unreachable once a reader had wallpapers on it.
- Scanning a second reader's code while connected to a first now says so, rather than silently keeping the old one and sending your next drawing to the wrong reader.
- A reader left on its setup screen no longer moves itself onto a new, empty Live and forgets the one you set up, which quietly stopped anything you sent arriving.

### 1.13.14

- nothing you can see on the device. This is the same firmware as 1.13.13, published by the new two-minute release process rather than the old forty-minute one.

### 1.13.13

- Live: the page moves onto the site, the service becomes an API

### 1.13.12

- Notes: adding an item was 5.3s of asking the card how full it was

### 1.13.11

- Live: add and remove phones, and a screen that says one thing

### 1.13.10

- Hearts: the shelf's first trick-taking game
- Notes: a deck of cards, and a note that can become a list
- Live: leave a handwritten note on a reader asleep on somebody's fridge

### 1.13.9

- One page snapshot, one holder, and no stale refresh at teardown
- Notes: lists you tick with one hand

### 1.13.7

- Count the menu's paint, or every tap on it is dropped

### 1.13.6

- The reader's toolbar panel no longer sizes its bottom sheet with a row gap the renderer does not use, which left a six-row panel 30px shorter than its own contents on every touch board.
- Wikipedia: make the loading cue actually show, and pay for itself

### 1.13.5

- The app and game shelves are back to their proper row height, and every icon sits on its own row again. 1.13.4 made the rows shorter and walked each icon down into its neighbour until the last one dropped off the list.
- Wikipedia shows that a long article is opening, without adding to the wait.

### 1.13.4

- A Library on Home, in place of Recent Books: search every book on the card by title or author, browse by folder, or see what arrived most recently.
- The Home button can be given three actions of its own: one for a tap, one for a double tap, one for a long press. Toggling the frontlight is one of them.
- Files and bookmarks can be renamed on the device.
- Time is set by timezone now, daylight saving included, instead of a raw UTC offset.
- A new About screen under Settings, with the device's own details.
- An Arabic keyboard layout, and an updated German translation.
- Reading is lighter on memory: images, font caches and EPUB chapters all fragment the heap less, and the SD card is read in batches rather than a byte at a time.
- Fixes: WiFi is switched off when you leave the network screen, the reader's toolbar menu works again on button-only devices, ordered lists number correctly, progressive JPEGs render, a press is no longer dropped while a list repaints, and the frontlight stays as you left it across an internal restart.

### 1.13.3

- Calculator: twenty keys, ten digits, and arithmetic that is actually decimal

### 1.13.2

- Go says why your pass did not end the game, and how many points are still open.

### 1.13.1

- Go's opponent gets about a third more thinking done in the same time, so it plays better at every level.
- Go stops when the game is decided, instead of playing on until the board is full.
- Go's opponent now has to agree with the final count, so the result is the game's rather than yours.

### 1.13.0

- Go. Nine by nine or thirteen by thirteen, against the device, someone next to you, or someone nearby.
- Its opponent is michi-c2, at three strengths.
- A move takes at most 1.2, 2.5 or 4 seconds, by the level you picked.
- The level is how hard it thinks. Handicap, colour and board are yours to set separately.
- The front door draws the game you are in, and RESUME has a bin on the end of it.

### 1.12.57

- The device aborted holding blocks.dir with the whole encyclopedia on the card

### 1.12.56

- you can hide the games and apps you do not want. Touch the black

### 1.12.55

- Wikipedia: text-only English Wikipedia on the card, read like a book

### 1.12.54

- Xkcd: a retry no longer says the card is not writable (#475)

### 1.12.53

- Study: resume the open card silently and by its Anki id, no prompt

### 1.12.52

- Sync CrossPoint develop (20 commits)

### 1.12.51

- Study: offer to resume the card left open across a leave or a sleep

### 1.12.50

- Count every device that checks for an update: the OTA check asks the site first

### 1.12.49

- Gate against em-dashes in fork-owned files

### 1.12.48

- Study: Anki cloze, rich text, Japanese/Korean support, and a CJK line-wrap fix

### 1.12.47

- Stop copying ThemeTokens onto the render task's stack

### 1.12.46

- The render task takes its stack override again, and the gate can fail

### 1.12.45

- Replace the bank with Mario's 199-puzzle pack, four size tiers

### 1.12.44

- Picross: 10x10 only, asterisk mistakes, auto-marking, key paging

### 1.12.43

- Wallpapers: choose several wallpapers, and let them take turns
- Picross: 321 janko puzzles by permission, and the fork's own artwork dropped
- Minesweeper: tapping a satisfied number chords its neighbours

### 1.12.42

- Wallpapers: hold a tile to preview it, or delete it

### 1.12.41

- Wallpapers: scan a code, pick a photo on your phone, and it is on the reader

### 1.12.40

- Xkcd and Wallpapers stop adding the bezel to a chrome-derived body top (#358)

### 1.12.39

- The catch-up says which comic it is on, and Back stops it (#306)
- Wallpapers: the chosen wallpaper survives an idle-timeout sleep, and the picker stops claiming one that cannot

### 1.12.38

- The chrome reserves the rule it draws, so no screen has to know it exists (#248)

### 1.12.37

- Wallpapers: stop the picker refusing taps while the marker paints

### 1.12.36

- Rebuild the download-failure screen around the book
- Trivia: report a question, filter what you get, and sync the pack (#257)

### 1.12.35

- Wallpapers: six fixes from the first hardware runs

### 1.12.34

- Tell the reader the device is working before it blocks (#306)

### 1.12.33

- Wallpapers: a sleep-screen picker on the device, and a browser to make wallpapers

### 1.12.32

- Move the US-centric toggle out of the device's Settings (#311)

### 1.12.31

- Connections' GET PUZZLES says it is working before it blocks (#244)
- Bound the two wire tokens where the index row is written

### 1.12.30

- Two glance-read icons -- pass arrow + peek eye (#261)
- Derive layout from content top; honest disabled score label (#262)

### 1.12.29

- Make the header band absolute in headerBand, so every screen's is 76
- Trivia: a settings toggle for US-centric questions (#191/#223)
- Draw battleship's waiting capsule solid, not dithered (#243)

### 1.12.28

- Draw the header rule in headerBand, and clear it in Yahtzee
- Keep the reader in place on a full card, and give its band a real shrink ladder (#40, #268)
- Persist Toy Battle & Jaipur record lines; make Toy Battle's HOW IT ENDED tappable
- Move the refusal band between the grid and the key (#293)
- Instapaper: disconnect the account from the reader (with a wipe confirm)

### 1.12.27

- Size 22 snprintf buffers from their formats, and delete the flag that hid them

### 1.12.26

- Three visible fixes -- murdle's refusal band, connect four's lip, the Seeed tile
- Ship the chess pieces' MIT licence and correct Solitaire's attribution
- Back swipe exits Trivia, and a guard so the next app cannot forget
- One type ladder, and every real title measured against the cut that draws it
- Connections: nothing is ever shortened, and nothing is broken that could be shrunk
- nothing changes on your device. Releases are built with the same pinned toolchain every other build here uses, instead of whatever PlatformIO version PyPI published that day, and a tag can no longer be built and published twice at once.

### 1.12.25

- nothing changes on the device. The release build now checks its own output is on disk before packaging it, so the fault that published v1.12.14 and v1.12.15 without a working image cannot reach you silently again.

### 1.12.24

- Settings: CrossPlay's System rows move below CrossPoint's, and the consent line shrinks

### 1.12.23

- Reserve the murdle refusal band so the grid never moves
- The release page now says what changed in this release, and nothing else.

### 1.12.22

- Wt: prune must not delete a tree somebody is working in
- Count a link match, and show the board that ended it (#35, #36)
- Plus 2 changes nothing on the device can see.

### 1.12.21

- Trivia: a blind panel drawn from the local rater, and what it found
- Plus 1 change nothing on the device can see.

### 1.12.20

- Check: --committed works in any argument position
- Trivia: the parts of the difficulty work that outlived the ratings
- Plus 2 changes nothing on the device can see.

### 1.12.19

- The notes list only what a device can see
- Plus 3 changes nothing on the device can see.

### 1.12.18

- Ci: group the pio run invocations, so the stack checks stop depending on order
- Ci: let postgres take longer than 60s, and say why when it does not
- Trivia: a pack the rating run can actually produce
- Forehead: PLACES is geography again
- Instapaper: a fileless row deadlocked its own download
- Marginguard: a folded margin handed to plain setContentMargin() fails a suite
- Review means merge on green; a hold is a card state, not a message
- Board: a sync run that opened a pull request is a card in review
- Autorelease: the token and trigger relationship at the top, and the publish step run under test
- Two firmware builds in the committed gate, in one pio invocation

### 1.12.17

- Ci: clang-format, unit tests and cppcheck run in the fork's own workflow
- The release watcher: the thing that would have noticed
- Readbridge: the running service can be asked which commit it is
- Ci: one release build per tag, and assert both halves of why
- Guard: quotes are stripped before the command is split
- Sync CrossPoint develop (6 commits) and FreeInk SDK
- Build both devices in one pio run, and stop misdescribing why

### 1.12.16

- Capture each device's artefacts before the next build removes them
- Trivia: rate the pack locally, on a scale that means something
- Make the repo presentable: front page, dead links, stale facts
- The release takes the bootloader from the framework package
- Release: the notes live in docs/release-notes.md, so the bump touches no workflow file
- Reading: wrap an article once, not on every page turn
- Autorelease: an emulator rebuild does not count as the tip moving
- Finish the upstream sync: adopt upstream's margin API, merge the SDK fork with Free-Ink main
- The black header band reaches the panel's top row
- Instapaper: parse the article list the API actually sends
- Ci: xteink queues its runs instead of cancelling them, so releases fire
- The device never makes a request of its own to report
- Guard: a write verb counts only as a command word, outside quotes
- The Anki and Instapaper sign-in pages look like CrossPlay, and say what to do
- The upstream sync carries the FreeInk SDK and tells the board when it stops
- Inbox: a desktop layout from 900px, and a fixture to look at it without a passphrase
- Autorelease: a merge that cannot reach a device is not a release
- Board: a re-registration keeps the claim's app id
- Site: the report box is a dialog behind a corner button, not a page
- Devices report on the requests they already make; services post the events
- Heartbeat: the device makes no request of its own for reporting
- The pulse runs on the board, not on GitHub's cron
- Board: a nightly check opens a card if no device heartbeat ever arrives
- Daily heartbeat and crash report to the board (cards 18, 103)
- Assemble the Sticky Playground submission
- A plural and an -ism are the same option twice
- Wt.sh prune drops every merged, clean, idle tree at once

### 1.12.13

**The box around the books icon is gone.** 1.12.12 gave real buttons
an outline so they would look like buttons, and that outline reached
one icon that is not a button.

**BACK works while a book cover is loading**, once the connection is
made. The cover was fetched in a way that read no input at all, so
the screen could not be left. A cover left over from a previously
opened book could also be shown for the wrong one; that is fixed.

**INSTAPAPER works now, from the device, with nothing to set up
first.** Open it, press SYNC, and the screen tells you where to sign
in and shows a code to scan. It could not work before: the address on
that screen pointed at a host that did not exist, and could never
have existed -- it was one level too deep for the certificate the
domain carries, so it would have failed even once created. The
service is live at the corrected address.

**GET BOOKS says when a download finished.** It shows SAVED, the
filename actually written to the card, and which folder it went to.
Before, a finished download looked exactly like one that gave up:
the screen simply vanished. The message waits for five seconds you
could actually have seen it -- the clock does not start until the
page has drawn, and stops while a finger is on the glass.

### 1.12.12

**GET BOOKS: BACK no longer downloads the book.** Pressing back on a
book's page started the download instead of leaving it.

**And tapping a book no longer looks dead.** The page waited for the
cover before drawing anything, so a tap seemed to do nothing until
the picture arrived. It draws first and fills the cover in after.

### 1.12.11

**SUDOKU no longer throws away your saved puzzle.** Opening the
difficulty menu, looking through the levels and coming back to your
own used to leave the game offering a NEW PUZZLE over the board you
were still looking at. Tapping it started fresh and your game was
gone, with nothing asked. Saves already left in that state are
repaired rather than discarded.

Sudoku could also overwrite your game with no tap at all: leaving
the menu while a new puzzle was being generated did not stop it, and
it saved itself over your game a moment later.

**Every page you read costs less.** The reader was preparing the next
page's lettering after each turn and then throwing the work away
before it could be used, twice over. Removing it takes real work off
the moment you turn a page. There is more to find here and the
firmware can now report its own timings, which it previously could
not do in a released build at all.

**HACKER NEWS opens without Wi-Fi.** It used to put the network
picker in front of itself, and backing out of that closed the app --
so the saved-articles shelf, the half that exists for when you have
no signal, could not be reached without a signal. It now opens on
your list with the radio off and only asks for a network when you tap
something that needs one. Four screens that had no way forward now
have one.

**Typographic quotes and dashes no longer vanish.** Text taken from
the internet carries punctuation the fonts do not have, and those
characters were silently dropped, leaving holes mid-sentence.

**WAVELENGTH asks before resuming somebody else's game.** A session
left on the card used to greet a new table with the previous group's
round and score. It now says a game was left unfinished, shows what
it was, and asks whether this is the same group.

**A single press no longer does two things.** Leaving the Wi-Fi
picker registered once as you let go and again in the app underneath,
which is what made Hacker News exit when you cancelled. Nine screens
handed control back that way and fifty-five could receive the stray
press.

### 1.12.10

**A tap can no longer land on a screen you have not seen yet.** The
panel takes up to two seconds to redraw, and until now the new
screen's buttons were already listening underneath the old picture.
A finger resting where the last screen's button was would press
whatever the new one had put there. In Battleship that meant your
winning shot could restart the match while the screen still read
FIRE, and you would never learn you had won. This is fixed for every
game at once, in the layer they all share, rather than one game at a
time.

A tap on a screen that did NOT change still works immediately, so
nothing feels slower: holding to flag a mine and holding to peek in
Wavelength are untouched.

**Two taps that were being read as the wrong answer entirely are
fixed too.** A tap that landed on nothing looked identical to a tap
on empty space, so a menu could read it as "close this" and Murdle
could read it as striking out a clue you never touched.

**LEAVE THE MATCH has moved off the button every game trains you to
press.** On a two-player game it sat exactly where PLAY AGAIN sits,
so the thumb already resting there after the last move would kill the
connection instead of starting the next game.

### 1.12.9

**WAVELENGTH's lock is an ordinary button now.** It used to ask you
to HOLD, without ever saying for how long, and the lock fired while
your finger was still down -- which is how the result screen came to
be drawn underneath the thumb that earned it. One tap locks the
guess, and the reveal appears with your finger already off the glass.

The stray tap that the hold was guarding against is handled by
moving the button instead of timing it: the lock now occupies only
the number column, and the strip below the board is dead space
rather than a smaller target.

### 1.12.8

**WAVELENGTH's result screen no longer disappears behind the thumb
that earned it.** Locking a guess fired while your finger was still
down, the score drew underneath it, and lifting off landed on the
button occupying that exact spot, which moved the game on. The
reveal is the whole point of the round, so this was a round played
and never seen. Four separate play-throughs hit it: the score existed
for under a second and was gone.

**The device asks to be passed on again.** A quick second tap used
to skip past PASS THE DEVICE entirely, which let the same player
give two clues in a row without anyone noticing.

**The dial ignores taps outside it.** Touching the left margin used
to move the guess, so a stray thumb changed a number the table had
agreed on.

**A button that does nothing is no longer shown.** It was tapped in
two separate rounds, did nothing both times, and read as a frozen
device.

All four were fixed once already and lost when two versions of the
game were reconciled. They are verified by name on the shipped
build this time, rather than assumed to have survived.

### 1.12.7

**WAVELENGTH no longer asks a question nobody can answer.** It used
to ask whether the number was nearer one end or the other, after the
table had already committed to a number. In the original game that
bet belongs to the opposing team; this version is co-operative and
has none, so the question had nobody to put it to. It is gone, and
the round scores on distance alone.

**The game now says who is doing what.** It opens by naming the role
rather than telling whoever just picked the device up to pass it on,
and it uses one word for each thing throughout instead of four names
for two roles.

**A round in progress survives being interrupted.** Pressing home,
or letting the device sleep, used to destroy the round, the hidden
number and the session's score. It comes back where you left it now,
with the number still hidden.

**Several ways to lose a round without being told are closed**,
including the one where lifting your thumb off HOLD TO LOCK pressed
the button underneath and dismissed the score before the table had
seen it. Locking a guess needs a deliberate hold, and the buttons
that end or continue a session say which is which.

**Seven spectrum cards a table cannot actually play were removed.**

**Trivia's wrong answers are built properly now.** The engine that
picks them was reading the wrong word as the subject of the
question, so "this musical river" drew from musicals rather than
rivers. **This changes nothing until the question pack itself is
republished** -- the questions live on the SD card, not in the
firmware.

### 1.12.6

**CHESS no longer flashes a wrong board while the computer is
thinking.** After you moved, the board showed a position that was
not yours and not the computer's for about half a second, then
settled on the real one. The engine was working on the very board
being drawn on screen, so what you were shown was the middle of its
search: pieces part-way through moves it was considering and would
take back. It now thinks on its own copy, so between your move and
its reply the board only ever shows the position you played.

**A game of CHESS can end in a draw.** Until now the only endings
were checkmate and stalemate, so a repeated position or a dead
drawn ending simply went on for ever. A position reached three
times is now a draw, and so is a hundred half-moves with no capture
and no pawn move. The board says which one it was rather than just
stopping.

**Taking back a move in a resumed game no longer damages the
board.** Leaving CHESS and coming back, then using TAKE BACK, moved
nothing, silently took away your right to castle and deleted a move
from the score sheet. The save file keeps the position and the
written moves but not what is needed to unwind them, so take-back
now stops at the point you resumed from instead of guessing.

### 1.12.5

**Trivia's wrong answers no longer give the game away**, its em
dashes render as hyphens instead of vanishing mid-word, the front
door was rebuilt, and it now tracks how far through the pack you
are. Your difficulty setting also survives leaving the app.

**If you have used Trivia before, delete `/trivia/pack.dat` from the
SD card.** The questions live in that file, not in the firmware, and
the app keeps whichever pack is already there -- so updating alone
leaves you on the old questions. Delete it and the app fetches the
new one on the next run.

**A WAVELENGTH round in progress now survives leaving the app.**
Pressing the home key mid-round used to destroy the round, the
hidden number and the whole session's score, with no warning and no
way back -- and letting the device fall asleep did the same, because
waking it restarts the firmware. The round is written down as you
play now, so you come back to the dial exactly where it was.

**Its two end-of-session buttons said the opposite of what they
did.** "Finish and see the score" did not finish, and the only way
to actually end a session was a button labelled "start over", which
started nothing and wiped the score without asking. They now say
what they do, and the destructive one looks destructive.

**The games list pages up and down, and stops at the ends.** Swiping
sideways used to page one way and leave the shelf the other, which
meant paging forward off the last page wrapped around to the first
and opened a game you had not chosen. Up is the next page, down is
the previous, the header says which page you are on, and there is no
wrap to fall through.

**A folder also comes back to the page you left it on**, rather than
the page holding whatever you played last -- so browsing to page two
and going away to read no longer drops you somewhere else. And no row
is highlighted any more: nothing on this device can move or open a
highlight, so it was a cursor for something that does not exist.

### 1.12.4

**The games list comes back to the page you left it on.** It used to
reopen on whichever page held the game you last played, which is a
different thing and looked like a fault: browse to page two, go read
a book, come back, and you were somewhere else. It now remembers the
page.

**No row is highlighted any more.** A folder used to open with one
game or app marked, and on APPS that was whichever app you opened
last -- forever. There is no key on this device that can move a
highlight or open one, so it was a cursor for something that does
not exist, and it read as one.

**WAVELENGTH says one thing per name.** It had four names for two
roles, four for one scoring event and three for the guess bar. It is
now CLUE-GIVER, GUESSERS, SIDE CALL and the guess, everywhere. The
front door and the end-of-session summary also used to report the
same session with different numbers -- one counted the round about
to start, the other left out the practice round -- and they now
agree.

**The read-later app's ARCHIVE has moved and can be undone.** It sat
between the two page-turn buttons with no confirmation and no way
back. It is now at the far left, out of the way of paging, and PUT
BACK appears next to SYNC after you use it. A sync that uploads
something now says what it sent instead of reporting only what came
down, the last page of an article no longer says it is the
second-to-last, and an article you finished reopens where you left
it rather than at page one.

**Hacker News' bookmark was backwards.** The bright chip meant NOT
saved. It now says SAVE and SAVED in words, a story whose page will
not load can be kept by its discussion instead, and a swipe pages
the list.

### 1.12.3

**The games list stopped opening the wrong game.** Reaching page 2
or 3 was unreliable and about two attempts in three landed in a game
you had not chosen. The cause was not the key: the folder reopens on
the page holding the game you played last, and nothing said so. It
now marks the row it resumed on, a swipe turns the page, and the
page dots look like the controls they always were.

**Hacker News could open a different article than the one you
tapped.** Switching to SAVED and back left the front page drawing
your saved list under the front-page heading, so a tap opened
whatever sat at that position in the other list. With nothing saved
the same fault read as "nothing to read", which is why it went
unnoticed. Backing out of the Wi-Fi picker also threw you out of the
app; on a device that has never joined a network that made the
saved-articles shelf unreachable.

**Trivia stopped asking you the same question twelve times.** Within
one round nearly every answer was the same, because the chooser
walked forward through a pack stored in category order. It now
starts from a fresh point each time. Quizmaster also gained an exit;
it had none.

**An exact guess in WAVELENGTH now pays 5, not 6**, which is what
every screen already said. Records set before this update were
scored on the old ceiling and have deliberately been left alone. The
round can also be paused now -- Back opens a screen carrying the
scoring table, so "how many points is one off?" no longer costs you
the round -- and abandoning a round is counted and shown to the
table instead of being silent.

**Murdle no longer takes away marks you made.** On a full grid, one
tap could rewrite up to three other squares, two of them answers,
with no undo. A tap now writes its own square and no other, and the
crosses the grid worked out for you are drawn lighter than your own.

**Jaipur's running score was crediting the camel bonus only to
you**, so the strip could say you were ahead while you were behind.

**Connections draws all sixteen tiles at one size.** A word too long
for its tile used to shrink alone, in a grid whose whole premise is
that the sixteen are comparable.

**Get Books says what it is doing while it downloads**, instead of
showing a still screen that was indistinguishable from a hang, and
it no longer loses a book's title when saving it to the card.

### 1.12.2

**Trivia asks whether there is room before it downloads.** The
question pack is about 6 MB, and until now the app wrote it without
checking. On a nearly full card that fails somewhere in the middle,
and the app that suffers is not Trivia: it is Study, whose review
log then cannot be written, and which loses answers rather than
refusing. Trivia now checks first and stops with a message instead,
and it tells you the two cases apart. If the card is genuinely too
small it says how much it needs and how much you have. If the card
would not answer at all it says that instead, rather than pretending
to know.

**A frontlight that fails to start now says so.** It could not
before, which is most of why 1.11.1 and 1.12.0 shipped with a light
that would not turn on: the firmware reported success either way.

### 1.12.1

**The front light works again on the X4 Pro.** If you installed
1.11.1 or 1.12.0, the light stopped turning on: the panel opened,
the sun filled in, the setting remembered you had asked, and nothing
lit up.

**After updating, open the light panel and both switch it on and
raise the brightness.** Those two settings live on the SD card, not
in the firmware, so if you spent a while trying to get the light to
respond, the card may have kept the switch off and the slider near
the bottom from those attempts.
