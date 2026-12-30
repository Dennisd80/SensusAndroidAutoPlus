/* hud.c - the next turn as an arrow on the windscreen's head-up display, while the phone guides.
 *
 * A TRIAL BUILD, not of the makers of Android Auto+. How the car is spoken to here - the queue, the messages, the captured frames and the order in
 * which a new arrow takes the place of the old one - is the work of Elliot Nash (icanflyit), who read it out of DIMManager.exe and saw it work in an
 * XC60 of 2019 with an IHU 3.2: github.com/elliotnash/SensusAndroidAutoPlus, branch feat/hud, commit 54c6821, GPL-3.0. In 3.8.3 there is another way
 * in this file's place, by a library that is loaded into DIMManager.exe; that one is not in this build, and nothing is loaded into the car's program.
 * The numbers of a roundabout come from that one (aaayd, GPL-3.0).
 *
 * DIMManager.exe draws the arrows from pictures of its own. The car's HMI asks it for them over a queue in shared memory (number 14), and so do we:
 *   - a "guide" (0x000E000D) has a picture drawn, under a key of ours. That takes it up to half a second, more under load;
 *   - an "area" (0x000E0004) shows words, and the picture of a key. It is passed on only once that picture is there. What was passed on last stays on
 *     the displays, without end, until another one comes.
 * So for each new turn a picture is drawn under a new key, and shown some seconds later; the old one is dropped a moment after that.
 *
 * What is different here from the original:
 *   - the arrow is there however far the turn is, and straight on has one too. There it came on near the turn, and in a car the middle of the head-up
 *     display was empty for most of the way;
 *   - while the picture of a new turn is being drawn, for 2 s, the head-up display has its words, without an arrow. There the old arrow stayed, for 3.5 s, and for good if
 *     the new picture never came. No arrow is better than the wrong one. 1.8 s was enough in an IHU 3.0, which is slower: github.com/SchMic2333834/SensusAndroidAutoPlus;
 *   - what is shown is taken away when the app closes, and by the stand-in (behind/main.c) when the unit has ended the app;
 *   - the keys start higher in each run: one that was used before would show the picture of then;
 *   - a roundabout has the arrow of its real exit. Waze does not say where that is, only that one comes and then when to leave it: so there is a word for it,
 *     and the arrow to the side once one is in it. Its picture is drawn ahead, as that moment lasts some four seconds;
 *   - where there is no arrow, the frame has no key at all. There, and here up to hud4, the key of the last turn stayed, with its arrow off the head-up display only:
 *     the driver display went on showing it beside the new words, in a car for two minutes, over two roundabouts of Waze;
 *   - a mark on the disk (hudqueue.try; hud.try is that of the other way in 3.8.x, which says nothing about this one) until something has been shown for some seconds: after a run that ended before that, all of this is left alone until
 *     the setting is chosen anew;
 *   - the car is asked first whether it has a head-up display;
 *   - nothing is written in the first ten seconds of a connection, while the picture and the live map start: a unit that restarts then has another reason;
 *   - a test arrow for a car that stands, for 30 s, from the settings page, with or without a phone. */
#include "unit.h"
#include "round.h"

typedef struct { DWORD symbol, route, direction, keep_left, plot; } glyph;      /* the car's numbers for an arrow; route 0 with symbol 1: there is none */

/* ---- the DimManager FunctionDB server: queue slot 14 ---- */
static const wchar_t QUEUE_NAME[]    = L"UI_FUNCDB_QUEUE_FUNCTION_14";
static const wchar_t SYNC_NAME[]     = L"UI_FUNCDB_QUEUE_SYNC_FUNCTION_14";   /* a named mutex that serializes writers */
static const wchar_t FUNCWAIT_NAME[] = L"UI_FUNCDB_SERVER_FUNCWAIT_14";       /* the intra-call flip rendezvous */
static const wchar_t WAKE_NAME[]     = L"EVHANDLER_EVNAME_DIMMANAGER.EXE";    /* wakes DimManager's event loop */

#define OFF_WRITE  0x08u                               /* queue header: bytes written */
#define OFF_READ   0x0Cu                               /* read offset */
#define OFF_SYNC   0x10u                               /* syncWord: 0 idle, 1 fresh, 2 reading, 4 dispatched */
#define OFF_DATA   0x14u                               /* the message words begin here; DATA[0] = funcID */
#define QMAP_BYTES 0x10410u                            /* the whole mapped object */
#define QCAP_BYTES 0x10400u                            /* the usable capacity */
#define ALREADY_EXISTS 183u                            /* ERROR_ALREADY_EXISTS: the object was the server's, as it must be */

/* the (routeSeqNo, crossNo) slot in DimManager's read-table that AA+ owns and updates in place */
#define HUD_ROUTE 0x0000B3BBu
#define HUD_CROSS 0x00000001u

