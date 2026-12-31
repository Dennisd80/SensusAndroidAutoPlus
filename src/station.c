/* station.c - a trial, only with station_log = 1 in settings.txt: how does the car name the station that its radio plays, and how is its radio told to go to the next one? The unit's programs call each other through shared memory: each
 * has a queue for what it is asked, up to forty of them, with a list of whose they are, and there is one more for what they tell the unit's menu, HMIManager. The last one that was said stays
 * there until the next. While the car's own sound plays all of this is looked at a thousand times a second, and the log gets who is asked which function, and what the radio is asked and answers.
 * So a drive with the radio on, with the buttons on the wheel and on the radio's own page, shows which call belongs to a button and where the station's name is to be read.
 * Nothing is ever written there, and nobody is asked for anything.
 *
 * Of the radio's program the words and the texts are written down, as these are stations. Of all others only the numbers of the functions, the names of what they tell the menu
 * and a number told with it, and how a text looks, with letters as x and digits as 0: there may be names, streets and numbers of people in them.
 *
 * That all queues can be opened to be read is from Michael Schlatter Tao's pull request 61; how a question, its answer and what is told to the menu are laid out, and that they stay, is from
 * SensusCarPlay by klusekP (src/wheel.h, src/tiles.h). Both GPL-3.0; the code is our own.
 *   UI_FUNCDB_SHAREDINFO_MEMORY, behind its size: +80 how many programs, +88 + 128 * i the name of number i
 *   UI_FUNCDB_QUEUE_FUNCTION_ii, behind its size: +0 room, +4 written, +8 read, +c state (0 free, 1 asked, 4 answered), +10 the function, with the program's number in its upper half, and its
 *     values. An answer has the first of its values there instead
 *   UI_FUNCDB_QUEUE_EVENT, the same, but from +10 on what is told, one after the other: the program's name and the event's, each its length and 16-bit letters filled up to four bytes; 0; what
 *     follows: 0 nothing, 1 a number, 3 a text */
#include "unit.h"
#include "../ihu/thread.h"

#define PLACES 40
#define BYTES 0x10410u                                 /* each queue */
#define KEPT 96                                        /* so many words of a question or an answer are looked at */
#define HEAD 64                                        /* of what is told to the menu, to see that it is new */
#define TOLD 900                                       /* so many lines in one run */
#define KEYS 1024

static const volatile u32 *place[PLACES], *events, *list;
static char name[PLACES][20];
static u8 radio[PLACES];
static int there, lines;
static volatile u32 wanted;                            /* when the car's own sound was last seen to play */
static volatile int source, begun;

static const volatile u32 *memory(const wchar_t *w, u32 bytes)      /* 0 if nobody has made it. Behind its size */
{
  HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, 4 /* PAGE_READWRITE, as it was made */, 0, bytes, w);
  DWORD e = GetLastError();
  if (!h) return 0;
  const volatile u32 *p = e == 183 /* it was there already */ ? MapViewOfFile(h, 4 /* only to be read */, 0, 0, 0) : 0;
  if (!p) CloseHandle(h);
  return p ? p + 1 : 0;
}

static int has(const char *t, const char *part) { for (; *t; t++) { int k = 0; while (part[k] && t[k] == part[k]) k++; if (!part[k]) return 1; } return 0; }

static void names(void)                                /* the list may grow for some time after the unit's start */
{
  static int known;
  char t[900];
  if (!list && !(list = memory(L"UI_FUNCDB_SHAREDINFO_MEMORY", 0x100))) return;
  int n = (int)list[0x80 / 4], o = 0, most = ((int)list[-1] - 0x88) / 128;
  if (n > most) n = most;
  if (n > PLACES) n = PLACES;
  if (n <= known) return;
  for (int i = known; i < n; i++) {
    const volatile WORD *w = (const volatile WORD *)list + (0x88 + 128 * i) / 2;
    int k = 0;
    for (; k < 19 && w[k] > 32 && w[k] < 127; k++) name[i][k] = (char)w[k];
    name[i][k] = 0;
    radio[i] = (u8)(has(name[i], "RADIO") || has(name[i], "TUNER") || has(name[i], "DAB") || has(name[i], "AMFM"));
  }
  known = n;
  for (int i = 0; i < n && o < (int)sizeof t - 40; i++) o += fmt(t + o, (int)sizeof t - o, "%s%d %s%s", i ? ", " : "", i, name[i], radio[i] ? " (the radio)" : "");
  LOG("[station] the car's programs: %s", t);
}

