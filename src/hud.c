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
 * So for each new turn a picture is drawn under a new key, and shown when the car says that it is there; the old one is dropped a moment after that.
 *
 * What is different here from the original:
 *   - hud_seconds before a turn its words and its arrow are put on the displays, both at once, as the arrow is drawn while the turn is still far off. With 0 they are there all the way, and straight on
 *     has an arrow too. That a turn is shown only when it is near is after pull request 60 of aaayd's (cozalp, GPL-3.0). His pictures ahead, and those of pull request 61 (Michael Schlatter Tao, GPL-3.0),
 *     are for the same end;
 *   - while the picture of a new turn is being drawn the head-up display has its words, without an arrow. There the old arrow stayed, for 3.5 s, and for good if the new picture never came. No arrow is
 *     better than the wrong one. When the picture is there is read from the queue, which is cozalp's find (see HUD_TOO_SOON); a car that does not tell has it after 2 s. 1.8 s was enough in an
 *     IHU 3.0, which is slower: github.com/SchMic2333834/SensusAndroidAutoPlus;
 *   - the lanes, if the phone tells them (Google Maps does, Waze did not), are below the arrow. They often come later than the turn: then the arrow stays while a picture
 *     with both is drawn. The original has the numbers for it, seen in a car, but draws none; in 3.8.3 they are drawn, and there the numbers for another kind of
 *     head-up display are from. The setting hud_lanes = 0 leaves them out;
 *   - what is shown is taken away when the app closes, and by the stand-in (behind/main.c) when the unit has ended the app;
 *   - the keys start higher in each run: one that was used before would show the picture of then;
 *   - the arrows that come most are drawn while there is nothing else to do, and the pictures of the last turns are kept: so a turn whose arrow is among them has it at once, while
 *     its own picture is drawn. The car has room for 20; only up to a key can they be dropped, so the oldest go first;
 *   - a roundabout has the arrow of its real exit. Waze does not say where that is, only that one comes and then when to leave it. The picture
 *     that comes with the older messages does not tell it either: it is Android Auto's own for any roundabout, the same one each time, an arrow to the right. But the card
 *     that Waze draws on the live map does show the real way out, and there it is read (round_read). Until that has been the same twice, or if it is not beyond doubt, there is a word for it, and the
 *     arrow to the side once one is in it. The top of the map is kept beside the log twice for each such roundabout, so that it can be seen on a PC whether it was read right;
 *   - the driver display shows the same turn in a line of its own below the live map, where the map has it already. The head-up display's text and arrow are other items of the message than that
 *     line's (Elliot Nash, docs/04 of sensus-hud-research), so the line can be left empty, or have the arrival. Pull request 61 has the like of it for an IHU 3.0
 *     ("HUD only"). That the head-up display then stays as it is, nobody has seen in a 3.2 yet: hud_band;
 *   - where there is no arrow, the frame has no key at all. There, and here up to hud4, the key of the last turn stayed, with its arrow off the head-up display only:
 *     the driver display went on showing it beside the new words, in a car for two minutes, over two roundabouts of Waze;
 *   - a mark on the disk (hudqueue.try; hud.try is that of the other way in 3.8.x, which says nothing about this one) until something has been shown for some seconds: after a run that ended before that, all of this is left alone until
 *     the setting is chosen anew;
 *   - the car is asked first whether it has a head-up display;
 *   - nothing is written in the first five seconds of a connection, while the picture and the live map start: a unit that restarts then has another reason;
 *   - a test for a car that stands, from the settings page, with or without a phone: four steps of 9 s, one for each way of hud_band. */
#include "unit.h"
#include "round.h"

#define LANES_MAX 12
typedef struct { DWORD symbol, route, direction, keep_left, plot; DWORD lanes, lanes_left; u8 open[LANES_MAX], take[LANES_MAX], best[LANES_MAX]; } glyph;
/* the car's numbers for an arrow, and the lanes below it: of each the arrows on it, the one to follow, and whether it is one to be in */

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
/* The fifth packed object is TbTPic_LaneInfo: words 260..361. Its first two arrays say where the lanes are put, on the driver display [0]
 * and on the head-up display [1]; then their number, and of each lane its arrows, the one to follow and whether it is to be taken. The capture has
 * three: to the left, to the right (taken), and none. With 0 of them there is no lane bar. aaayd (hud/helper.c of 3.8.3, by the car's own
 * calls) and icanflyit (by this message, seen on the windscreen of an XC60) found the same, and the capture fits aaayd's numbers for its places.
 * The second object, ThreeImagesArea, names the pictures: on the head-up display 12 on kind 4, 9 on the others */
#define W_IMAGE_DIM 86u
#define W_IMAGE_HUD 87u
#define W_LANE_X    260u
#define W_LANE_Y    276u
#define W_LANELEFT  361u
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
#define NAME_BOTH 7                                    /* "<distance> <road>" together, on the head-up display */
#define HUD_ITEMS 7                                    /* from this one on they are the head-up display's: its text, its arrow and its lanes */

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

#define DRAWN_WORD 0x00008000u
static int word_there(void) { return q_ready && LD(OFF_SYNC) == 0 && LD(OFF_DATA) == DRAWN_WORD; }      /* the last thing that went through the queue is the car's word for "drawn" */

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

