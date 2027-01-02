/* main.c - AAProdigyBehind.exe: no window, no Qt, no sound. See src/behind.c.
 *
 * It waits for the end of the app. If the live map was on the driver display then, it takes over the phone, as the app does it when it is opened with a
 * phone plugged in, and shows the map. The phone is told that the sound is another's, so the radio goes on; its big picture is taken and thrown away.
 * It ends when the app is opened again, when the phone is gone, and when an update of the app waits: files of a program that runs cannot be replaced. */
#include "unit.h"
#include "graph30.h"
#include "together.h"

enum { WAS_LIVE = 15000, NO_PHONE = 45000, LAST_WORD = 2500 };

/* ---- in place of the app's parts that need its window: what the others call of them ---- */
volatile unsigned video_pictures, screen_drawn;
volatile int sound_ours;
static volatile int frames, focus_asked;
void video_start(int w, int h, int x, int y, int cw, int ch) { (void)w; (void)h; (void)x; (void)y; (void)cw; (void)ch; frames = 0; }
void video_push(const u8 *p, u32 n, u32 ts, int config) { (void)p; (void)n; (void)ts; (void)config; __atomic_add_fetch(&frames, 1, __ATOMIC_ACQ_REL); }
void video_stop(void) { frames = 0; }
int video_brightest(int from, int to) { (void)from; (void)to; return -1; }
int video_dark(int to, int *band) { (void)to; *band = 0; return -1; }
void video_touched(void) {}
void screen_place(int x, int y, int w, int h, int part) { (void)x; (void)y; (void)w; (void)h; (void)part; }
void graph30_finger(void) {}
int video_plane(void) { return 0; }
void sound_data(int s, const u8 *p, u32 n) { (void)s; (void)p; (void)n; }
void sound_aac(const u8 *p, u32 n) { (void)p; (void)n; }
void sound_way(int wireless) { (void)wireless; }
void sound_stream(int s, int on) { (void)s; (void)on; }
void sound_focus(int wish) { (void)wish; __atomic_store_n(&focus_asked, 1, __ATOMIC_RELEASE); }
void sound_quiet(void) { focus_asked = 0; }
void sound_user(void) {}
void sound_runs(void) {}
void sound_playing(int on) { (void)on; }
int sound_claimed(void) { return 0; }
void sound_forget(void) {}
void mic_open(int on) { (void)on; }
void dim_turn_picture(const u8 *p, u32 n) { (void)p; (void)n; }
void dim_cover(const u8 *p, u32 n) { (void)p; (void)n; }
u32 dim_art(u32 *to, u32 have) { (void)to; (void)have; return 0; }
void dim_again(void) {}
int guide_ready(void) { return 0; }
int guide_begins(void) { return 0; }
int permit_ask(const char *host) { (void)host; return 0; }      /* asked for only if the unit refuses a phone on Wi-Fi; the registration needs a window */

/* ---- */
static int exists(const wchar_t *folder, const wchar_t *file) { wchar_t w[340]; wsprintfW(w, L"%s%s", folder, file); return ihu_file_exists(w); }
static int update_waits(void) { return ihu_file_exists(L"\\HDD3\\homebrew\\Store\\qta\\0x000000DA.zip") || ihu_file_exists(L"\\HDD7\\Qt\\0x000000DA") || !exists(g_app, L"ManifestFile.ini"); }

static void end_now(void)
{
  behind_area *a = behind_shared();
  log_flush();
  net_session(WITH_NOBODY);                            /* or the service leaves every phone alone from now on */
  if (a) a->stand_in = 0;
  TerminateProcess((HANDLE)66, 0);                     /* 66: this program */
}
static DWORD last_word(void *unused)
{
  (void)unused;
  Sleep(LAST_WORD);
  LOGE("[behind] it takes too long: ended");
  end_now();
  return 0;
}
static void leave(const char *why)
{
  LOG("[behind] ends: %s", why);
  thread_start("last word", last_word, 0, 0, 250);
  hud_end();                                           /* the windscreen and the driver display first */
  map_end();
  session_bye();
  Sleep(250);
  end_now();
}

