// Word of mouth's photo row (card #824). Mario asked twice for the photos to be
// ONE row that moves by itself and never makes the page longer; a three-column
// grid that grew a row per three photos was built anyway and stopped only
// mid-ship. This pins both halves: the row's arithmetic in said.js, and the
// stylesheet keeping .said-photos a single flex row at every width.
//
//   node host-tests/site/said_fn.js <repo root>
const fs = require("fs");
const path = require("path");
const root = process.argv[2];
const src = fs.readFileSync(path.join(root, "site/assets/said.js"), "utf8");
const css = fs.readFileSync(path.join(root, "site/styles.css"), "utf8");
const html = fs.readFileSync(path.join(root, "site/index.html"), "utf8");

let failed = 0;
function check(label, got, want) {
  const g = JSON.stringify(got);
  const w = JSON.stringify(want);
  if (g === w) console.log("  ok   " + label);
  else {
    failed++;
    console.log("  FAIL " + label + " (got " + g + ", wanted " + w + ")");
  }
}

// Load the file the page loads, with no document: it must define the step
// function and touch nothing else.
const window = {};
new Function("window", "document", src)(window, undefined);
const next = window.crossplaySaidNext;
check("said.js defines crossplaySaidNext", typeof next, "function");

// Ten photos, each 400px apart, so one full set is 4000px. The copy of the
// first photo sits at 4000 and the copy of the second at 4400.
const step = 400, loop = 4000;
const home = window.crossplaySaidHome;
check("from the first photo it moves to the second", next(0, step, loop), { from: 0, to: 400 });
check("from the last real photo it moves onto the copy of the first", next(3600, step, loop), { from: 3600, to: 4000 });
// On a phone the real first photo has padding to its left where its copy has
// the last photo peeking in, so a jump between those two would show.
check("on the copy of the first it does NOT jump: glides on to the copy of the second", next(4000, step, loop), { from: 4000, to: 4400 });
check("on the copy of the second it jumps back to the real second, then moves on", next(4400, step, loop), { from: 400, to: 800 });
check("a hand that left it deep in the copies is brought back first", next(5200, step, loop), { from: 1200, to: 1600 });
check("a hand that left it between photos goes to the next whole one", next(530, step, loop), { from: 530, to: 800 });
check("sub-pixel rounding at the jump point still jumps", next(4399.5, step, loop), { from: 399.5, to: 800 });
check("no layout yet (zero step) does nothing", next(0, 0, 0), null);
check("one set narrower than a step does nothing", next(0, 400, 100), null);
check("a hand resting on the copy of the first is left there", home(4000, step, loop), 4000);
check("a hand resting on the copy of the third is put on the real third", home(4800, step, loop), 800);

// Every position the row can be told to go to is a whole photo no further
// than the copy of the second: a run of ticks never walks off the end.
let at = 0;
let worst = 0;
for (let i = 0; i < 100; i++) {
  const n = next(at, step, loop);
  worst = Math.max(worst, n.to);
  at = n.to;
}
check("a hundred ticks never go past the copy of the second photo", worst, loop + step);

// The stylesheet half. The row's own rule must be a flex row, and nothing may
// turn it back into a grid at any width.
function rules(selector) {
  // Comments go first: a comment above a rule is prose, and its commas would
  // otherwise split the selector it sits on top of into unrecognisable pieces.
  const bare = css.replace(/\/\*[\s\S]*?\*\//g, "");
  const out = [];
  const re = /([^{}]+)\{([^{}]*)\}/g;
  let m;
  while ((m = re.exec(bare))) {
    const sels = m[1].split(",").map((s) => s.trim());
    if (sels.includes(selector)) out.push(m[2]);
  }
  return out;
}
const row = rules(".said-photos");
check(".said-photos has rules", row.length > 0, true);
check(
  ".said-photos is a flex row",
  row.some((b) => /display:\s*flex/.test(b)),
  true,
);
check(
  ".said-photos never becomes a grid",
  row.some((b) => /display:\s*grid|grid-template/.test(b)),
  false,
);
check(
  ".said-photos scrolls sideways, not down",
  row.some((b) => /overflow-x:\s*auto/.test(b)),
  true,
);
check(
  ".said-photos never wraps",
  row.some((b) => /flex-wrap:\s*wrap/.test(b)),
  false,
);
check(
  "index.html loads said.js",
  /<script src="assets\/said\.js"><\/script>/.test(html),
  true,
);

console.log(failed ? `said_fn: ${failed} failed` : "said_fn: all passed");
process.exit(failed ? 1 : 0);
