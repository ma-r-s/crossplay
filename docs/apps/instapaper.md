# Instapaper on the reader

Your Instapaper unread queue, on the device. Articles arrive as text, the
reader remembers where you got to, and ARCHIVE puts one away everywhere.

It works offline once articles are on the card. That is the point of it: the
network is for syncing, not for reading.

## Setting it up, once

1. Open **Apps > INSTAPAPER** and press **SYNC**. The device shows a code and
   a QR.
2. On a phone or a laptop, sign in at **read.ma-r-s.com** with your Instapaper
   account, then scan the QR (or type the code).
3. The device asks **IS THIS YOU?** and shows the account name. Press the pill
   only if the name is yours.

Nothing is stored on the device until you press that pill. If a code you did
not ask for shows somebody else's name, press BACK: that is a stranger trying
to pair their account to your reader, and it fails.

The code lasts five minutes. Press SYNC again for a fresh one.

## Reading

The queue lists your unread articles, newest first. Each row shows the title,
how long it takes to read, and where it came from. A row that has been started
shows how far in you are: that is the point you would resume at, which is one
page behind the last page you looked at.

The two side keys page the LIST when the queue is longer than the screen. They
do nothing on a queue that already fits, because there is nowhere to page to.
Articles are opened by tapping; there is no cursor, and no key to move one --
the X4 Pro has no Confirm button.

- Tap a row to open it. The tick beside a row archives that article without
  opening it.
- **NEW** / **OLD** beside SYNC flips the list between newest and oldest first.
- An article uses the book reader's own settings: font, size, margins,
  orientation and anti-aliasing. Change them in **Settings > Reader**.
- Turn pages with the side keys, by tapping the left or right of the page, or
  by swiping up and down.
- Tap the middle of the page for the article's source, your progress and the
  battery, with **BACK TO LIST** and **ARCHIVE** below. Tap again to hide them.
- The last page offers **ARCHIVE & NEXT**, which puts the article away and opens
  the next one.
- **ARCHIVE** puts the article away: it leaves your unread list everywhere, the
  same as archiving it in any other Instapaper client.
- **PUT BACK** appears beside SYNC once you archive something, and takes it
  back. It is there until the next sync carries the archive up, or until you
  open another article, which ARCHIVE & NEXT does at once. After that, undo it
  from the Instapaper website or app.
- **BACK** leaves the article where you are. Your position syncs up on the next
  SYNC, so the phone picks up where the reader left off, and the other way
  round. Opening an article without turning a page leaves its position alone.
- Leave the app or put the reader to sleep mid-article and it opens there again.

The reader holds the newest 120 articles. Older ones stay in your account; they
are simply not on the card.

## What syncing does

Both directions, in one press:

- **Up**: how far you have read, and anything you archived.
- **Down**: new articles, changed titles, anything archived or deleted
  elsewhere, and how far you read on another device.

A sync takes seconds. It ends on a screen that says what went each way: what
it sent up (archives, reading positions) and what came down. A sync with
nothing to send says only what came down.

Articles come 25 at a time, and one press keeps going until they are all down.
If it stops partway, the last screen says why; press SYNC again for the rest.

SYNC joins a Wi-Fi network you have saved by itself. The list of networks opens
only when none of them answers. BACK stops it while it is connecting.

## Disconnecting

The account icon sits on the queue's footer, beside SYNC. It opens a screen that
names who is signed in and asks **DISCONNECT?**. Disconnecting signs the reader
out of Instapaper AND deletes every article saved on the card -- it leaves the
app exactly as it was before you paired, so the next SYNC starts pairing again.
It is never a single tap: the safe answer, **KEEP IT**, is the wide button a
thumb lands on, and **DISCONNECT** is a smaller one set apart above it, so a
stray tap costs a glance rather than your reading list. Your articles stay in
your Instapaper account; only the copies on this reader are removed. The screen
says the exact number it will delete before you tap.

## When something is not right

**"NOT SHOWABLE HERE"** -- the article is written in a script this reader has
no letters for. Chinese, Japanese, Arabic, Greek and Cyrillic articles all land
here. The text is on the card; the panel's reading face simply cannot draw it.

**"n Instapaper could not prepare"** -- Instapaper itself could not produce a
text version of that page. It is usually a PDF, a video, or a page that needs a
login. Nothing is wrong with the reader.

**"NOT ON THE CARD"** -- the article's text did not finish downloading. Sync
again; it is picked up automatically.

**"This reader was unpaired"** -- somebody removed it on read.ma-r-s.com, or
the account was reconnected. Press SYNC and pair again.

## What it will not do

- **Delete.** Nothing here can delete a bookmark, on purpose. ARCHIVE is the
  only write this app makes, and it is reversible.
- **Star, folders, highlights, or saving new URLs.** The reader reads and
  archives. Everything else is what the phone and the browser extension are
  for.

## Where things are

- On the card: `/.crosspoint/instapaper/` -- a tab-separated `index.tsv` you
  can read in any text editor, one `a<id>.txt` per article, and `.bridge`
  holding the pairing token and the account name. Deleting that folder resets
  the app; deleting `.bridge` alone unpairs it. The account icon on the queue
  does the whole reset from the reader itself -- it removes the folder and, when
  online, tells the service to forget this reader too.
- The service: `server/read-bridge/` in this repo, and its design in
  [instapaper-plan.md](instapaper-plan.md).

### The two token columns are the bridge's rule, not the device's

`index.tsv` has two columns that are neither numbers nor free text: `hash` (
Instapaper's own, relayed verbatim by the bridge) and `sha` (the bridge's
`sha256(text).hexdigest()[:16]`). Both are **alphanumerics only, 32 at most**,
and that bound is set on the service side: `UserStore.article_path` in
`server/read-bridge/bridge/store.py` files every article under
`"".join(c for c in hash if c.isalnum())[:32] + ".txt"`, so 32 alphanumerics
is the key the bridge itself holds. Anything longer names no file at either
end.

The device applies that rule with `instapaper::sanitizeToken`, and applies it
at **every write** -- the index row, and the `/api/article/<id>/<hash>` path
the downloader builds -- rather than once where the sync response is parsed.
The reason is what the old code did: the writer inherited the bound from the
reader, put both raw strings through one `char[160]`, and a hash with a tab in
it shifted every column after it. A short row is a corrupted row here, because
this index *is* the sync protocol. If a column is ever added, bound it where
it is written.
