#include <cstdio>
#include <cstring>

#include "../../src/apps_local/pomodoro/PomodoroCore.h"

using namespace pomodoro;

static int checks = 0, failures = 0;
#define CHECK(c)                                  \
  do {                                            \
    ++checks;                                     \
    if (!(c)) {                                   \
      ++failures;                                 \
      printf("FAIL line %d: %s\n", __LINE__, #c); \
    }                                             \
  } while (0)

static void entry() {
  Entry e;
  e.select(Field::Minutes);
  e.digit(2);
  e.digit(5);
  CHECK(e.value[1] == 25 && e.seconds() == 1500);
  e.digit(7);  // shifts: 57
  CHECK(e.value[1] == 57);
  e.backspace();  // lone tens digit
  CHECK(e.value[1] == 50);
  e.digit(3);  // completes it
  CHECK(e.value[1] == 53);
  e.backspace();
  e.backspace();  // second DEL clears
  CHECK(e.value[1] == 0);
  e.digit(9);
  e.clear();
  CHECK(e.value[1] == 0 && e.replace);
  e.select(Field::Hours);
  e.digit(1);
  e.select(Field::Seconds);
  e.digit(3);
  e.digit(0);
  CHECK(e.seconds() == 3600 + 30);
  // 90 minutes rolls over to the same length; the maximum is capped.
  Entry m;
  m.select(Field::Minutes);
  m.digit(9);
  m.digit(0);
  CHECK(m.seconds() == 5400);
  Entry big;
  big.value[0] = 99;
  big.value[1] = 99;
  big.value[2] = 99;
  CHECK(big.seconds() == MAX_SECONDS);
  Entry s;
  s.setSeconds(3725);
  CHECK(s.value[0] == 1 && s.value[1] == 2 && s.value[2] == 5);
}

static void timer() {
  Timer t;
  t.start(60, 1000);
  CHECK(t.remainingMs(1000) == 60000);
  CHECK(t.remainingMs(31000) == 30000);
  CHECK(!t.finished(60999));
  CHECK(t.finished(61000) && t.remainingMs(99999) == 0);
  // Pause freezes it; resume continues from there.
  t.pause(31000);
  CHECK(t.remainingMs(500000) == 30000 && !t.finished(500000));
  t.resume(600000);
  CHECK(t.remainingMs(610000) == 20000);
  // The millisecond counter wraps mid-session.
  Timer w;
  w.start(10, 0xFFFFFFFFu - 3000u);
  CHECK(w.remainingMs(2000) == 5000 - 1);  // 3000 + 2001 ms elapsed
  CHECK(w.finished(7000));
}

static void display() {
  CHECK(displaySeconds(60000) == 60);
  CHECK(displaySeconds(59999) == 60);  // rounds up, so it never shows 0 early
  CHECK(displaySeconds(55001) == 60);
  CHECK(displaySeconds(55000) == 55);
  CHECK(displaySeconds(1) == 5);
  CHECK(displaySeconds(0) == 0);
  Timer t;
  t.start(12, 0);
  CHECK(t.shownSeconds(0) == 12);     // capped at the session length
  CHECK(t.shownSeconds(1500) == 12);  // 10.5 s left rounds up to 15; the cap holds it at 12
  CHECK(t.shownSeconds(2000) == 10);
  char b[16];
  formatClock(b, sizeof b, 1500);
  CHECK(!strcmp(b, "25:00"));
  formatClock(b, sizeof b, 65);
  CHECK(!strcmp(b, "01:05"));
  formatClock(b, sizeof b, 3600 + 5 * 60 + 7);
  CHECK(!strcmp(b, "1:05:07"));
  formatClock(b, sizeof b, MAX_SECONDS);
  CHECK(!strcmp(b, "99:59:59"));
}

static void ring() {
  CHECK(ringSegmentsLeft(1500, 1500, 12) == 12);      // full at the start
  CHECK(ringSegmentsLeft(1500 - 1, 1500, 12) == 12);  // a started segment stays lit
  CHECK(ringSegmentsLeft(1375, 1500, 12) == 11);      // under 125 s used: 11 left
  CHECK(ringSegmentsLeft(750, 1500, 12) == 6);
  CHECK(ringSegmentsLeft(1, 1500, 12) == 1);
  CHECK(ringSegmentsLeft(0, 1500, 12) == 0);
  CHECK(ringSegmentsLeft(5, 0, 12) == 0);         // no session, nothing lit
  CHECK(ringSegmentsLeft(9999, 1500, 12) == 12);  // never more than the ring holds
}

static void alarm() {
  CHECK(alarmToneHz(0) == 1319 && alarmToneHz(149) == 1319);
  CHECK(alarmToneHz(150) == 0 && alarmToneHz(249) == 0);
  CHECK(alarmToneHz(300) == 1319);
  CHECK(alarmToneHz(600) == 1568);
  CHECK(alarmToneHz(800) == 0 && alarmToneHz(1999) == 0);
  CHECK(alarmToneHz(2000) == 1319);  // the cycle repeats
  CHECK(alarmToneHz(ALARM_MAX_MS - 2000) == 1319);
  CHECK(alarmToneHz(ALARM_MAX_MS) == 0 && alarmToneHz(ALARM_MAX_MS + 2000) == 0);
  CHECK(alarmToneHz(0xFFFFFFFFu) == 0);
}

int main() {
  entry();
  timer();
  display();
  ring();
  alarm();
  printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