/* ManeuverIcon word offsets into a guide (DimTbTCreatePicture) message - verified against the capture below */
#define W_CROSSNO   67u
#define W_ROUTESEQ  68u
#define W_SYMTYPE   70u
#define W_CONNDIR   71u
#define W_ROUTEDIR  72u
#define W_CROSSDSP  76u
#define W_KEEPLEFT  74u
#define W_PLOT      78u
/* The fifth packed object is TbTPic_LaneInfo; the five objects sum to 356 words, so LaneInfo is wire words
 * 260..361. laneCnt sits 32 words in (after its two 16-int arrays) = word 292 (the capture's value is 3, the
 * lane bar seen under the arrow), then three capacity-16 lane arrays at words 297..344 (per-lane available,
 * route and highlight). To draw no lane bar we zero laneCnt and those arrays; the baked family-10 item that
 * gates the bar stays in place. Real lane markings from the phone (u.lanes) are the next step. */
#define W_LANECNT   292u
#define W_LANEARR   297u                               /* available[16], route[16], highlight[16] = 48 words */

/* ---- a real captured guide (funcID 0x000E000D), routeSeqNo 0xB3BB crossNo 1, a right turn (symbolType 1,
 * routeDir 4). We keep the whole composite (ManeuverIcon + ThreeImagesArea + RoadNumberIcon + ExitNumberIcon
 * + LaneInfo) by value and override only the direction/key scalars (and zero the lane count); the rest is a
 * working, accepted frame.
 * The presence-marker words (0x1E37....) are a foreign heap address the receiver treats as present/absent,
 * never dereferences, so replaying them is safe. */
static const DWORD GUIDE[] = {
  0x000E000D,0x1E37DD30,0x00000003,0x00000001,0x00000007,0x0000000A,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000001,0x00000001,0x00000001,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000001,0x0000B3BB,0xFFFFFFFF,0x00000001,0x00001011,
  0x00000004,0x00000001,0x00000000,0x00000000,0x00000002,0x00000013,0x00000001,0xFFFFFFFF,
  0x00000000,0x00000000,0x0000000F,0x00000013,0x1E37DF70,0x00000002,0x00000006,0x0000000C,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000001,0x00000001,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x1E37E030,0x00000005,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000001,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x7FFFFFFF,
  0x000000FF,0x000000FF,0x000000FF,0x000000FF,0x000000FF,0x000000FF,0x000000FF,0x000000FF,
  0x000000FF,0x00000000,0x00007FFF,0x00007FFF,0xFFFFFFFF,0x7FFFFFFF,0x000000FF,0x000000FF,
  0x000000FF,0x000000FF,0x000000FF,0x000000FF,0x7FFFFFFF,0x000000FF,0x000000FF,0x000000FF,
  0x000000FF,0x000000FF,0x000000FF,0x00000000,0x00000000,0x1E37E1A0,0x00000005,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000001,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x1E37E2A0,0x00000120,0x00000055,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000001,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000003,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000040,0x00000004,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000004,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000001,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,
};
#define GUIDE_WORDS (DWORD)(sizeof GUIDE / sizeof GUIDE[0])

/* ---- a known-good captured TbTArea (funcID 0x000E0004; trailer crossNo 0xFFFFFFFF = the gate's unconditional
 * show). At guidance end hud_deactivate() replays it with Header actId 0 and numberOfItems 0: DimManager reads
 * act=0 / deact=<the TBT screen id, 1> as a DEACTIVATE (its own hide path, hideDimNotificationNoEnc, emits the
 * area's chart that way), so the HUD and DIM leave the nav layout and return to their normal view instead of
 * sticking in it. The captured "Calculating..." text at the tail stays in the buffer but is unused when N=0. */
static const DWORD CLEAR[] = {
  0x000E0004,0x16A416F0,0x00000001,0x00000001,0x0000000A,0x16A45A00,0x00000001,0x00000002,
  0x00000003,0x00000004,0x00000005,0x00000006,0x00000007,0x00000008,0x00000009,0x0000000A,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000001,0x00000001,
  0x00000001,0x00000000,0x00000000,0x00000000,0x00000000,0x00000001,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000001,0x00000001,0x00000001,0x00000001,0x00000001,0x00000001,0x00000001,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000001,0x00000001,
  0x00000001,0x00000001,0x00000001,0x00000001,0x00000001,0x00000001,0x00000001,0x00000001,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x0000000C,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x0000000C,
  0x00610043,0x0063006C,0x006C0075,0x00740061,0x006E0069,0x20260067,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0xFFFFFFFF,0xFFFFFFFF,0x00000000,0xFFFFFFFF,
  0x00000000,
};
#define CLEAR_WORDS (DWORD)(sizeof CLEAR / sizeof CLEAR[0])

/* ---- the arrow (TbTArea) item template, exactly as the factory sends it: three text items (Next:, distance,
 * road), five keyed glyph items (type 0x2X, no text), and one combined text item. We keep the layout and fill
 * in our own text. value[i] is the character count of names[i]; it is computed when the frame is built. */