static int hud_kind;                                   /* 2, 4 or 5, as the car says */
static DWORD lane_image(void) { return hud_kind == 4 ? 12 : 9; }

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
  g[W_LANECNT] = k->lanes;
  g[W_LANELEFT] = k->lanes_left;
  for (int i = 0; i < 48; i++) g[W_LANEARR + i] = 0;
  if (k->lanes) {
    DWORD n = k->lanes > 8 ? 8 : k->lanes;
    g[W_IMAGE_DIM] = 6; g[W_IMAGE_HUD] = lane_image();
    g[W_LANE_X] = 378 - 30 * n; g[W_LANE_X + 1] = (hud_kind == 4 ? 17u : 12u) * (8 - n);
    g[W_LANE_Y] = 1; g[W_LANE_Y + 1] = 0;
    for (DWORD i = 0; i < k->lanes; i++) { g[W_LANEARR + i] = k->open[i]; g[W_LANEARR + 16 + i] = k->take[i]; g[W_LANEARR + 32 + i] = k->best[i]; }
  }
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
static int  cm_band = BAND_TURN;                       /* what the car's own line below the map has, BAND_... */
static char cm_when[64], cm_left[64];                  /* the arrival, for that line: its time, and how far it is */
static int hud_tbt(const char *dist, const char *road, const DWORD *it_type, DWORD crossNo, DWORD ambNo, const char *both, DWORD seq)
{
  static DWORD a[6 + 6 * 16 + 16 * 128 + 5];           /* header + six 16-arrays + sixteen names + trailer */
  static u16 names16[16][180];
  int len[16], i, w = 0, skip = cm_band == BAND_LEFT_OUT ? HUD_ITEMS : 0;
  DWORD type[16];
#define ITEM(i) ((i) + skip < ITEMS ? (i) + skip : 15)      /* the last one of each array is nothing */

  memset(len, 0, sizeof len);
  memcpy(type, it_type, sizeof type);
  if (cm_band != BAND_TURN) { type[3] = type[4] = type[5] = 0; dist = cm_band == BAND_ARRIVAL ? cm_when : ""; road = cm_band == BAND_ARRIVAL ? cm_left : ""; }      /* no arrow and no lanes there either */
  len[NAME_NEXT] = 0;
  len[NAME_DIST] = utf8_to_u16(names16[NAME_DIST], 180, dist);
  len[NAME_ROAD] = utf8_to_u16(names16[NAME_ROAD], 180, road);
  len[NAME_BOTH] = utf8_to_u16(names16[NAME_BOTH], 180, both);      /* itemID 8 is the head-up display's own text; the driver display has 1, 2 and 3 */

  a[w++] = 0x000E0004;                                 /* funcID = TbTArea */
  a[w++] = 1;                                           /* Header presence marker (opaque, non-zero) */
  a[w++] = 1;                                           /* tbtTypeActivationIdentifier: show */
  a[w++] = 1;                                           /* tbtTypeDeActivationIdentifier */
  a[w++] = (DWORD)(ITEMS - skip);                       /* numberOfItems */
  a[w++] = 1;                                           /* Item presence marker */
  for (i = 0; i < 16; i++) a[w++] = IT_ID[ITEM(i)];
  for (i = 0; i < 16; i++) a[w++] = type[ITEM(i)];
  for (i = 0; i < 16; i++) a[w++] = IT_ALIGN[ITEM(i)];
  for (i = 0; i < 16; i++) a[w++] = IT_TRUN[ITEM(i)];
  for (i = 0; i < 16; i++) a[w++] = 0;                  /* select */
  for (i = 0; i < 16; i++) a[w++] = (DWORD)len[ITEM(i)];      /* value = each name's character count */
  for (i = 0; i < 16; i++) put_name(a, &w, names16[ITEM(i)], len[ITEM(i)]);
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
static int  cm_lanes;                                  /* of the picture under that key. 0: it has none. 1: they are shown. 2: they are out of date, and not shown. 3: as 1, and on the driver display too */
static char cm_dist[64], cm_road[176], cm_head[240];   /* the last one: the text on the head-up display, which goes ahead of the others while a picture is drawn */

static int hud_resend_committed(void)
{
  if (cm_kind == 0) return hud_tbt(cm_dist, cm_road, IT_TYPE_NEUTRAL, 0xFFFFFFFFu, HUD_AMB_ARROW, cm_head, HUD_ROUTE);
  static DWORD type[16];
  memcpy(type, IT_TYPE, sizeof type);
  if (cm_lanes) {                                      /* the driver display has them on our own card in the map: there only for the test arrow, which so tells whether the message or the head-up display is to blame */
    type[4] = cm_lanes == 3 ? 0x26 : 0;
    type[9] = cm_lanes == 2 ? 0 : 0x20 + lane_image();
  }
  return hud_tbt(cm_dist, cm_road, type, HUD_CROSS, cm_kind == 1 ? HUD_AMB_ARROW : HUD_AMB_HIDE, cm_head, cm_seq);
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
  if (cm_lanes) cm_lanes = 2;
  head_of(dist, road);
  return hud_resend_committed();
}

/* the same, but where only the lanes are others: the arrow on the head-up display is right and stays, without its lanes */
static int hud_meanwhile(int stays, const char *dist, const char *road)
{
  if (!stays) return hud_between(dist, road);
  if (cm_lanes) cm_lanes = 2;
  return hud_commit(1, cm_seq, dist, road);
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
static void ring_of(glyph *g, int left, int bearing)   /* a roundabout with its way out at bearing, as round_bearing gives it. left: one drives on the left there */
{
  memset(g, 0, sizeof *g);
  g->symbol = 0x10; g->plot = 12; g->keep_left = left != 0;
  g->direction = (DWORD)((2 * bearing + 45) / 90 % 8); g->route = (DWORD)((bearing + 15) / 30 % 12);
}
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
    ring_of(g, sign == AA_SIGN_ROUND_LEFT, b);
    return 1; }
  default: return 0;                                   /* there, a ferry, or not known */
  }
  g->route = g->direction * 2;
  return 1;
}

