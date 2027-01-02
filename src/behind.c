/* behind.c - what the app and its stand-in (behind/main.c) share.
 *
 * The unit closes this app when another one takes its place, and may do so when the radio is chosen. With the program go the phone and the map on
 * the driver display. So the app starts a second program without a window, which the unit knows nothing of. It waits until the app has gone, by
 * whatever way, takes the phone and shows the map; when the app is opened again, it gives both back first.
 * That a program started by an app stays when the unit ends the app has been seen in a car by SensusCarPlay (klusekP, GPL-3.0). */
#include "unit.h"

behind_area *behind_shared(void)
{
  static behind_area *area;
  if (area) return area;
  HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, 4 /* PAGE_READWRITE */, 0, sizeof *area, L"AAProdigy_behind");
  if (h) area = MapViewOfFile(h, 6 /* read and write */, 0, 0, sizeof *area);
  if (!area) LOGE("[behind] no shared memory, error %u", GetLastError());
  return area;
}
HANDLE behind_open(void)
{
  static HANDLE m;
  if (!m) m = CreateMutexW(0, 0, L"AAProdigy_open");
  return m;
}
HANDLE behind_leave(void)
{
  static HANDLE e;
  if (!e) e = CreateEventW(0, 1, 0, L"AAProdigy_leave");
  return e;
}

void behind_wired(void) { behind_area *a = behind_shared(); if (a) a->wire = GetTickCount() | 1; }
int behind_cable(void) { behind_area *a = behind_shared(); u32 at = a ? a->wire : 0; return at && (int)(GetTickCount() - at) < 10000; }

void behind_make_way(void)
{
  behind_area *a = behind_shared();
  HANDLE leave = behind_leave();
  if (!a || !leave || !a->stand_in) return;
  u32 t = GetTickCount();
  SetEvent(leave);
  while (a->stand_in && GetTickCount() - t < 3500) Sleep(20);      /* it ends itself after 2.5 s, come what may */
  Sleep(50);                                           /* its handles are closed a moment after its last word */
  if (a->stand_in) { LOGE("[behind] the stand-in has not said that it is gone"); a->stand_in = 0; }
  else LOG("[behind] the stand-in has made way after %u ms", GetTickCount() - t);
  ResetEvent(leave);
}

/* The unit ends the app for two reasons. Something else is opened in its place, such as the radio: then it says so first, and takes the app from the screen.
 * Or the car is switched off: then it ends without a word, and 10 s later the unit has no power any more. A stand-in had the phone and the live map begin once
 * more in those ten seconds, for nobody; after one such time a V60's unit was black for a while (2027-01-02; why is not proven). So it is not wanted then */
static volatile int off;
void behind_not(void)
{
  behind_area *a = behind_shared();
  off = 1;
  if (a) a->live_at = 0;
  LOG("[behind] the unit ends this app and has opened nothing in its place, as when the car is switched off: no stand-in");
}

static DWORD tell(void *unused)
{
  behind_area *a = behind_shared();
  (void)unused;
  for (;;) {
    int night = 0, live = session_live_map(&night);
    u32 now = GetTickCount() | 1;
    a->beat = now;
    if (off) a->live_at = 0;
    else if (live) { a->live_at = now; a->night = night; a->with = (u32)net_with(); }
    Sleep(250);
  }
  return 0;
}

void behind_start(void)
{
  static wchar_t path[320], word[] = L"wait";
  behind_area *a = behind_shared();
  if (!a || !behind_leave() || old_unit()) return;     /* on an IHU 3.0 the map goes another way */
  a->beat = GetTickCount() | 1; a->live_at = 0;
  wsprintfW(path, L"%s" BEHIND_EXE, g_app);
  DWORD held = behind_open() ? WaitForSingleObject(behind_open(), 1000) : 0xFFFFFFFFu;      /* on the program's first thread, which lasts as long as it does; 0x80: the last app never gave it back */
  if (held != WAIT_OBJECT_0 && held != 0x80) LOGE("[behind] the mutex is not ours, %x: the stand-in goes by our word alone", held);
  a->held = held == WAIT_OBJECT_0 || held == 0x80;
  ResetEvent(behind_leave());                          /* the service may have set it, at its end */
  a->stand_in = 1;
  if (!ihu_spawn(path, word)) { a->stand_in = 0; LOGE("[behind] the stand-in cannot be started, error %u: the map ends with the app", GetLastError()); return; }
  LOG("[behind] the stand-in waits for the end of this app");
  thread_start("word for the stand-in", tell, 0, 0, 252);
}