static void attach(void)
{
  for (int i = 0; i < PLACES; i++) {
    wchar_t w[48];
    if (place[i]) continue;
    wsprintfW(w, L"UI_FUNCDB_QUEUE_FUNCTION_%02d", i);
    there += (place[i] = memory(w, BYTES)) != 0;
  }
  if (!events) events = memory(L"UI_FUNCDB_QUEUE_EVENT", 0x100);
}

/* what a letter or a digit is told as; 0: this is no part of a text */
static char shape(u32 c, int plain)
{
  if (plain && c >= ' ' && c < 127) return (char)c;
  return c >= 'A' && c <= 'Z' ? 'X' : c >= 'a' && c <= 'z' ? 'x' : c >= '0' && c <= '9' ? '0' : c >= ' ' && c < 127 ? (char)c : c >= 0xA1 && c < 0x250 ? 'x' : 0;
}

static int texts(const u32 *m, u32 words, int plain, char *out, int cap)      /* the texts of 16-bit letters in it, with the byte that each begins at */
{
  int o = 0;
  u32 n = words * 2;
  const WORD *w = (const WORD *)m;
  out[0] = 0;
  for (u32 at = 0; at < n; ) {
    char t[41];
    u32 k = 0, sense = 0, from = at;
    for (; at < n; at++) {
      char c = shape(w[at], plain);
      if (!c) break;
      if (k < 40) t[k] = c;
      k++; sense += (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    }
    t[k < 40 ? k : 40] = 0;
    if (k >= 3 && sense * 2 >= k && o < cap - 60) o += fmt(out + o, cap - o, "%s%u \"%s\"", o ? ", " : "", from * 2, t);
    at++;
  }
  return o;
}

/* How often the same thing goes to the log: three times, and then only if it was quiet for a second and a half, as between two presses of a button. What comes every second is so left out */
static struct { u32 what, seen; int n; } keys[KEYS];
static int worth(u32 what, int most)
{
  u32 now = GetTickCount();
  int k = (int)(what % KEYS);
  for (int i = 0; i < KEYS; i++, k = (k + 1) % KEYS) {
    if (keys[k].n && keys[k].what != what) continue;
    int quiet = now - keys[k].seen > 1500;
    if (!keys[k].n) keys[k].what = what;
    keys[k].seen = now;
    if (lines >= TOLD || keys[k].n >= most || (keys[k].n >= 3 && !quiet)) return 0;
    keys[k].n++; lines++;
    if (lines == TOLD) LOG("[station] enough for this run");
    return 1;
  }
  return 0;
}
static u32 sum(const u32 *m, u32 n, u32 s) { for (u32 i = 0; i < n; i++) s = (s ^ m[i]) * 0x01000193u; return s; }

static void row(const u32 *m, u32 n, char *out, int cap) { int o = 0; out[0] = 0; for (u32 i = 0; i < n && o < cap - 12; i++) o += fmt(out + o, cap - o, "%s%x", i ? " " : "", m[i]); }

static void look(int i)
{
  static struct { u32 word, state, asked, answer; } was[PLACES];
  static u32 m[KEPT];
  static char t[700], v[420];
  const volatile u32 *q = place[i];
  u32 state = q[3], n = q[1] / 4, word = (q[4] * 31 ^ q[5]) * 31 ^ q[6];      /* a button is told twice, down and up: the same function with another value */
  if (word == was[i].word && state == was[i].state) return;
  if (!n || n > KEPT) n = n ? KEPT : radio[i] ? KEPT : 8;
  for (u32 k = 0; k < n; k++) m[k] = q[4 + k];         /* first of all: the next one may follow within a millisecond */
  int asked = state ? state == 1 || state == 2 : m[0] >> 16 != 0, fresh = word != was[i].word || (asked && state && !was[i].state);
  was[i].word = word; was[i].state = state;
  if (asked) {
    if (!fresh || !(m[0] >> 16)) return;
    was[i].asked = m[0];
    if (radio[i]) {
      u32 k = q[1] / 4 && q[1] / 4 < 24 ? q[1] / 4 : 12;
      if (!worth(sum(m, k < n ? k : n, 0x811C9DC5u), 40)) return;
      row(m + 1, (k < n ? k : n) - 1, v, sizeof v); texts(m, k < n ? k : n, 1, t, sizeof t);
      LOG("[station] %s (%d) is asked %x: %s%s%s", name[i], i, m[0], v, t[0] ? "; " : "", t);
    } else if (worth(m[0] * 31 + (u32)i, 12)) LOG("[station] %s (%d) is asked %x", name[i], i, m[0]);
    return;
  }
  if (i == 14) return;                                 /* the driver display: turns, most of them ours */
  int o = texts(m, n, radio[i], t, sizeof t);
  u32 s = sum(m, n, (u32)i);
  if (s == was[i].answer) return;
  was[i].answer = s;
  if (radio[i]) {
    if (!worth(s, 3)) return;
    row(m, n < 40 ? n : 40, v, sizeof v);
    LOG("[station] %s (%d) answers %x with %u bytes: %s%s%s", name[i], i, was[i].asked, n * 4, v, o ? "; " : "", t);
  } else if (o) {
    u32 looks = was[i].asked;
    for (const char *c = t; *c; c++) looks = (looks ^ (u8)*c) * 0x01000193u;
    if (worth(looks, 1)) LOG("[station] %s (%d) answers %x with %u bytes: %s", name[i], i, was[i].asked, n * 4, t);
  }
}

static u32 word_of(const u32 *m, u32 at, u32 n, char *to, u32 cap)      /* a name of letters and digits, as it is told: the words that it takes, 0: it is none */
{
  u32 len = at < n ? m[at] : 0, words = (len * 2 + 3) / 4;
  if (!len || len >= cap || at + 1 + words > n) return 0;
  for (u32 i = 0; i < len; i++) { u32 c = m[at + 1 + i / 2] >> (i & 1) * 16 & 0xFFFF; if (c <= 32 || c >= 127) return 0; to[i] = (char)c; }
  to[len] = 0;
  return 1 + words;
}
static void listen(void)                               /* what is told to the menu */
{
  static u32 before[HEAD], m[HEAD * 6], last_written, last[24];
  static char t[200];
  u32 written = events[1] / 4, n = written, old = last_written < written ? last_written : 0;
  int same = written <= last_written;
  for (u32 i = 0; i < HEAD; i++) { m[i] = events[4 + i]; if (m[i] != before[i]) { before[i] = m[i]; same = 0; } }
  last_written = written;
  if (same) return;
  if (!n || n > HEAD * 6) n = n ? HEAD * 6 : HEAD;
  for (u32 i = HEAD; i < n; i++) m[i] = events[4 + i];
  u32 at = 0;
  for (int k = 0; k < 24 && at < n; k++) {
    char who[40], what[64];
    u32 a = word_of(m, at, n, who, sizeof who), b = a ? word_of(m, at + a, n, what, sizeof what) : 0, from = at + a + b;
    if (!b || from + 2 > n || m[from]) return;
    u32 kind = m[from + 1], end = from + 2 + (kind == 1), key = sum(m + at, a + b, 7), len = 0;
    if (kind == 3) { if (end >= n) return; len = m[end]; if (len > 400) return; end += 1 + (len * 2 + 3) / 4; }
    if (end > n) end = n;
    u32 all = sum(m + at, end - at, 11), mine = 0;
    for (char *c = who; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
    mine = has(who, "RADIO") || has(who, "TUNER") || has(who, "DAB") || has(who, "AMFM");
    at = end;
    if (last[k] == all && (!written || at <= old)) continue;      /* it is still the one from before */
    last[k] = all;
    if (!worth(mine ? all : key, 12)) continue;
    if (kind == 3) texts(m + from + 3, end - from - 3, (int)mine, t, sizeof t);
    if (kind == 1) fmt(t, sizeof t, "%x", m[from + 2]);
    LOG("[station] %s tells the menu: %s %s", who, what, kind == 1 || kind == 3 ? t : "");
  }
}

static DWORD watch(void *unused)
{
  u32 at = 0;
  (void)unused;
  Sleep(3000);                                         /* the unit starts, or changes over */
  attach();
  LOG("[station] a trial: %d places are looked at while the car's own sound plays, to find where it names the station and how it goes to the next%s", there, events ? "" : "; what is told to the menu is not there");
  names();
  for (;;) {
    u32 now = GetTickCount();
    if (now - __atomic_load_n(&wanted, __ATOMIC_ACQUIRE) > 1500 || lines >= TOLD) { Sleep(200); continue; }
    if (now - at > 5000) { static int src; at = now; attach(); names(); if (src != source) { src = source; LOG("[station] the car plays its source %x", src); } }
    for (int i = 0; i < PLACES; i++) if (place[i]) look(i);
    if (events) listen();
    Sleep(1);
  }
  return 0;
}

void station_look(int s)                               /* from the thread that knows the source, again and again while it is the car's own */
{
  if (!g_set.station_log || old_unit()) return;
  source = s;
  __atomic_store_n(&wanted, GetTickCount(), __ATOMIC_RELEASE);
  if (!begun) { begun = 1; thread_start("station", watch, 0, 65536, 150); }
}
