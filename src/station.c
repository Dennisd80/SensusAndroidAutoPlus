/* station.c - a trial: does the car tell anywhere which station of its radio plays? The unit's programs call each other over queues in shared memory, up to forty of them, and what was said last stays
 * there until the next call (hud.c speaks to one of them). While the car's own sound plays these are looked at, and what is like a text goes to the log: where it was, and what it looks
 * like, with letters as x and digits as 0, as there may be names and numbers of people in it. So one drive with the radio on says where the station's name is to be read.
 * Nothing is ever written there, and nobody is asked for anything. That all forty can be opened to be read is from Michael Schlatter Tao's pull request 61 (GPL-3.0). */
#include "unit.h"

#define PLACES 40
#define BYTES 0x10410u                                 /* each: five words about the message, then the message */
#define LOOKED 1024                                    /* so many words of it */
#define TOLD 160                                       /* so many lines in one run */

static const volatile u32 *place[PLACES];
static u32 last_sum[PLACES], said[TOLD];
static int said_n, there;

static void attach(void)
{
  for (int i = 0; i < PLACES; i++) {
    wchar_t w[48];
    wsprintfW(w, L"UI_FUNCDB_QUEUE_FUNCTION_%02d", i);
    HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, 4 /* PAGE_READWRITE, as it was made */, 0, BYTES, w);
    DWORD e = GetLastError();
    if (!h) continue;
    if (e == 183 /* it was there already */) { place[i] = MapViewOfFile(h, 4 /* only to be read */, 0, 0, BYTES); there += place[i] != 0; }
    CloseHandle(h);
  }
  LOG("[station] a trial: %d places are looked at while the car's own sound plays, to find where it names the station", there);
}

/* what a letter or a digit is told as; 0: this is no part of a text */
static char shape(u32 c) { return c >= 'A' && c <= 'Z' ? 'X' : c >= 'a' && c <= 'z' ? 'x' : c >= '0' && c <= '9' ? '0' : c >= ' ' && c < 127 ? (char)c : c >= 0xA1 && c < 0x250 ? 'x' : 0; }

static int texts(const u8 *b, u32 n, int wide, char *out, int cap)      /* the longer texts in it, with the byte that each begins at */
{
  int o = 0;
  u32 step = wide ? 2 : 1, least = wide ? 3 : 6;
  for (u32 at = 0; at + step <= n; ) {
    char t[41];
    u32 k = 0, sense = 0, from = at;
    for (; at + step <= n; at += step) {
      char c = shape(wide ? b[at] | (u32)b[at + 1] << 8 : b[at] < 127 ? b[at] : 0);
      if (!c) break;
      if (k < 40) t[k] = c;
      k++; sense += c == 'x' || c == 'X' || c == '0';
    }
    t[k < 40 ? k : 40] = 0;
    if (k >= least && sense * 2 >= k && o < cap - 60) o += fmt(out + o, cap - o, "%s%s%u \"%s\"", o ? ", " : "", wide ? "" : "narrow ", from, t);
    at += step;
  }
  return o;
}

void station_look(int source)                          /* from the thread that knows the source, five times a second: a fifth of the places each time */
{
  static u32 since, m[LOOKED];
  static int ready, turn;
  static char t[420];
  if (old_unit() || said_n >= TOLD) return;
  if (!since) since = GetTickCount() | 1;
  if ((int)(GetTickCount() - since) < 5000) return;    /* the unit starts, or changes over */
  if (!ready) { ready = 1; attach(); }
  for (int k = 0; there && k < PLACES / 5; k++) {
    int i = turn++ % PLACES;
    const volatile u32 *q = place[i];
    if (!q || q[4]) continue;                          /* a call is on its way: the next time */
    u32 n = q[2] / 4, sum = 0x811C9DC5u;
    if (!n || n > LOOKED) n = LOOKED;
    for (u32 j = 0; j < n; j++) { m[j] = q[5 + j]; sum = (sum ^ m[j]) * 0x01000193u; }
    if (sum == last_sum[i]) continue;
    last_sum[i] = sum;
    if (i == 14 && (m[0] == 0x000E0004 || m[0] == 0x000E000D || m[0] == 0x000E000F || m[0] == 0x00008000)) continue;      /* turns: ours */
    int o = texts((const u8 *)m, n * 4, 1, t, sizeof t);
    if (o < (int)sizeof t - 80) { char *more = t + o; int a = texts((const u8 *)m, n * 4, 0, more + (o ? 2 : 0), (int)sizeof t - o - 2); if (o && a) { more[0] = ','; more[1] = ' '; } else if (o) more[0] = 0; o += a; }
    if (!o) continue;
    u32 what = (u32)i * 31 + m[0];
    for (const char *c = t; *c; c++) what = (what ^ (u8)*c) * 0x01000193u;
    int known = 0;
    for (int j = 0; j < said_n; j++) if (said[j] == what) known = 1;
    if (known) continue;
    said[said_n++] = what;
    LOG("[station] source %x, place %d, function %x, %u bytes: %s", source, i, m[0], n * 4, t);
    if (said_n >= TOLD) LOG("[station] enough for this run");
  }
}
