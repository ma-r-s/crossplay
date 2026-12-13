// Word of mouth: the photo row moves on by itself, one photo at a time, and
// never runs out. The photos are followed by a hidden copy of themselves, so
// the row glides on from the last photo into the copies, and once it rests on
// the copy of the SECOND photo it jumps back to the real second one. That jump
// cannot be seen because the two have the same neighbours on both sides. The
// copy of the first would not do: on a phone the real first photo has empty
// padding to its left where its copy has the last photo peeking in.
//
// It stops while a pointer is over it, while it holds focus, for a while after
// anyone swipes it, while it is off screen and while the tab is hidden, and it
// never starts for a visitor who asked for reduced motion. Without this file
// the row is still one row, swiped by hand.
(function () {
  // `step` is one photo and its gap; `loop` is the width of one full set of
  // photos. Both are pure, so host-tests/site/said_fn.js can check them.
  //
  // The same view on the real photos: from the copy of the second photo on,
  // one set back; anywhere before that, where it is.
  function saidHome(scrollLeft, step, loop) {
    return scrollLeft >= loop + step - 1 ? scrollLeft - loop : scrollLeft;
  }
  // One tick: jump to `from` first (instantly), then glide to `to`.
  function saidNext(scrollLeft, step, loop) {
    if (!(step > 0) || !(loop >= step)) return null;
    const from = saidHome(scrollLeft, step, loop);
    const at = Math.round(from / step);
    return { from: from, to: (at + 1) * step };
  }
  window.crossplaySaidHome = saidHome;
  window.crossplaySaidNext = saidNext;

  if (typeof document === "undefined" || !document.querySelector) return;
  const row = document.querySelector(".said-photos");
  if (!row) return;
  const reduce =
    window.matchMedia &&
    window.matchMedia("(prefers-reduced-motion: reduce)").matches;
  if (reduce) return;

  const originals = Array.prototype.slice.call(row.children);
  if (originals.length < 2) return;
  originals.forEach(function (fig) {
    const copy = fig.cloneNode(true);
    copy.setAttribute("aria-hidden", "true");
    copy.inert = true;
    copy.querySelectorAll("img").forEach(function (img) {
      img.alt = "";
    });
    copy.querySelectorAll("a").forEach(function (a) {
      a.tabIndex = -1;
    });
    row.appendChild(copy);
  });
  const firstCopy = row.children[originals.length];

  const EVERY_MS = 4000;
  const QUIET_AFTER_TOUCH_MS = 8000;
  let hovered = false;
  let focused = false;
  let touchedAt = 0;
  let onScreen = false;

  function measure() {
    return {
      step: originals[1].offsetLeft - originals[0].offsetLeft,
      loop: firstCopy.offsetLeft - originals[0].offsetLeft,
    };
  }

  function tick() {
    if (hovered || focused || !onScreen || document.hidden) return;
    if (Date.now() - touchedAt < QUIET_AFTER_TOUCH_MS) return;
    const m = measure();
    const next = saidNext(row.scrollLeft, m.step, m.loop);
    if (!next) return;
    if (next.from !== row.scrollLeft)
      row.scrollTo({ left: next.from, behavior: "instant" });
    row.scrollTo({ left: next.to, behavior: "smooth" });
  }

  // A hand that swiped into the copies is put back on the originals once it
  // lets go, so swiping on never reaches an end either.
  function settle() {
    const m = measure();
    if (!(m.step > 0) || !(m.loop >= m.step)) return;
    const home = saidHome(row.scrollLeft, m.step, m.loop);
    if (home !== row.scrollLeft) row.scrollTo({ left: home, behavior: "instant" });
  }

  row.addEventListener("pointerenter", function (e) {
    if (e.pointerType === "mouse") hovered = true;
  });
  row.addEventListener("pointerleave", function () {
    hovered = false;
  });
  row.addEventListener("focusin", function () {
    focused = true;
  });
  row.addEventListener("focusout", function () {
    focused = false;
  });
  ["pointerdown", "touchstart", "wheel"].forEach(function (type) {
    row.addEventListener(
      type,
      function () {
        touchedAt = Date.now();
      },
      { passive: true },
    );
  });
  let settleTimer = 0;
  row.addEventListener(
    "scroll",
    function () {
      clearTimeout(settleTimer);
      settleTimer = setTimeout(settle, 200);
    },
    { passive: true },
  );

  if ("IntersectionObserver" in window) {
    new IntersectionObserver(
      function (entries) {
        onScreen = entries[entries.length - 1].isIntersecting;
      },
      { threshold: 0.25 },
    ).observe(row);
  } else {
    onScreen = true;
  }
  setInterval(tick, EVERY_MS);
})();