#define ITEMS 10
static const DWORD IT_ID[16]   = { 1,2,3,4,5,6,7,8,9,10, 0,0,0,0,0,0 };
static const DWORD IT_TYPE[16] = { 1,1,1,0x21,0x26,0x27,0,1,0x2A,0x2C, 0,0,0,0,0,0 };
static const DWORD IT_TYPE_NEUTRAL[16] = { 1,1,1,0,0,0,0,1,0,0, 0,0,0,0,0,0 };  /* same text, glyph items off */
static const DWORD IT_ALIGN[16]= { 0,0,0,1,1,1,1,1,1,1, 0,0,0,0,0,0 };
static const DWORD IT_TRUN[16] = { 1,1,1,1,1,1,1,1,1,1, 0,0,0,0,0,0 };
#define NAME_NEXT 0                                    /* "Next:" label */
#define NAME_DIST 1                                    /* distance, e.g. "350 m" */
#define NAME_ROAD 2                                    /* next road / instruction */
#define NAME_BOTH 7                                    /* "<distance> <road>" together */

/* ---- the queue, opened once and kept ---- */
static volatile BYTE *q_base;
static HANDLE q_map, q_mtx, q_funcwait, q_wake;
static int q_ready;

#define LD(off)    (*(volatile DWORD *)(q_base + (off)))
#define ST(off, v) (*(volatile DWORD *)(q_base + (off)) = (DWORD)(v))

static int hud_open(void)
{
  DWORD err;
  if (q_ready) return 1;
  q_map = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, QMAP_BYTES, QUEUE_NAME);
  err = GetLastError();
  if (!q_map) return 0;
  if (err != ALREADY_EXISTS) { CloseHandle(q_map); q_map = 0; return 0; }   /* it must be the server's */
  q_base = (volatile BYTE *)MapViewOfFile(q_map, FILE_MAP_ALL_ACCESS, 0, 0, QMAP_BYTES);
  if (!q_base) { CloseHandle(q_map); q_map = 0; return 0; }
  q_mtx = CreateMutexW(0, 0, SYNC_NAME);
  q_funcwait = CreateEventW(0, 0, 0, FUNCWAIT_NAME);
  q_wake = CreateEventW(0, 0, 0, WAKE_NAME);
  if (!q_mtx || !q_funcwait || !q_wake || GetLastError() != ALREADY_EXISTS) {   /* the wake event must pre-exist */
    if (q_mtx) { CloseHandle(q_mtx); q_mtx = 0; }
    if (q_funcwait) { CloseHandle(q_funcwait); q_funcwait = 0; }
    if (q_wake) { CloseHandle(q_wake); q_wake = 0; }
    UnmapViewOfFile((void *)q_base); q_base = 0;
    CloseHandle(q_map); q_map = 0;
    return 0;
  }
  q_ready = 1;
  LOG("[hud] attached to DimManager's turn-by-turn channel");
  return 1;
}

static int deaf;                                       /* how many calls in a row were not even looked at */
static int q_take(void) { DWORD k = WaitForSingleObject(q_mtx, 2000); return k == 0 || k == 0x80 /* WAIT_ABANDONED: ours too, and it must be given back */; }

/* one message: write it down and run the flip handshake. 1: the server dispatched it. Mutex-guarded, writes
 * only into an idle queue, and always restores the queue to idle so a miss costs at most one dropped frame. */
static int hud_inject(const DWORD *words, DWORD nwords)
{
  DWORD i, bytes = nwords * 4, sw;
  int released = 0, first2 = -1;

  if (nwords == 0 || bytes > QCAP_BYTES) return 0;
  if (!q_take()) { LOGE("[hud] the queue mutex is held; nothing written"); return 0; }
  sw = LD(OFF_SYNC);
  if (sw != 0) {                                       /* another's call. One that stands answered for two seconds has lost its caller, as when the unit ends a program in the middle of it: let the server go on */
    static DWORD stood_at;
    DWORD t = GetTickCount() | 1;
    if (sw != 4) stood_at = 0;
    else if (!stood_at) stood_at = t;
    else if (t - stood_at > 2000) { ST(OFF_SYNC, 0); SetEvent(q_funcwait); stood_at = 0; LOGE("[hud] a call without a caller was ended"); }
    ReleaseMutex(q_mtx);
    LOGD("[hud] a call is already pending (sync %u); skipped", sw);
    return 0;
  }

  for (i = 0; i < nwords; i++) ST(OFF_DATA + i * 4, words[i]);
  ST(OFF_WRITE, bytes);
  ST(OFF_READ, 0);
  ST(OFF_SYNC, 1);
  SetEvent(q_wake);
  ReleaseMutex(q_mtx);

  for (i = 0; i < 1000u; i++) {                        /* up to ~5 s */
    sw = LD(OFF_SYNC);
    if (sw == 0) { deaf = 0; return 1; }               /* consumed */
    if (sw == 4 && !released) {                        /* dispatched; let the server out of its flip wait */
      if (q_take()) { if (LD(OFF_SYNC) == 4) ST(OFF_SYNC, 0); ReleaseMutex(q_mtx); }
      SetEvent(q_funcwait);
      released = 1;
    } else if (sw == 2) {
      if (first2 < 0) first2 = (int)i;
      else if ((int)i - first2 > 200 && !released) {   /* stuck reading ~1 s: force the release */
        if (q_take()) { if (LD(OFF_SYNC) != 0) ST(OFF_SYNC, 0); ReleaseMutex(q_mtx); }
        SetEvent(q_funcwait);
        released = 1;
      }
    } else if (sw == 1 && i >= 200u) {                 /* the wake never reached the server */
      if (q_take()) { if (LD(OFF_SYNC) == 1) ST(OFF_SYNC, 0); ReleaseMutex(q_mtx); }
      LOGE("[hud] DimManager did not wake; restored the queue");
      deaf++;
      return 0;
    }
    Sleep(5);
  }
  if (q_take()) { if (LD(OFF_SYNC) != 0) ST(OFF_SYNC, 0); ReleaseMutex(q_mtx); }
  return released;
}

