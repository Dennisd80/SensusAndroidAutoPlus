/* radio.c - the car's source of sound: which one plays, and the request to change it. With keep_radio, on an IHU 3.1 or 3.2.
 *
 * The unit gives its sound to a media app that it opens, unasked, so opening this app ends the radio; and once the radio was chosen again, no
 * function of the unit's library for apps gets the sound back: RequestAudioOutputEntertainment only tells whose it is, and
 * ReleaseAudioOutputEntertainment as well (read in the firmware of a 3.2). What changes the source is a message to the unit's audio manager,
 * DirectSourceChange(1, source, 0). QtArbiter.exe sends it for the app that it opens (source 0x92), the car's own Android Auto for itself (0x86).
 *
 * This is from Android Auto+ 3.8.16 (aaayd, GPL-3.0), where it has not been seen in a car yet. How to send the message, and where to read the source that
 * plays, is from SensusCarPlay there (klusekP, GPL-3.0; src/route.h and src/quiet.h), which does both in cars: from the radio to CarPlay and back. The source
 * is read from the memory of DiPO.exe, the car's own CarPlay, which runs all the time and is told of every change. Only read, and only in the very program that
 * was looked at: its code is summed first. Which number the radio has is not known and need not be: the one that played before is asked for again.
 *
 * Other than there:
 *   - what played is kept in a file of its own (radio.last), so that the stand-in (behind/main.c) can go on keeping it while the app is closed. That one only
 *     looks: it never asks for a source;
 *   - so is whether the phone had the sound last. Then nothing is given back as the app is opened: there was no radio to go on with;
 *   - a source counts only once it has been there for some seconds, as the unit may pass through others as it is switched off;
 *   - as long as the source cannot be read, sound.c does as it did without all this, and refuses nobody for good;
 *   - the button for the car's sound (radio_pick) asks for that same source, and is there only when one is known;
 *   - an app that runs already as it comes on the screen is not opened by the unit, and then the unit knows nobody to give the sound of 0x92 to. Seen in a V60, in all of three runs that the unit had
 *     begun by itself after an installation, and in none of eleven that began with the tile: our own request changed the source, the radio fell silent, but the sound was refused 76 times, and no button
 *     on the wheel came. So the unit is asked to open this app, as a tap would (open_us), and a radio that fell silent for nothing plays on. */
#include "unit.h"

enum { OURS = 0x92, CARPLAY = 0x5d, ANDROID_AUTO = 0x86 };
enum { CODE = 0x1e000, BYTES = 0x1a000, SUM = 0x4971fd1f, AUDIO = 0xd03a4 };       /* it is always loaded at 0x10000 */
#define OPENING 20000                                  /* ms since the app began, in which the sound comes unasked */
#define SHOWN 5000                                     /* and since it came back to the screen */
#define PATIENCE 4000                                  /* until the car has changed over; seen: 0.2 to 0.6 s */
#define SETTLED 3000                                   /* a source that has been there for so long is what plays */

static HANDLE program;
static BOOL (*peek)(HANDLE, const void *, void *, DWORD, DWORD *);
static HANDLE (*open_process)(DWORD, BOOL, DWORD);
static void *(*make)(void *);
static int (*connect_to)(void *, const wchar_t *), (*send_it)(void *, const u8 *, u32, unsigned short), (*leave)(void *);
static double box[32];                                 /* the library's object, with more room than it takes */
static lock lk;                                        /* one message at a time */
static volatile int begun, usable, hold, failed;       /* usable: the source can be read and asked for; failed: requests in a row that changed nothing */
static volatile int playing, pending;                  /* the source, 0: not known; pending: it is being changed back */
static volatile int last, by_phone;                    /* the last source that is no phone's, 0: none known; by_phone: the phone has had the sound since then */
static volatile u32 since, shown_at, took_at;
static volatile int picked;                            /* by the button: 1 the car's sound, 2 the phone's */
static volatile int visible;
static volatile int tune_to;                           /* radio_tune */
static int loaded;
static u32 back_at[3];                                 /* when it was given back: at most three times a minute */
static volatile int had, refusals;                     /* had: in this run the unit has made us its source by itself, or given us its sound. refusals: the source was ours for nothing */
static volatile int opens, open_hold;                  /* how often the unit was asked to open us in this run; it is not to be asked */
static volatile u32 opens_at, silent_at;               /* when, 0: that is over; silent_at: since when the source is ours without the sound */
static int often(void) { return back_at[0] && (int)(GetTickCount() - back_at[0]) < 60000; }