/* the phone's answers. Not from within its calls: the core is at work then */
static DWORD answers(void *unused)
{
  (void)unused;
  for (;;) {
    int n = __atomic_exchange_n(&frames, 0, __ATOMIC_ACQ_REL);
    if (n > 0) session_video_done(n);
    if (__atomic_exchange_n(&focus_asked, 0, __ATOMIC_ACQ_REL)) session_audio_focus(AA_FOCUS_LOSS, 0);
    Sleep(20);
  }
  return 0;
}

int ihu_main(void)
{
  static wchar_t app[300], base[300], data[300];
  int n = (int)GetModuleFileNameW(0, app, 260);
  while (n > 0 && app[n - 1] != L'\\') n--;
  app[n] = 0;
  int b = n - 1;
  while (b > 0 && app[b - 1] != L'\\') b--;
  for (int i = 0; i < b; i++) base[i] = app[i];
  wsprintfW(data, L"%sdata\\", base);
  g_data = data; g_app = app;

  behind_area *a = behind_shared();
  HANDLE gone = behind_leave();
  if (!a || !gone) return 1;
  HANDLE open = a->held ? behind_open() : 0;

  /* the app is open: nothing is done but wait, and nothing written */
  for (u32 silent = 0; ; ) {
    if (WaitForSingleObject(gone, 0) == WAIT_OBJECT_0) { a->stand_in = 0; return 0; }
    if (open) {
      DWORD k = WaitForSingleObject(open, 200);
      if (k == WAIT_OBJECT_0 || k == 0x80 /* WAIT_ABANDONED */) { ReleaseMutex(open); break; }
      if (k != WAIT_TIMEOUT) open = 0;
    } else {
      Sleep(200);
      if (GetTickCount() - a->beat < 3000) silent = 0;
      else if (++silent >= 5) break;                   /* no word for long: it has gone, or stands still */
    }
  }
  u32 live = a->live_at, now = GetTickCount();
  hud_clear();                                         /* the last turn would stay on the windscreen */
  if (!live || now - live > WAS_LIVE || update_waits()) { a->stand_in = 0; return 0; }

  log_start(L"behind");
  LOG("[behind] AAProdigy " APP_VERSION ": the app has gone, %u ms after its live map was last seen (%s). The map goes on here; ihu_main at %x", now - live, open ? "its end was heard" : "it fell silent", (unsigned)ihu_main);
  settings_frozen = 1;
  settings_load();
  if (g_set.carlife) { LOG("[behind] the phone link is CarLife, which has no map for here"); a->stand_in = 0; return 0; }
  g_set.resolution = 480; g_set.fps = 30; g_set.portrait = 0; g_set.dpi = 0; g_set.small_layout = 0; g_set.exact = 0;      /* nobody sees the big picture: as little of it as there is */
  g_set.map_song = g_set.song_alone = 0; g_set.car_position = 0; g_set.live_touch = 0;
  { /* the radio was chosen, so it is not to be driven out when the app is opened again: see sound.c */
    wchar_t w[320];
    wsprintfW(w, L"%sradio.first", g_data);
    HANDLE h = CreateFileW(w, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
  }
  if (a->with == WITH_CABLE) net_session(WITH_CABLE);  /* before the service sees that the app has gone: it would call the phone, and open the app */
  if (!old_unit() && !str_eq(g_set.bluetooth, "off")) calls_kept();      /* the phone is told the same as by the app */
  radio_start();                                       /* what the car plays is kept, for when the app is opened again. It is not asked for anything here */
  plane_check();
  log_run();
  session_start();
  session_night(a->night);
  session_driving(1);                                  /* nobody types here */
  session_screen(1);
  plane_repair();                                      /* the app may have been ended with its map on the display */
  thread_start("answers", answers, 0, 0, 248);
  hud_check();
  hud_start();                                         /* the turns go on there too, while the radio is on */
  car_known_before();
  usb_start();
  usb_go();                                            /* there is no page to wait for */
  for (u32 ran = GetTickCount(); ; ) {
    if (WaitForSingleObject(gone, 200) == WAIT_OBJECT_0) leave("the app is opened again, or the unit ends its services, as when the car is switched off");
    if (update_waits()) leave("an update of the app waits");
    if (session_stage() == AA_RUNNING) ran = GetTickCount();
    if (GetTickCount() - ran > NO_PHONE) leave("no phone");
  }
}