/* ---- text: AA gives UTF-8; the TbTArea names are UTF-16LE, length-prefixed, padded to a word ---- */
static int utf8_to_u16(u16 *out, int cap, const char *s)
{
  int n = 0;
  while (*s && n < cap - 1) {
    unsigned c = (unsigned char)*s++;
    if (c < 0x80) {
      /* ascii */
    } else if ((c & 0xE0) == 0xC0) {
      unsigned c2 = (unsigned char)*s;
      if ((c2 & 0xC0) == 0x80) { s++; c = ((c & 0x1F) << 6) | (c2 & 0x3F); } else c = '?';
    } else if ((c & 0xF0) == 0xE0) {
      unsigned c2 = (unsigned char)s[0], c3 = (unsigned char)s[1];
      if ((c2 & 0xC0) == 0x80 && (c3 & 0xC0) == 0x80) { s += 2; c = ((c & 0x0F) << 12) | ((c2 & 0x3F) << 6) | (c3 & 0x3F); } else c = '?';
    } else if ((c & 0xF8) == 0xF0) {                   /* beyond the basic plane: one replacement glyph */
      unsigned c2 = (unsigned char)s[0], c3 = (unsigned char)s[1], c4 = (unsigned char)s[2];
      if ((c2 & 0xC0) == 0x80 && (c3 & 0xC0) == 0x80 && (c4 & 0xC0) == 0x80) s += 3;
      c = 0xFFFD;
    } else c = '?';
    out[n++] = (u16)c;
  }
  out[n] = 0;
  return n;
}

/* append one name as [u32 charCount][UTF-16LE][pad to a word] */
static void put_name(DWORD *b, int *w, const u16 *s, int n)
{
  int i;
  DWORD cur = 0;
  b[(*w)++] = (DWORD)n;
  for (i = 0; i < n; i++) { if (i & 1) b[(*w)++] = cur | ((DWORD)s[i] << 16); else cur = s[i]; }
  if (n & 1) b[(*w)++] = cur;
}

/* ---- inject one guide: pick the glyph (class + direction) under a fresh key ---- */
static int hud_guide(const glyph *k, DWORD seq)
{
  static DWORD g[GUIDE_WORDS];
  memcpy(g, GUIDE, sizeof g);
  g[W_CROSSNO]  = HUD_CROSS;
  g[W_ROUTESEQ] = seq;
  g[W_SYMTYPE]  = k->symbol;
  g[W_CONNDIR]  = 0;                                   /* a plain arrow, no drawn cross-roads */
  g[W_ROUTEDIR] = k->route;
  g[W_CROSSDSP] = k->direction;
  g[W_KEEPLEFT] = k->keep_left;
  g[W_PLOT]     = k->plot;
  if (k->symbol == 0x10) g[W_ROUTEDIR + 1] = 0;        /* 1 in the captured turn, 0 for a roundabout in hud/helper.c of 3.8.3 */
  g[W_LANECNT] = 0;                                    /* no lane bar yet; AA lanes come next */
  for (int i = 0; i < 48; i++) g[W_LANEARR + i] = 0;
  return hud_inject(g, GUIDE_WORDS);
}

/* which turn sub-image the Item's ambRoadNum selects - and the per-surface lever. The cluster splits one 0xA06
 * frame across both surfaces by it: ARROW (0) draws the pictograph on the HUD AND the DIM banner; HIDE (2) points
 * at the exit sub-image, which an AA surface turn does not have, so the HUD pictograph goes blank while the DIM
 * banner - drawn from the guide's ManeuverIcon direction, independent of ambRoadNum - still shows the turn.
 * (RE'd from the on-car tile photos: one frame, two surfaces.) */
#define HUD_AMB_ARROW 0u
#define HUD_AMB_HIDE  2u

/* ---- build one TbTArea and inject it: the text items (always) plus, for an arrow, the keyed glyph items.
 * crossNo is the trailer key: HUD_CROSS keys the glyph to our slot (the gate shows it only once the glyph is
 * rasterized); 0xFFFFFFFF tells the gate to show the frame unconditionally, for the arrow-less neutral layout.
 * ambNo picks the HUD's turn sub-image: HUD_AMB_ARROW shows it, HUD_AMB_HIDE blanks it (the DIM banner stays). */