static void marker(wchar_t *w) { wsprintfW(w, L"%sradio.try", g_data); }
static void mark(int on)
{
  wchar_t w[320];
  marker(w);
  if (!on) { DeleteFileW(w); return; }
  log_flush();
  HANDLE f = CreateFileW(w, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | 0x80000000u, 0);      /* written through, as in guide.c */
  if (f != INVALID_HANDLE_VALUE) { FlushFileBuffers(f); CloseHandle(f); }
}

/* two bytes: the source, and by_phone */
static void remember(int source, int phone)
{
  wchar_t w[320];
  u8 b[2] = { (u8)source, (u8)phone };
  DWORD n;
  if (source == last && phone == by_phone) return;
  last = source; by_phone = phone;
  wsprintfW(w, L"%sradio.last", g_data);
  HANDLE f = CreateFileW(w, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
  if (f == INVALID_HANDLE_VALUE) return;
  WriteFile(f, b, 2, &n, 0);
  CloseHandle(f);
}
static void recall(void)
{
  wchar_t w[320];
  DWORD n = 0;
  wsprintfW(w, L"%sradio.last", g_data);
  u8 *b = ihu_file_exists(w) ? ihu_read_file(w, &n) : 0;
  if (b && n >= 2 && b[0] != OURS && b[0] != CARPLAY && b[0] != ANDROID_AUTO) { last = b[0]; by_phone = b[1] != 0; }
  if (b) ihu_free(b);
  loaded = 1;
  LOG("[radio] in the last run the source %x played%s", last, !last ? " (not known)" : by_phone ? ", and then the phone" : "");
}

static int word(u32 at, u32 *v) { DWORD got = 0; return peek(program, (const void *)(size_t)at, v, 4, &got) && got == 4; }
static int source(void)                                /* 0: not known */
{
  u32 at, v;
  if (!program || !word(AUDIO, &at) || at < 0x10000 || at & 3 || !word(at + 0x4c, &v)) return 0;
  return (int)(v & 255);
}

/* 1: found, 0: not yet, -1: another program */
static int find(void)
{
  static u32 part[1024];
  u32 id = car_process_id("DiPO.exe"), sum = 0x811c9dc5u;
  if (!id) return 0;
  if (!(program = open_process(0, 0, id)) && !(program = open_process(0x1f0fff, 0, id))) { LOG("[radio] the program that knows the source cannot be opened, error %u", GetLastError()); return -1; }
  for (u32 at = CODE; at < CODE + BYTES; at += sizeof part) {
    DWORD got = 0;
    if (!peek(program, (const void *)(size_t)at, part, sizeof part, &got) || got != sizeof part) { LOG("[radio] the program that knows the source cannot be read, error %u", GetLastError()); CloseHandle(program); program = 0; return -1; }
    for (int i = 0; i < 1024; i++) sum = (sum ^ part[i]) * 0x01000193u;
  }
  LOG("[radio] the program that knows the source: DiPO.exe, sum %x%s", sum, sum == SUM ? ", the one that was looked at" : ": another than the one that was looked at (4971fd1f). It is left alone");
  if (sum == SUM) return 1;
  CloseHandle(program); program = 0;
  return -1;
}

static int library(void)
{
  HANDLE core = dll_load("coredll.dll"), s = dll_load("NStandardLib.dll");
  peek = dll_function(core, "ReadProcessMemory"); open_process = dll_function(core, "OpenProcess");
  make = dll_function(s, "??0NProcMsgForwarder@@QAA@XZ"); connect_to = dll_function(s, "?Connect@NProcMsgForwarder@@QAAHPB_W@Z");
  send_it = dll_function(s, "?SendMsg@NProcMsgForwarder@@QAA?AW4NPROC_MSG_RESULT@@PBEKG@Z"); leave = dll_function(s, "?Disconnect@NProcMsgForwarder@@QAAHXZ");
  return peek && open_process && make && connect_to && send_it && leave;
}

/* from, to, a call, 0, 0, a running number, the function 0x09020001 as it is written there, the first place, the source, 0 */
static int request(int to)
{
  static unsigned short count;
  static int made;
  lock_in(&lk);
  u8 m[17] = { 0x40, 9, 0x24, 0, 0, (u8)count, (u8)(count >> 8), 0x09, 0x02, 0x01, 0x00, 1, (u8)to, 0, 0, 0, 0 };
  count++;
  mark(1);                                             /* until the message is sent */
  if (!made) { made = 1; make(box); }
  int met = connect_to(box, L"RN_Communication_2"), e = met ? send_it(box, m, sizeof m, 0) : -1;
  if (met) leave(box);
  mark(0);
  lock_out(&lk);
  LOG("[radio] the car is asked for its source %x, it plays %x: connected %d, sent %d (0 is good)", to, playing, met, e);
  return met && !e;
}

static int comes(int to, int ms)
{
  u32 t = GetTickCount();
  while (source() != to && (int)(GetTickCount() - t) < ms) Sleep(50);
  int s = source(), good = s == to;
  LOG("[radio] after %u ms it plays %x", GetTickCount() - t, s);
  failed = good ? 0 : failed + 1;
  if (failed == 2) LOG("[radio] it does not follow: not asked again until the app is started anew");
  return good;
}

static int able(void) { return g_set.keep_radio && !settings_frozen /* the stand-in only looks */ && __atomic_load_n(&usable, __ATOMIC_ACQUIRE) && failed < 2; }
static int just_opened(void)
{
  u32 now = GetTickCount(), s = __atomic_load_n(&shown_at, __ATOMIC_ACQUIRE);
  u32 o = __atomic_load_n(&opens_at, __ATOMIC_ACQUIRE);
  return (int)(now - since) < OPENING || (s && (int)(now - s) < SHOWN) || (o && (int)(now - o) < SHOWN);
}

/* whose sound plays: 0 not known, or not to be changed; 1 ours; 2 another's */
int radio_knows(void) { int p = __atomic_load_n(&playing, __ATOMIC_ACQUIRE); return !able() || !p ? 0 : p == OURS ? 1 : 2; }

int radio_source(void) { return able() ? __atomic_load_n(&playing, __ATOMIC_ACQUIRE) : 0; }
int radio_front(void) { return visible; }              /* this app is on the screen */

/* 1: the sound came to us because the unit has opened the app, and it is being given back */
int radio_unasked(void)
{
  if (!able()) return 0;
  if (__atomic_load_n(&pending, __ATOMIC_ACQUIRE)) return 1;
  int p = __atomic_load_n(&playing, __ATOMIC_ACQUIRE);
  return p && p != OURS && just_opened();              /* sound.c hears of it before the source is looked at again */
}

/* the phone was given the car's sound */
void radio_phone_plays(void) { had = 1; if (loaded && last && radio_knows()) remember(last, 1); }

/* somebody wants to hear the phone, and another source has the sound. 1: the car is asked, and `sound_ours` says when it is */
int radio_take(void)
{
  if (!able() || (!had && refusals >= 2)) return 0;    /* the second: the radio would only fall silent */
  u32 t = __atomic_load_n(&took_at, __ATOMIC_ACQUIRE);
  if (t && playing != OURS && (int)(GetTickCount() - t) < PATIENCE) return 1;      /* it is on its way */
  __atomic_store_n(&took_at, GetTickCount() | 1, __ATOMIC_RELEASE);
  return request(OURS);
}

/* the button on the page and in the small view: which one to show, and what it does. As aaayd has it, but for `last` */
int radio_state(void) { int k = radio_knows(); return k == 1 && !last ? 0 : k; }
void radio_pick(int car) { __atomic_store_n(&picked, car ? 1 : 2, __ATOMIC_RELEASE); }
static void pick(int what)
{
  LOG("[radio] the button: %s", what == 1 ? "the car's sound" : "the phone's");
  if (what == 2) { if (playing != OURS) radio_take(); return; }
  if (playing != OURS || !last) return;
  sound_forget();                                      /* or a touch a moment ago would let the phone have it back at once */
  __atomic_store_n(&took_at, 0, __ATOMIC_RELEASE);
  if (request(last)) comes(last, PATIENCE); else failed++;
}

void radio_tune(int to) { __atomic_store_n(&tune_to, to, __ATOMIC_RELEASE); }      /* from one of the car's own sources to another: FM 11, DAB 19 */
void radio_opened(int on)                              /* the app is on the screen, or not */
{
  if (on && !visible) __atomic_store_n(&shown_at, GetTickCount() | 1, __ATOMIC_RELEASE);
  visible = on;
}

/* the source has become ours: by whom? 0: by nobody, so what played goes on */
static int why_ours(int before)
{
  u32 t = __atomic_load_n(&took_at, __ATOMIC_ACQUIRE);
  return t && (int)(GetTickCount() - t) < PATIENCE + 2000 ? 1 : sound_claimed() ? 2 : !just_opened() ? 3 : !before ? 4 : often() || !able() ? 5 : 0;
}
static void given(int why, int before)
{
  static const char *const text[] = { "the app was opened and nobody has asked for music: what played before goes on", "as asked for", "somebody has asked for music", "it was chosen in the car",
                                      "nothing is known that played before, or the phone had it last", "it was given back too often, or that did not work" };
  LOG("[radio] the car's sound is ours: %s", text[why]);
  if (why == 1) failed = 0;
  if (why) return;
  back_at[0] = back_at[1]; back_at[1] = back_at[2]; back_at[2] = GetTickCount() | 1;
  if (request(before)) comes(before, PATIENCE); else failed++;
  __atomic_store_n(&playing, source(), __ATOMIC_RELEASE);
}

/* ---- an app that the unit has not opened ----
 * IPI_QtArbiter::RequestActivateQtApplication(ID, 0), as SPAppstore opens an app with it and as service/wireless.c opens this one. What it does with an app that runs already was never seen. open.try has how
 * often in a row the app ended within ten seconds of it: twice, and it is not done any more. */
enum { NOT_OPENED = 600, IN_VAIN = 1500, GIVE_UP = 5500, SURVIVED = 10000 };      /* ms: on the screen without the source; the source without the sound, until the unit is asked; and until the radio goes on */
static int open_try(int put)                           /* -1: how many there are; else so many are written down */
{
  wchar_t w[320];
  DWORD n = 0;
  wsprintfW(w, L"%sopen.try", g_data);
  if (!put) { DeleteFileW(w); return 0; }
  if (put < 0) {
    u8 *b = ihu_file_exists(w) ? ihu_read_file(w, &n) : 0;
    int k = b && n ? b[0] - '0' : 0;
    if (b) ihu_free(b);
    return k > 0 && k < 10 ? k : 0;
  }
  u8 c = (u8)('0' + put);
  HANDLE f = CreateFileW(w, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | 0x80000000u, 0);
  if (f != INVALID_HANDLE_VALUE) { WriteFile(f, &c, 1, &n, 0); FlushFileBuffers(f); CloseHandle(f); }
  return 0;
}
static DWORD open_thread(void *unused)                 /* of its own: the library may wait for an answer */
{
  static u32 id[16] __attribute__((aligned(8)));
  (void)unused;
  HANDLE ipi = dll_load("IPILib.dll");
  int (*activate)(void *, int) = dll_function(ipi, "?RequestActivateQtApplication@IPI_QtArbiter@@SA?AW4IPI_RESULT@@VNString@@H@Z");
  void *(*text)(void *, const wchar_t *) = dll_function(dll_load("NStandardLib.dll"), "??0NString@@QAA@PB_W@Z");
  void *(*instance)(void) = dll_function(ipi, "?GetInstance@IPI_ExternalInterface@@KAPAV1@XZ");
  if (!activate || !text || !instance || !instance()) { LOG("[radio] the unit cannot be asked to open this app"); return 0; }      /* the end in the library is that of calls.c */
  open_try(open_try(-1) + 1);
  log_flush();
  text(id, L"0x000000DA");                             /* the function takes it apart again */
  u32 t = GetTickCount();
  int e = activate(id, 0);
  LOG("[radio] the unit is asked to open this app, time %d: %d (0 is good), %u ms", opens, e, GetTickCount() - t);
  Sleep(SURVIVED);
  open_try(0);
  return 0;
}
static void open_us(const char *why)
{
  opens++;
  LOG("[radio] %s: the unit does not know this app as one that plays%s", why, open_hold ? ", and is not asked to open it, as the app ended after that twice" : "");
  if (open_hold) return;
  __atomic_store_n(&opens_at, GetTickCount() | 1, __ATOMIC_RELEASE);
  thread_start("open", open_thread, 0, 65536, 251);
}
static void unknown_here(int now)                      /* again and again; now: the source */
{
  u32 t = GetTickCount(), s = __atomic_load_n(&shown_at, __ATOMIC_ACQUIRE);
  if (sound_ours) had = 1;
  if (had || settings_frozen || !able()) { silent_at = 0; return; }
  if (now != OURS) {
    silent_at = 0;
    if (!opens && visible && s && (int)(t - s) > NOT_OPENED) open_us("on the screen, and the source is not ours");
    return;
  }
  if (!silent_at) silent_at = t | 1;
  int ms = (int)(t - silent_at);
  if (ms > IN_VAIN && opens < 2 && (!opens_at || (int)(t - opens_at) > SURVIVED + 500)) { opens = 1; open_us("the source is ours, but not the sound"); }
  if (ms > GIVE_UP && last) {
    silent_at = 0; refusals++;
    LOG("[radio] the source was ours for nothing, time %d: what played before goes on", refusals);
    pick(1);
  }
}
int radio_lost(void) { return !had && refusals > 0; }  /* for the page: the app has to be opened anew */

static DWORD radio_thread(void *unused)
{
  (void)unused;
  if (!library()) { LOG("[radio] the unit has no way to ask for a source"); return 0; }
  int f = 0, seen = 0;                                 /* seen: a source that is no phone's, in this run */
  u32 judged = 0, seen_at = 0;
  for (int i = 0; ; i++) {
    if (!g_set.keep_radio) { __atomic_store_n(&playing, 0, __ATOMIC_RELEASE); Sleep(500); continue; }
    if (!program) {
      if (!(f = find())) { Sleep(i < 20 ? 100 : 2000); continue; }
      if (f < 0) return 0;
    }
    int button = __atomic_exchange_n(&picked, 0, __ATOMIC_ACQ_REL);
    if (button && able()) pick(button);
    int tune = __atomic_exchange_n(&tune_to, 0, __ATOMIC_ACQ_REL);
    if (tune && able() && playing && playing != OURS && playing != tune) request(tune);      /* if it does not follow, tuner.c says so */
    int now = source(), was = playing;
    if (!now) {                                        /* it has ended, or was never told */
      u32 v;
      if (!word(AUDIO, &v)) { __atomic_store_n(&usable, 0, __ATOMIC_RELEASE); CloseHandle(program); program = 0; Sleep(2000); continue; }
    } else {
      if (now != was) {
        LOG("[radio] the car plays its source %x, before that %x", now, was);
        __atomic_store_n(&usable, 1, __ATOMIC_RELEASE);
        if (now == OURS) {
          int before = was ? was : by_phone ? 0 : last;      /* the first look finds it ours already: the unit was faster, and what played in the last run counts */
          if (before == CARPLAY || before == ANDROID_AUTO) before = 0;      /* what a phone played cannot go on without it */
          int why = why_ours(before);
          if (why != 1) had = 1;
          __atomic_store_n(&pending, !why, __ATOMIC_RELEASE);      /* before the other thread can see it as ours for good */
          __atomic_store_n(&playing, now, __ATOMIC_RELEASE);
          given(why, before);
          __atomic_store_n(&pending, 0, __ATOMIC_RELEASE);
        } else {
          __atomic_store_n(&playing, now, __ATOMIC_RELEASE);
          seen = now; seen_at = GetTickCount();
        }
        __atomic_store_n(&took_at, 0, __ATOMIC_RELEASE);      /* what was asked for has come, or something else: the next wish is a new request, not one that is "on its way" */
      }
      if (seen && now == seen && now != CARPLAY && now != ANDROID_AUTO && (int)(GetTickCount() - seen_at) > SETTLED) { remember(now, 0); seen = 0; }
    }
    if (now) unknown_here(playing);
    if (now && now == playing && now != OURS && now != CARPLAY && now != ANDROID_AUTO) station_look(now);
    u32 t = __atomic_load_n(&took_at, __ATOMIC_ACQUIRE);
    if (t && t != judged && (int)(GetTickCount() - t) > PATIENCE) {
      judged = t;
      if (playing != OURS && ++failed == 2) LOG("[radio] it does not follow: not asked again until the app is started anew");
    }
    Sleep(just_opened() ? 50 : 200);
  }
}

/* at the start as early as can be: the source has to be seen before the unit gives it to us. Again when the setting is chosen */
void radio_start(void)
{
  int none = 0;
  wchar_t w[320];
  if (!since) since = GetTickCount() | 1;
  if (!g_set.keep_radio || old_unit() || hold) return;
  if (!__atomic_compare_exchange_n(&begun, &none, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return;
  marker(w);
  if (ihu_file_exists(w)) { hold = 1; begun = 0; LOGE("[radio] the last run ended while the car was asked for a source: that is left alone until the setting is chosen anew"); return; }
  if (open_try(-1) >= 2) { open_hold = 1; LOGE("[radio] the app ended twice as the unit was asked to open it: that is left alone until the setting is chosen anew"); }
  lock_init(&lk);
  recall();
  if (!thread_start("radio", radio_thread, 0, 65536, 251)) begun = 0;
}
void radio_dare(void) { mark(0); hold = 0; open_try(0); open_hold = opens = refusals = 0; }