static int same_arrow(const glyph *a, const glyph *b) { return a->symbol == b->symbol && a->route == b->route && a->direction == b->direction && a->keep_left == b->keep_left && a->plot == b->plot; }

/* The lanes of AA_EV_LANES in the car's numbers: a bit for each of eight ways. This is aaayd's, from src/hud.c of 3.8.3. None at all if one of them is not
 * understood, or if there may be more than came */
static int read_lanes(glyph *g, const char *s)
{
  static const u8 bit[10] = { 0, 1, 128, 2, 64, 4, 32, 8, 16, 16 };      /* of LaneShape: straight on, slight left and right, left, right, sharp left, right, back to the left, to the right */
  int n = 0, back = 0;
  if (!*s) return 0;
  for (; ; s++) {
    if (!*s || *s == ' ') {
      if (!g->open[n] || g->take[n] & (g->take[n] - 1)) return 0;      /* no arrow, or two to follow */
      n++;
      if (!*s) break;
      if (n >= LANES_MAX - 1) return 0;
      continue;
    }
    int follow = *s >= 'A', shape = follow ? *s - 'A' : *s - '0';
    if (shape < 1 || shape > 9) return 0;
    g->open[n] |= bit[shape];
    if (follow) { g->take[n] |= bit[shape]; g->best[n] = 1; }
    if (shape >= 8) back |= shape - 7;
  }
  if (back == 3) return 0;
  g->lanes_left = back == 2;
  g->lanes = (DWORD)n;
  return 1;
}
static void lanes_of(glyph *g, const char *s)
{
  if (read_lanes(g, s)) return;
  g->lanes = g->lanes_left = 0;
  memset(g->open, 0, sizeof g->open); memset(g->take, 0, sizeof g->take); memset(g->best, 0, sizeof g->best);
}

/* We hear that a message was read, never whether it was passed on to the display. But when DIMManager has drawn a picture, a message of the one word 0x00008000 passes through this same queue: found
 * by cozalp in a V60 of 2021 with an IHU 3.2 (pull request 60 of aaayd's), 0.26 to 1.7 s after the picture was asked for, as a rule 0.64 s. So a picture is shown when that comes, and nothing is sent
 * before, as each message of ours writes over it. It comes for other pictures too, once a minute there. A picture that is shown too soon does no harm: what is there stays, and it is asked for again soon */
#define HUD_TOO_SOON    200u                           /* no picture is drawn as fast as that: the word was for another one */
#define HUD_GUESS_MS    900u                           /* and then it is shown after so long */
#define HUD_SWITCH_MS  2000u                           /* without the word: from the drawing of a picture to its showing */
#define HUD_QUICK_MS   2400u                           /* for so long after a picture was first shown the same is said in each round */
#define HUD_REAP_MS    5500u                           /* and from there to the end of old ones, so that a picture may come 7.5 s late before anything is lost */
#define HUD_REFRESH_MS  700u                           /* the same once more, while the picture may be late; and after that */
#define HUD_CALM_MS    1500u
#define HUD_SETTLE_MS  5000u                           /* a connection has run for so long before the first word */
#define HUD_AHEAD_MS   2500u                           /* between two pictures that are drawn ahead, and before the first of them */
#define HUD_FULL         14u                           /* so many pictures there, and the older ones are dropped, up to the newest HUD_NEWEST: the car keeps 20 */
#define HUD_NEWEST        6u
#define HUD_MOST         18u                           /* never more */
#define HUD_STEP_MS    9000u                           /* one of the four steps of the test */
#define HUD_END_GRACE  3000u                           /* the phone may stop guiding for a moment, as when it looks for another way */

/* ---- the mark, as in guide.c ---- */
static volatile int hold, closing, state;              /* state 0: not begun, 1: the thread runs, 2: it has given up in this run */
static volatile int kind_told = -1, absent;            /* for hud_trouble: what the car says it has, -1: not asked yet; its queue was not there when it was looked for last */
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
/* ---- the phone's card on the live map: in Waze it is the only thing that shows the way out of a roundabout ---- */
static int turned(int a, int b) { int d = (a - b + 540) % 360 - 180; return d < 0 ? -d : d; }
/* The bearing of the way out of the roundabout ahead as that card shows it, or -1. The same twice in a row, or it does not count: the card may still be the last turn's, or half drawn.
 * It is looked at again and again, less often once it is known. kept: the first and a later one go beside the log */