static int hud_tbt(const char *dist, const char *road, const DWORD *it_type, DWORD crossNo, DWORD ambNo, const char *both, DWORD seq)
{
  static DWORD a[6 + 6 * 16 + 16 * 128 + 5];           /* header + six 16-arrays + sixteen names + trailer */
  static u16 names16[16][180];
  int len[16], i, w = 0;

  memset(len, 0, sizeof len);
  len[NAME_NEXT] = 0;
  len[NAME_DIST] = utf8_to_u16(names16[NAME_DIST], 180, dist);
  len[NAME_ROAD] = utf8_to_u16(names16[NAME_ROAD], 180, road);
  len[NAME_BOTH] = utf8_to_u16(names16[NAME_BOTH], 180, both);      /* itemID 8 is the head-up display's own text; the driver display has 1, 2 and 3 */

  a[w++] = 0x000E0004;                                 /* funcID = TbTArea */
  a[w++] = 1;                                           /* Header presence marker (opaque, non-zero) */
  a[w++] = 1;                                           /* tbtTypeActivationIdentifier: show */
  a[w++] = 1;                                           /* tbtTypeDeActivationIdentifier */
  a[w++] = ITEMS;                                       /* numberOfItems */
  a[w++] = 1;                                           /* Item presence marker */
  for (i = 0; i < 16; i++) a[w++] = IT_ID[i];
  for (i = 0; i < 16; i++) a[w++] = it_type[i];
  for (i = 0; i < 16; i++) a[w++] = IT_ALIGN[i];
  for (i = 0; i < 16; i++) a[w++] = IT_TRUN[i];
  for (i = 0; i < 16; i++) a[w++] = 0;                  /* select */
  for (i = 0; i < 16; i++) a[w++] = (DWORD)len[i];      /* value = each name's character count */
  for (i = 0; i < 16; i++) put_name(a, &w, names16[i], len[i]);
  a[w++] = seq;                                        /* trailer: routeSeqNo - the key this frame references; rises per maneuver */
  a[w++] = crossNo;                                    /* tbtInfoCrossNo: HUD_CROSS keyed, 0xFFFFFFFF unconditional */
  a[w++] = 0xFFFFFFFF;                                 /* notGuideTbtInfoNo */
  a[w++] = ambNo;                                       /* ambRoadNum: HUD_AMB_ARROW shows the HUD pictograph, HUD_AMB_HIDE blanks it (DIM banner unaffected) */
  a[w++] = 1;                                           /* isApproachingTbT */
  return hud_inject(a, (DWORD)w);
}


/* ---- what is on the displays now, so that it can be said again just so ---- */
static int  cm_kind;                                   /* 0: words, no key. 1: an arrow under a key. 2: under a key, but without its arrow on the head-up display, while the next picture is drawn */
static DWORD cm_seq;
static char cm_dist[64], cm_road[176], cm_head[240];   /* the last one: the text on the head-up display, which goes ahead of the others while a picture is drawn */

static int hud_resend_committed(void)
{
  if (cm_kind == 0) return hud_tbt(cm_dist, cm_road, IT_TYPE_NEUTRAL, 0xFFFFFFFFu, HUD_AMB_ARROW, cm_head, HUD_ROUTE);
  return hud_tbt(cm_dist, cm_road, IT_TYPE, HUD_CROSS, cm_kind == 1 ? HUD_AMB_ARROW : HUD_AMB_HIDE, cm_head, cm_seq);
}
static void head_of(const char *dist, const char *road)      /* there is room for some twenty letters: twenty with "190 m " in front, in a car. So "190m" */
{
  int n = 0;
  for (; *dist && n < 60; dist++) if (*dist != ' ') cm_head[n++] = *dist;
  fmt(cm_head + n, (int)sizeof cm_head - n, "%s%s", n && road[0] ? " " : "", road);
}
static int hud_commit(int kind, DWORD seq, const char *dist, const char *road)
{
  cm_kind = kind; cm_seq = seq;
  fmt(cm_dist, sizeof cm_dist, "%s", dist);
  fmt(cm_road, sizeof cm_road, "%s", road);
  head_of(dist, road);
  return hud_resend_committed();
}
/* while the picture of the next turn is drawn: the old arrow goes from the head-up display, and the new words are there already, so that it is never
 * empty between the speed and the sign. The driver display keeps the last turn, arrow and words together, a moment longer */
static int hud_between(const char *dist, const char *road)
{
  if (!cm_kind) return hud_commit(0, cm_seq, dist, road);
  cm_kind = 2;
  head_of(dist, road);
  return hud_resend_committed();
}

/* leave the nav layout: the captured frame with activation and number of items at 0 */
static int hud_deactivate(void)
{
  static DWORD d[CLEAR_WORDS];
  memcpy(d, CLEAR, sizeof d);
  d[2] = 0;
  d[4] = 0;
  return hud_inject(d, CLEAR_WORDS);
}

/* drops the pictures of all keys up to this one. The car's own navigation must not guide at the same time: its keys are lower */
static int hud_delete_route(DWORD seq)
{
  DWORD d[2] = { 0x000E000F, seq };
  return hud_inject(d, 2);
}

/* ---- a turn in the car's numbers. 0: no arrow, only words ---- */
static int glyph_of(glyph *g, int sign, int angle, int leaving)
{
  memset(g, 0, sizeof *g);
  g->symbol = 1; g->plot = 1;
  switch (sign) {                                      /* route: steps of 22.5 degrees, clockwise from straight on; direction: of 45, for the driver display */
  case AA_SIGN_STRAIGHT: case AA_SIGN_MERGE: g->direction = 0; break;      /* also what Google Maps says while it looks for the way */
  case AA_SIGN_SLIGHT_RIGHT: case AA_SIGN_FORK_RIGHT: g->direction = 1; break;
  case AA_SIGN_RIGHT: g->direction = 2; break;
  case AA_SIGN_SHARP_RIGHT: case AA_SIGN_U_RIGHT: g->direction = 3; break;      /* there is no proven picture of a turn back: the nearest one */
  case AA_SIGN_SHARP_LEFT: case AA_SIGN_U_LEFT: g->direction = 5; break;
  case AA_SIGN_LEFT: g->direction = 6; break;
  case AA_SIGN_SLIGHT_LEFT: case AA_SIGN_FORK_LEFT: g->direction = 7; break;
  case AA_SIGN_ROUND_LEFT: case AA_SIGN_ROUND_RIGHT: {
    int b = round_bearing(sign == AA_SIGN_ROUND_LEFT, angle);
    if (b < 0 && leaving) { g->direction = sign == AA_SIGN_ROUND_LEFT ? 6 : 2; break; }      /* in the ring, and out at the next: that is to the outside */
    if (b < 0) return 0;
    g->symbol = 0x10; g->plot = 12; g->keep_left = sign == AA_SIGN_ROUND_LEFT;
    g->direction = (DWORD)((2 * b + 45) / 90 % 8); g->route = (DWORD)((b + 15) / 30 % 12);
    return 1; }
  default: return 0;                                   /* there, a ferry, or not known */
  }
  g->route = g->direction * 2;
  return 1;
}

/* We hear that a message was read, never whether it was passed on to the display. So the waits are long */
#define HUD_SWITCH_MS  2000u                           /* from the drawing of a picture to its showing */
#define HUD_REAP_MS    5500u                           /* and from there to the end of the old one, so that a picture may come 7.5 s late before anything is lost */
#define HUD_REFRESH_MS  700u
#define HUD_SETTLE_MS 10000u                           /* a connection has run for so long before the first word */
#define HUD_TEST_MS   36000u                           /* the drawing of the picture, and 30 s of it */
#define HUD_END_GRACE  3000u                           /* the phone may stop guiding for a moment, as when it looks for another way */

/* ---- the mark, as in guide.c ---- */
static volatile int hold, closing, state;              /* state 0: not begun, 1: the thread runs, 2: it has given up in this run */
static volatile int on_show;                           /* something of ours may be on the displays */
static void marker(wchar_t *w) { wsprintfW(w, L"%shudqueue.try", g_data); }
static void mark(int on)
{
  wchar_t w[320];
  marker(w);
  if (!on) { DeleteFileW(w); return; }
  log_flush();
  HANDLE f = CreateFileW(w, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | 0x80000000u, 0);
  if (f != INVALID_HANDLE_VALUE) { FlushFileBuffers(f); CloseHandle(f); }
}
void hud_check(void)
{
  wchar_t w[320];
  marker(w);
  if (!ihu_file_exists(w)) return;
  hold = 1;
  LOGE("[hud] the last run ended badly with the head-up display: it is left alone until the setting is chosen anew");
}
void hud_dare(void) { if (hold) { mark(0); hold = 0; } if (state == 2) state = 0; }

static int fitted(void)                                /* 2, 4 and 5 are head-up displays, 0: none, or not known yet */
{
  static u32 room[64];                                 /* an APS_SystemSetting has 108 bytes */
  static void *(*make)(void *);
  static unsigned char (*asks)(void *);
  static void (*drop)(void *);
  static int looked;
  if (!looked) {
    looked = 1;
    HANDLE as = dll_load("AppSettingLib.dll");
    make = dll_function(as, "??0APS_SystemSetting@@QAA@XZ");
    asks = dll_function(as, "?GetHeadUpDisplay@APS_SharedMemoryCarConfigGetter@@QAAEXZ");
    drop = dll_function(as, "??1APS_SystemSetting@@UAA@XZ");
  }
  if (!make || !asks || !drop) return 0;
  make(room); int k = asks(room) & 0xFF; drop(room);
  return k;
}

static void showing(int on) { behind_area *a = behind_shared(); on_show = on; if (a) a->hud = (u32)on; }