static int card_way(const ui_state *u, DWORD now)
{
  static int in, asked, way, last, kept, looks;
  static DWORD at, asked_at;
  static char road[sizeof u->turn];
  int round = (u->sign == AA_SIGN_ROUND_LEFT || u->sign == AA_SIGN_ROUND_RIGHT) && !u->leaving && !session_turn_ours();
  if (round && (!in || !str_eq(road, u->turn))) { at = asked_at = now; way = last = -1; kept = looks = asked = 0; fmt(road, sizeof road, "%s", u->turn); }
  in = round;
  if (!round) return -1;
  int told = u->exit_angle > 0;                        /* the phone says it itself: the card is only kept, for a PC */
  if (!asked && now - at >= 700 && now - asked_at >= (told ? 1500u : way < 0 && looks < 20 ? 500u : 2000u) && (!told || kept < 2)) { asked = 1; asked_at = now; map_top_ask(); }
  int w, h, x, y;
  u8 *p = asked ? map_top_take(&w, &h) : 0;
  if (!p) return way;
  asked = 0; looks++;
  if (!told) {
    session_map_corner(&x, &y);
    int size = g_set.live_dpi * 100 / 140, b = round_read(p, w, h, (w - 640) / 2 + x + 30 * size / 100, y + 26 * size / 100, size);
    if (b >= 0 && last >= 0 && turned(b, last) <= 12 && (way < 0 || turned(b, way) > 20)) { LOG("[hud] the way out on the phone's card: %d degrees from straight on, after %u ms and %d looks", b, now - at, looks); way = b; }
    last = b;
    if (way < 0 && looks < 20) { asked = 1; asked_at = now; map_top_ask(); }      /* once more, soon */
  }
  if (kept < 1 ? now - at >= 1500 || way >= 0 : kept < 2 && now - at >= 7000) {
    int no = log_card(p, w, h);
    kept++;
    if (no) LOG("[hud] the top of the live map is kept beside the log, number %d: sign %d, angle told %d, read %d", no, u->sign, u->exit_angle, way);
  }
  ihu_free(p);
  return way;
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

int hud_trouble(void)
{
  if (!g_set.hud_guidance) return HUD_FINE;
  if (state == 2) return HUD_DEAF;
  if (hold) return HUD_HELD;
  if (kind_told >= 0 && kind_told != 2 && kind_told != 4 && kind_told != 5) return HUD_NONE;
  return absent ? HUD_ABSENT : HUD_FINE;
}

int hud_line(void) { return g_set.hud_guidance && !old_unit() && hud_trouble() == HUD_FINE; }      /* 1: the car draws a line of its own over the lower edge of the map for as long as a turn of ours is shown, with words in it or black */
int hud_band(void)
{
  if (!hud_line()) return BAND_NOTHING;
  if (g_set.map != MAP_LIVE || !g_set.display) return BAND_TURN;      /* no map that has the turn: it is the only place for it */
  return g_set.hud_band == BAND_ARRIVAL && g_set.map_song && session_map_low() ? BAND_NOTHING : g_set.hud_band;      /* with a song below the map the phone's own arrival is above that, and to be seen */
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

static volatile DWORD test_at;                         /* since when the test is asked for; 0: it is not */
static volatile int test_stop;                         /* the page's button, pressed while it runs */
/* One touch for all: the four things that the car's own line below the map can have, one after the other in the order of the settings page, each with its number and an arrow of its own on the windscreen.
 * So one look in a car that stands says at which number that line was gone and the arrow was there. A car that drives needs the windscreen for the road and the route: the test does not begin then,
 * and it ends as soon as the car moves off */
int hud_test_left(void)
{
  DWORD at = __atomic_load_n(&test_at, __ATOMIC_ACQUIRE);
  int trouble = hud_trouble(), stands = car_stands();
  if (!g_set.hud_guidance || old_unit() || trouble == HUD_NONE || trouble == HUD_ABSENT) return TEST_NONE;      /* held or deaf: the test is one more try */
  int left = (int)(4 * HUD_STEP_MS - (GetTickCount() - at));
  if (at && !test_stop && left > -2000) { left = (left + 999) / 1000; return left < 1 ? 1 : left > 36 ? 36 : left; }      /* much later than that: nobody is there who ends it */
  return stands < 0 ? TEST_UNKNOWN : stands ? TEST_READY : TEST_DRIVES;
}
void hud_test(int stop)
{
  if (stop) { if (test_at) test_stop = 1; return; }
  int can = hud_test_left();
  if (can) { LOG("[hud] the test is asked for, and not begun: %s", can > 0 ? "it runs already" : can == TEST_NONE ? "there is nothing to test" : can == TEST_DRIVES ? "the car drives" : "the car's speed is not known"); return; }
  hud_dare(); hud_start();                             /* asked for by hand: a try that ended badly is forgotten */
  test_stop = 0;
  __atomic_store_n(&test_at, GetTickCount() | 1, __ATOMIC_RELEASE);
  LOG("[hud] the test is asked for: four steps of %u s", HUD_STEP_MS / 1000);
}
static const char *band_name(int b) { return b == BAND_TURN ? "the turn" : b == BAND_ARRIVAL ? "the arrival" : b == BAND_LEFT_OUT ? "nothing (left out)" : "nothing (sent empty)"; }
static int testing(ui_state *u, DWORD now)             /* 1 to 4: the step it is at; 0: no test */
{
  static int told;
  DWORD at = __atomic_load_n(&test_at, __ATOMIC_ACQUIRE);
  if (!at || closing) return 0;
  int stands = car_stands();
  if (!g_set.hud_guidance || test_stop || stands != 1) {      /* switched off: the test is over too */
    told = 0; __atomic_store_n(&test_at, 0, __ATOMIC_RELEASE);
    LOG("[hud] the test is stopped: %s", !g_set.hud_guidance || test_stop ? "by hand" : stands ? "the car's speed is not known any more" : "the car drives");
    return 0;
  }
  int step = (int)(now - at) < 0 ? 1 : (int)((now - at) / HUD_STEP_MS) + 1;
  if (step > 4) { told = 0; __atomic_compare_exchange_n(&test_at, &at, 0, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE); LOG("[hud] the test has had its time"); return 0; }
  static const char *const what[5] = { "", "to the right", "to the left", "a roundabout, left at three quarters", "straight on" };
  if (step != told) { told = step; LOG("[hud] test %d of 4: the car's own line has %s; the arrow is %s", step, band_name(step - 1), what[step]); }
  u->stage = AA_RUNNING; u->guiding = 1; u->leaving = 0; u->sign = step == 1 ? AA_SIGN_RIGHT : step == 2 ? AA_SIGN_LEFT : step == 3 ? AA_SIGN_ROUND_RIGHT : AA_SIGN_STRAIGHT; u->exit = 0; u->exit_angle = step == 3 ? 270 : 0; u->distance_m = 100; u->seconds = 0;
  fmt(u->lanes, sizeof u->lanes, "%s", step == 1 ? "4 1 F" : step == 2 ? "E 1 5" : "");      /* three lanes: to the left, straight on, to the right; the one to take is lit */
  fmt(u->distance, sizeof u->distance, "100 m"); fmt(u->turn, sizeof u->turn, "Test %d", step);
  if (!u->arrival[0]) fmt(u->arrival, sizeof u->arrival, "12:34 \xC2\xB7 5,6 km");
  return step;
}

/* ---- the pictures that the car has of ours: those with a key from floor + 1 to top. Which one is under a key is remembered for the last twenty ---- */
static struct { glyph g; DWORD at, ms; } pic[20];      /* ms: after so many the car said that it is drawn, 0: it has not (yet), 1: something was said too soon */
static DWORD top, floor_, drawn_at;                    /* drawn_at: when the last one was asked for */
static int draw(const glyph *g, DWORD now)             /* asks for one, under the next key. 1: the message was taken */
{
  if (top - floor_ >= HUD_MOST || !hud_guide(g, top + 1)) return 0;
  top++; drawn_at = now;
  pic[top % 20].g = *g; pic[top % 20].at = GetTickCount(); pic[top % 20].ms = 0;
  return 1;
}
static int there(DWORD k, DWORD now)                   /* has it been drawn, as far as is known? */
{
  DWORD ms = pic[k % 20].ms;
  return ms > 1 || now - pic[k % 20].at >= (ms ? HUD_GUESS_MS : HUD_SWITCH_MS);
}
static int same_glyph(DWORD k, const glyph *g) { return !memcmp(&pic[k % 20].g, g, sizeof *g); }
static DWORD drawn(const glyph *g, DWORD now)          /* the key of the newest one that is there with this arrow, if possible with these lanes. 0: none */
{
  for (int any = 0; any < 2; any++)
    for (DWORD k = top; k > floor_; k--) if ((any ? same_arrow(&pic[k % 20].g, g) : same_glyph(k, g)) && there(k, now)) return k;
  return 0;
}
static DWORD asked_for(const glyph *g) { DWORD k = top; while (k > floor_ && !same_glyph(k, g)) k--; return k > floor_ ? k : 0; }
static u32 words_heard, words_missed;                  /* pictures that the car told of, and that it did not */
static void listen(void)                               /* has the car said that the newest picture is drawn? */
{
  if (top == floor_ || pic[top % 20].ms || !word_there()) return;
  DWORD ms = GetTickCount() - pic[top % 20].at;
  pic[top % 20].ms = ms < HUD_TOO_SOON ? 1 : ms;
  if (ms >= HUD_TOO_SOON) words_heard++;
  LOG("[hud] the car says that picture %u is drawn, after %u ms%s", top - HUD_ROUTE, ms, ms < HUD_TOO_SOON ? ": too soon to be this one" : "");
}
static void rest(void)                                 /* between two rounds. While a picture is being drawn the queue is looked at, no more than that, and the round begins as soon as it is */
{
  for (int n = 0; n < 7; n++) {
    if (top == floor_ || pic[top % 20].ms || GetTickCount() - pic[top % 20].at >= HUD_SWITCH_MS) { Sleep(300 - 40 * n); return; }
    Sleep(40);
    listen();
    if (pic[top % 20].ms > 1) return;
  }
}
static int drop(DWORD upto)                            /* all of them up to this key: the car knows no other way */
{
  int r = upto <= floor_ || hud_delete_route(upto);
  if (r && upto > floor_) { LOG("[hud] pictures up to %u are dropped, %u are left", upto - HUD_ROUTE, top - upto); floor_ = upto; }
  return r;
}
static void draw_ahead(DWORD now)                      /* one of those that come most, if it is not there. The last three are roundabouts */
{
  static const int often[] = { AA_SIGN_RIGHT, AA_SIGN_LEFT, 0, 90, 270, AA_SIGN_STRAIGHT };
  for (int i = 0; i < 6; i++) {
    glyph g;
    if (i >= 2 && i < 5) ring_of(&g, g_set.right_hand_drive, often[i]); else glyph_of(&g, often[i], 0, 0);
    DWORD k = top;
    while (k > floor_ && !same_arrow(&pic[k % 20].g, &g)) k--;
    if (k > floor_) continue;
    if (draw(&g, now)) LOG("[hud] picture %u is drawn ahead: symbol %u, route %u", top - HUD_ROUTE, g.symbol, g.route);
    return;
  }
}

/* hud_seconds: a turn is on the displays only when it is near, by the seconds that the phone reckons or by the metres of those at 50 km/h, whichever says so first. Then the car's own line lies over
 * the map only shortly before each turn. This too is cozalp's (pull request 60). Once it is there it stays until the turn is much farther away than that, as when the next one follows soon.
 * 1: near, 0: not, -1: the phone has not said yet how far it is.
 * Both apps begin many a new turn with 0 m and some 0 to 5 s, and a second or two later it is 120 m, or 710 m: all eleven in the logs of a car were put right within 2 s. So nothing is
 * shown of it for HUD_VAGUE_MS. What still is 0 m then is there indeed */
#define HUD_VAGUE_MS   3000
static int near_now(const ui_state *u, DWORD now, int shown)
{
  static DWORD unknown;
  static int sign;
  static char road[sizeof u->turn];
  int s = g_set.hud_seconds;
  if (!s) return 1;
  if (u->distance_m < 0 && u->seconds <= 0) {
    if (!unknown || sign != u->sign || !str_eq(road, u->turn)) { unknown = now | 1; sign = u->sign; fmt(road, sizeof road, "%s", u->turn); }
    int ms = (int)(now - unknown);
    return ms < 600 ? -1 : u->seconds < 0 && ms < HUD_VAGUE_MS ? 0 : 1;      /* seconds 0: not a word of it, as with an app that never says how far it is */
  }
  unknown = 0;
  if (shown) s = 2 * s + 10;
  return (u->seconds > 0 && u->seconds <= s) || (u->distance_m >= 0 && u->distance_m <= 14 * s);
}

/* In a roundabout the phone tells its way out as a turn of its own (`leaving`): Google Maps for the 19 and 24 seconds that a car was in one, Waze for 4 to 9, always with 0 m. Which exit it is, one wants to
 * know before the roundabout; in it a new arrow comes too late, and it says less. So what was there before it stays as it is until the next turn is told, without the distance. If nothing was there,
 * nothing comes. 1: it stays, -1: nothing is to be there, 0: this is another turn. shown: the displays have our words */
static int in_the_ring(ui_state *u, int *way, int shown)
{
  static ui_state was;
  static int kept, its_way, told;
  if (!u->leaving || !u->guiding) {
    if (told) { told = 0; LOG("[hud] the roundabout is behind us"); }
    kept = shown && u->guiding && (u->sign == AA_SIGN_ROUND_LEFT || u->sign == AA_SIGN_ROUND_RIGHT);
    if (kept) { was = *u; its_way = *way; }
    return 0;
  }
  if (!told) { told = 1; LOG("[hud] in the roundabout: %s", kept ? "what was there before it stays, without the distance" : "nothing was there before it, and nothing comes"); }
  if (!kept) return -1;
  u->leaving = 0; u->sign = was.sign; u->exit = was.exit; u->exit_angle = was.exit_angle; u->distance_m = u->seconds = 0; u->distance[0] = 0;
  memcpy(u->turn, was.turn, sizeof u->turn); memcpy(u->lanes, was.lanes, sizeof u->lanes);
  *way = its_way;
  return 1;
}

static DWORD hud_thread(void *unused)
{
  static ui_state u;
  static char road[176];
  glyph g, was;
  int active = 0, arrow = 0, had = -1, had_exit = 0, stays = 0, pending = 0, ending = 0, kind = -1, ready = 0, missing = 0, proved = 0;      /* stays: the arrow on the head-up display is right already, while its picture is drawn anew. pending: picture `next` is to be shown. proved: something has been on the displays in this run */
  DWORD next = 0, frame_at = 0, switch_at = 0, end_at = 0, good = 0, ran_at = 0, on_at = 0;
  (void)unused;
  memset(&was, 0, sizeof was);
  top = floor_ = HUD_ROUTE + GetTickCount() / 1000;    /* above the keys of the runs before */
  deaf = 0;

  for (u32 i = 0; ; i++, rest()) {
    session_ui(&u);
    DWORD now = GetTickCount();
    listen();
    if (good > 1 && (int)(now - good) > 8000) { good = 1; mark(0); }      /* it has been there for a while, and all goes on. `| 1` may put these a moment ahead of now: up to hud4 the mark went at once then */
    if (u.stage != AA_RUNNING) ran_at = 0; else if (!ran_at) ran_at = (i ? now : now - HUD_SETTLE_MS) | 1;      /* a thread that finds it running was switched on by hand, in the middle of it */
    int way = card_way(&u, now), test = testing(&u, now), band = test ? test - 1 : hud_band(), ring = test ? 0 : in_the_ring(&u, &way, active);
    int guides = g_set.hud_guidance && !closing && u.stage == AA_RUNNING && u.guiding && (test || active || (int)(now - ran_at) >= (int)HUD_SETTLE_MS), anew = active && band != cm_band;      /* anew: something else is chosen for the car's own line. What was there would stay */
    int close = !guides || test ? 1 : ring < 0 ? 0 : near_now(&u, now, active);

    if (!guides) {
      if (!active && top == floor_) { ending = 0; continue; }
      if (g_set.hud_guidance && !closing && u.stage == AA_RUNNING) {      /* only a moment, perhaps. Not when the phone has gone or the setting is off */
        if (!ending) { ending = 1; end_at = now; }
        if (now - end_at < HUD_END_GRACE) continue;
      }
    } else if (close < 0) continue;                    /* a moment more */
    if (active && (!guides || anew || !close)) {
      if (!hud_deactivate()) {                         /* again with the next round */
        if (deaf >= 3) { LOGE("[hud] DIMManager does not answer: given up"); state = 2; return 0; }
        continue;
      }
      if (guides && !anew) LOG("[hud] the next turn is far off, or how far is not known, %d m, %d s: nothing of ours is on the displays until it is near", u.distance_m, u.seconds);
      else LOG("[hud] nothing of ours is on the displays any more");
      active = pending = 0; had = -1; cm_kind = cm_lanes = 0; cm_dist[0] = cm_road[0] = cm_when[0] = cm_left[0] = 0;
      showing(0);
    }
    if (!guides) {
      if (!drop(top) && deaf >= 3) { LOGE("[hud] DIMManager does not answer: given up"); state = 2; return 0; }      /* the next route begins with new ones */
      if (good != 1) { good = 0; mark(0); }
      ending = 0;
      if (words_heard + words_missed) LOG("[hud] in this run the car told of %u pictures that they were drawn, and %u were shown without that", words_heard, words_missed);
      continue;
    }
    ending = 0;

    if (!ready) {
      if (i % 7) continue;
      int k = fitted();
      hud_kind = kind_told = k;
      if (k != kind) { kind = k; LOG("[hud] the car says head-up display %d%s", k, k == 2 || k == 4 || k == 5 ? "" : ": it has none, and nothing is touched"); }
      if (k != 2 && k != 4 && k != 5) continue;
      absent = !hud_open();
      if (absent) { if (!missing++) LOG("[hud] the car's queue for turns is not there (yet)"); continue; }
      ready = 1;
      mark(1); good = now | 1;
      if (hud_deactivate()) hud_delete_route(floor_);  /* what a run before this one may have left, on the displays and of pictures: there is room for 20 */
      LOG("[hud] a turn is shown %s; the car's own line has %s", g_set.hud_seconds ? "when it is near" : "from far on", band_name(band));
    }
    if (deaf >= 5) { LOGE("[hud] DIMManager does not answer: given up, until the setting is chosen anew"); hold = 1; state = 2; return 0; }

    int round = (u.sign == AA_SIGN_ROUND_LEFT || u.sign == AA_SIGN_ROUND_RIGHT), turning = glyph_of(&g, u.sign, u.exit_angle, u.leaving), read = !turning && round && !test && way >= 0;
    if (read) { ring_of(&g, u.sign == AA_SIGN_ROUND_LEFT, way); turning = 1; }
    if (turning && (g_set.hud_lanes || test)) lanes_of(&g, u.lanes);
    if (top - floor_ >= HUD_FULL && turning && arrow && had > 0 && memcmp(&g, &was, sizeof g) && same_arrow(&g, &was)) { g = was; if (cm_lanes) cm_lanes = 2; }      /* lanes that change every second: none for a moment */
    else if (cm_lanes == 2 && cm_kind == 1 && !pending && turning && had > 0 && !memcmp(&g, &pic[cm_seq % 20].g, sizeof g)) cm_lanes = test ? 3 : 1;      /* and they are what they were again */
    if (!turning && round) fmt(road, sizeof road, "Rotonde%s%s", u.turn[0] ? ", " : "", u.turn);
    else if (u.exit > 0) fmt(road, sizeof road, "exit %d%s%s", u.exit, u.turn[0] ? ", " : "", u.turn); else fmt(road, sizeof road, "%s", u.turn);

    char left[64];
    const char *dot = u.arrival;                       /* "19:34 · 5,2 km" */
    while (*dot && !(dot[0] == ' ' && dot[1] == (char)0xC2 && dot[2] == (char)0xB7)) dot++;
    fmt(left, sizeof left, "%s", *dot ? dot + 4 : "");
    int other = band == BAND_ARRIVAL && (!str_eq(left, cm_left) || (long)strlen(cm_when) != (long)(dot - u.arrival) || memcmp(cm_when, u.arrival, (size_t)(dot - u.arrival)));
    fmt(cm_left, sizeof cm_left, "%s", left); fmt(cm_when, sizeof cm_when, "%s", u.arrival); cm_when[dot - u.arrival] = 0;

    if (!close) {                                      /* far off: nothing is shown, and its arrow is drawn already */
      if (turning && !ring && !asked_for(&g)) {
        if (top - floor_ >= HUD_MOST) drop(top - HUD_NEWEST);
        if (draw(&g, now)) LOG("[hud] picture %u is drawn ahead for the next turn, %d m, %d s: sign %d, angle %d, symbol %u, route %u, lanes %u", top - HUD_ROUTE, u.distance_m, u.seconds, u.sign, read ? way : u.exit_angle, g.symbol, g.route, g.lanes);
      } else if (now - drawn_at >= HUD_AHEAD_MS) { if (top - floor_ >= HUD_FULL) drop(top - HUD_NEWEST); else draw_ahead(now); }
      continue;
    }

    if (!active) {                                     /* words first: they need no picture */
      if (!proved) { proved = 1; mark(1); }
      showing(1);
      cm_band = band;
      int r = hud_commit(0, 0, u.distance, road);
      LOG("[hud] the displays are asked for our words, %d m and %d s before the turn, with %s in the car's own line: %s", u.distance_m, u.seconds, band_name(band), r ? "taken" : "not taken, again soon");
      if (!r) { if (deaf >= 5) continue; showing(0); continue; }
      active = 1; had = -1; frame_at = switch_at = on_at = now; good = now | 1;
    }

    if (had < 0 || turning != arrow || (turning && memcmp(&g, &was, sizeof g)) || u.exit != had_exit) {      /* another turn */
      LOG("[hud] sign %d%s, exit %d, angle %d%s: symbol %u, route %u, lanes %u (%s); %d m, %d km/h%s", u.sign, u.leaving ? ", the way out" : "", u.exit, read ? way : u.exit_angle, read ? " from straight on, read from the card" : "", g.symbol, g.route, g.lanes, u.lanes, u.distance_m, car_speed_kmh(), turning ? "" : ", no arrow");
      if (turning) {
        stays = had > 0 && arrow && cm_kind == 1 && same_arrow(&g, &was);
        if (top - floor_ >= HUD_MOST) {                /* another turn time after time, with no moment in between to drop what is old */
          if (!cm_kind || cm_seq < floor_ + HUD_NEWEST) { stays = pending = cm_lanes = 0; hud_commit(0, cm_seq, u.distance, road); }
          if (!drop(cm_kind ? cm_seq - 1 : top)) continue;
        }
        DWORD k = drawn(&g, now);
        if (stays && k && !same_glyph(k, &g)) k = 0;
        int fresh = k && same_glyph(k, &g) && pic[k % 20].ms > 1 && (int)(pic[k % 20].at - on_at) >= 0;      /* just this one is there, by the car's own word, and nothing was taken off the displays since: it need not be drawn again */
        if (k) {                                       /* the car has this arrow already */
          if (!stays && cm_kind == 1 && !same_arrow(&pic[cm_seq % 20].g, &g)) hud_between(u.distance, road);      /* or so we think: were it not there, the last turn's would stay */
          cm_lanes = !pic[k % 20].g.lanes ? 0 : !same_glyph(k, &g) ? 2 : test ? 3 : 1;
          hud_commit(1, k, u.distance, road); stays = 1; switch_at = now;
          LOG("[hud] picture %u is there already, and shown at once", k - HUD_ROUTE);
        } else hud_meanwhile(stays, u.distance, road);
        pending = 0;
        if (!fresh) {                                  /* the last of what is sent: the next message in the queue is the car's word that it is drawn */
          if (!draw(&g, now)) { LOG("[hud] the picture was not asked for: again soon"); if (!stays || k) had = -1; continue; }
          pending = 1; next = top;
          LOG("[hud] picture %u is being drawn", top - HUD_ROUTE);
        }
      } else {
        pending = cm_lanes = 0; switch_at = now;
        hud_commit(0, cm_seq, u.distance, road);       /* no key: nothing of the last turn is left, on neither display */
      }
      had = 1; arrow = turning; was = g; had_exit = u.exit; frame_at = now;
      continue;
    }

    other |= !str_eq(u.distance, cm_dist) || !str_eq(road, cm_road);
    if (pending) {
      if (there(next, now)) {
        DWORD ms = pic[next % 20].ms;
        cm_lanes = !was.lanes ? 0 : test ? 3 : 1;
        int r = hud_commit(1, next, u.distance, road);
        if (ms <= 1) words_missed++;
        LOG("[hud] picture %u is shown %u ms after it was asked for, %s: %d", next - HUD_ROUTE, GetTickCount() - pic[next % 20].at, ms > 1 ? "as the car said that it is drawn" : "without a word from the car", r);
        pending = 0; switch_at = frame_at = now;
      }
      continue;                                        /* nothing else is sent meanwhile: it would hide the car's word */
    }
    if (other || (cm_kind && now - switch_at < HUD_QUICK_MS) || now - frame_at >= (now - switch_at < HUD_REAP_MS ? HUD_REFRESH_MS : HUD_CALM_MS)) { hud_commit(cm_kind, cm_seq, u.distance, road); frame_at = now; }      /* again and again: the picture may be late */
    else if (top - floor_ >= HUD_FULL && now - switch_at >= HUD_REAP_MS) drop(cm_kind && cm_seq <= top - HUD_NEWEST ? cm_seq - 1 : top - HUD_NEWEST);      /* never in the round that changes what is shown, and never what is */
    else if (top - floor_ < HUD_FULL && now - switch_at >= HUD_AHEAD_MS && now - drawn_at >= HUD_AHEAD_MS) draw_ahead(now);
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