/* the stand-in calls it when the app has gone: what that left on the displays would stay there */
void hud_clear(void)
{
  behind_area *a = behind_shared();
  if (!a || !a->hud) return;
  for (int i = 0; i < 12; i++) {
    if (hud_open() && hud_deactivate()) { a->hud = 0; return; }
    Sleep(250);
  }
}

static volatile DWORD test_at;                         /* since when the test arrow is asked for; 0: it is not */
static volatile int test_way;
void hud_test(void)
{
  if (!g_set.hud_guidance) return;
  hud_dare(); hud_start();                             /* asked for by hand: a try that ended badly is forgotten */
  test_way = test_way % 4 + 1;                         /* right, left, and a roundabout that is left to the left, twice: with the number that aaayd read for that picture, and with icanflyit's. They differ, and one look tells */
  __atomic_store_n(&test_at, GetTickCount() | 1, __ATOMIC_RELEASE);
  LOG("[hud] test arrow %d is asked for", test_way);
}
static int testing(ui_state *u, DWORD now)
{
  DWORD at = __atomic_load_n(&test_at, __ATOMIC_ACQUIRE);
  if (!at || closing) return 0;
  if (!g_set.hud_guidance) { __atomic_store_n(&test_at, 0, __ATOMIC_RELEASE); return 0; }      /* switched off: the test is over too */
  if ((int)(now - at) >= (int)HUD_TEST_MS) { __atomic_compare_exchange_n(&test_at, &at, 0, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE); LOG("[hud] the test arrow has had its time"); return 0; }
  static const char *const name[5] = { "", "Test right", "Test left", "Test A", "Test B" };
  int way = test_way;
  u->stage = AA_RUNNING; u->guiding = 1; u->leaving = 0; u->sign = way == 1 ? AA_SIGN_RIGHT : way == 2 ? AA_SIGN_LEFT : AA_SIGN_ROUND_RIGHT; u->exit = 0; u->exit_angle = way > 2 ? 270 : 0; u->distance_m = 100;
  fmt(u->distance, sizeof u->distance, "100 m"); fmt(u->turn, sizeof u->turn, "%s", name[way]);
  return 1;
}

static DWORD hud_thread(void *unused)
{
  static ui_state u;
  static char road[176];
  glyph g, was, ahead;                                 /* ahead: picture `top` was drawn before its turn, and has not been shown. symbol 0: there is none */
  int active = 0, arrow = 0, had = -1, had_exit = 0, pending = 0, reap = 0, ending = 0, kind = -1, ready = 0, missing = 0;
  DWORD top = HUD_ROUTE + GetTickCount() / 1000, guide_at = 0, frame_at = 0, switch_at = 0, end_at = 0, good = 0, ran_at = 0;      /* top: the highest key so far. It starts above those of the runs before */
  (void)unused;
  memset(&was, 0, sizeof was); memset(&ahead, 0, sizeof ahead);
  deaf = 0;

  for (u32 i = 0; ; i++, Sleep(300)) {
    session_ui(&u);
    DWORD now = GetTickCount();
    if (u.stage != AA_RUNNING) ran_at = 0; else if (!ran_at) ran_at = (i ? now : now - HUD_SETTLE_MS) | 1;      /* a thread that finds it running was switched on by hand, in the middle of it */
    int test = testing(&u, now);
    int guides = g_set.hud_guidance && !closing && u.stage == AA_RUNNING && u.guiding && (test || active || (int)(now - ran_at) >= (int)HUD_SETTLE_MS);

    if (!guides) {
      if (!active) continue;
      if (g_set.hud_guidance && !closing && u.stage == AA_RUNNING) {      /* only a moment, perhaps. Not when the phone has gone or the setting is off */
        if (!ending) { ending = 1; end_at = now; }
        if (now - end_at < HUD_END_GRACE) continue;
      }
      if (hud_deactivate()) { LOG("[hud] nothing of ours is on the displays any more"); active = pending = reap = ending = 0; ahead.symbol = 0; had = -1; cm_kind = 0; cm_dist[0] = cm_road[0] = 0; showing(0); if (good != 1) { good = 0; mark(0); } }      /* else again with the next round */
      else if (deaf >= 3) { LOGE("[hud] DIMManager does not answer: given up"); state = 2; return 0; }
      continue;
    }
    ending = 0;

    if (!ready) {
      if (i % 7) continue;
      int k = fitted();
      if (k != kind) { kind = k; LOG("[hud] the car says head-up display %d%s", k, k == 2 || k == 4 || k == 5 ? "" : ": it has none, and nothing is touched"); }
      if (k != 2 && k != 4 && k != 5) continue;
      if (!hud_open()) { if (!missing++) LOG("[hud] the car's queue for turns is not there (yet)"); continue; }
      ready = 1;
      mark(1);
    }
    if (deaf >= 5) { LOGE("[hud] DIMManager does not answer: given up, until the setting is chosen anew"); hold = 1; state = 2; return 0; }

    int turning = glyph_of(&g, u.sign, u.exit_angle, u.leaving), speed = car_speed_kmh();
    if (test && test_way == 4) g.route = 12;
    if (!turning && (u.sign == AA_SIGN_ROUND_LEFT || u.sign == AA_SIGN_ROUND_RIGHT)) {      /* the number alone gives no arrow: aaayd found that Waze's is not the exit, mib2h-cluster-map that it is. It is shown, so that a drive can tell */
      char said[16] = "";
      if (u.exit_said > 0) fmt(said, sizeof said, " %d", u.exit_said);
      fmt(road, sizeof road, "Rotonde%s%s%s", said, u.turn[0] ? ", " : "", u.turn);
    }
    else if (u.exit > 0) fmt(road, sizeof road, "exit %d%s%s", u.exit, u.turn[0] ? ", " : "", u.turn); else fmt(road, sizeof road, "%s", u.turn);

    if (reap && now - switch_at >= HUD_REAP_MS) {
      int r = hud_delete_route(cm_seq - 1);            /* never in the round that changes what is shown */
      LOG("[hud] older pictures dropped: %d", r);
      if (r) reap = 0;
    }

    if (!active) {                                     /* words first: they need no picture */
      showing(1);
      int r = hud_commit(0, 0, u.distance, road);
      LOG("[hud] the displays are asked for our words: %s", r ? "taken" : "not taken, again soon");
      if (!r) { if (deaf >= 5) continue; showing(0); continue; }
      active = 1; had = -1; frame_at = now; good = now | 1;
    }
    if (good > 1 && (int)(now - good) > 8000) { good = 1; mark(0); }      /* it has been there for a while, and all goes on. `| 1` may put these a moment ahead of now: up to hud4 the mark went at once then */

    if (had < 0 || turning != arrow || (turning && memcmp(&g, &was, sizeof g)) || u.exit_said != had_exit) {      /* another turn */
      LOG("[hud] sign %d%s, exit %d, angle %d: symbol %u, route %u; %d m, %d km/h%s", u.sign, u.leaving ? ", the way out" : "", u.exit_said, u.exit_angle, g.symbol, g.route, u.distance_m, speed, turning ? "" : ", no arrow");
      reap = 0;                                        /* what is shown may still need its picture; the next one drops them all */
      if (turning && ahead.symbol && !memcmp(&g, &ahead, sizeof g)) {      /* it is there already, or almost: guide_at is when it was asked for */
        LOG("[hud] picture %u was drawn ahead", top - HUD_ROUTE);
        pending = 1; ahead.symbol = 0;
        hud_between(u.distance, road);
      } else if (turning) {
        int r = hud_guide(&g, top + 1);
        ahead.symbol = 0;
        if (!r) { LOG("[hud] the picture was not asked for: again soon"); hud_between(u.distance, road); had = -1; continue; }
        top++;
        LOG("[hud] picture %u is being drawn", top - HUD_ROUTE);
        pending = 1; guide_at = now;
        hud_between(u.distance, road);
      } else {
        pending = 0;
        hud_commit(0, cm_seq, u.distance, road);       /* no key: nothing of the last turn is left, on neither display */
        glyph out;
        if ((u.sign == AA_SIGN_ROUND_LEFT || u.sign == AA_SIGN_ROUND_RIGHT) && !ahead.symbol && glyph_of(&out, u.sign, 0, 1) && hud_guide(&out, top + 1)) { top++; ahead = out; guide_at = now; LOG("[hud] picture %u is being drawn ahead, for the way out", top - HUD_ROUTE); }
      }
      had = 1; arrow = turning; was = g; had_exit = u.exit_said; frame_at = now;
      continue;
    }

    int other = !str_eq(u.distance, cm_dist) || !str_eq(road, cm_road);
    if (pending) {
      if (now - guide_at >= HUD_SWITCH_MS) {
        int r = hud_commit(1, top, u.distance, road);
        LOG("[hud] picture %u is shown: %d", top - HUD_ROUTE, r);
        pending = 0; reap = 1; switch_at = frame_at = now;
      } else if (now - frame_at >= HUD_REFRESH_MS) { hud_between(u.distance, road); frame_at = now; }
    } else if (other || now - frame_at >= HUD_REFRESH_MS) {      /* again and again: the picture may be late */
      hud_commit(cm_kind, cm_seq, u.distance, road); frame_at = now;
    }
  }
}

void hud_start(void)                                   /* only if the setting asks for it, and not on an IHU 3.0, where nobody has tried this */
{
  int none = 0;
  if (!g_set.hud_guidance || hold || old_unit()) return;
  if (!__atomic_compare_exchange_n(&state, &none, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return;
  if (!thread_start("head-up display", hud_thread, 0, 0, 252)) __atomic_store_n(&state, 0, __ATOMIC_RELEASE);
}

void hud_end(void)                                     /* the program closes: what is shown is taken away */
{
  closing = 1;
  if (__atomic_load_n(&state, __ATOMIC_ACQUIRE) != 1) return;
  for (int i = 0; i < 18 && on_show; i++) Sleep(100);
  if (!on_show) mark(0);                               /* closed in the first seconds: that is no crash */
}
