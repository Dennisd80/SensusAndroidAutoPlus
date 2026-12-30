/* turnpic.c - see turnpic.h. No memory of its own, no floating point. What comes from the phone is not trusted: every length is looked at. */
#include "turnpic.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

/* ---- a PNG: the pieces of its stream one after the other, unpacked (RFC 1951), and the filters undone ---- */
typedef struct { const u8 *p, *end, *file_end; u32 bits; int have, bad; } feed;      /* p to end: this piece of the stream */
static u32 be(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static int is(const u8 *p, const char *t) { return p[0] == t[0] && p[1] == t[1] && p[2] == t[2] && p[3] == t[3]; }

static int next_byte(feed *f)
{
  while (f->p == f->end) {                             /* the four bytes of its check sum, and the next piece */
    const u8 *n = f->end + 4;
    if ((u32)(f->file_end - f->end) < 4 + 12 || !is(n + 4, "IDAT") || be(n) > (u32)(f->file_end - n) - 12) { f->bad = 1; return 0; }
    f->p = n + 8; f->end = f->p + be(n);
  }
  return *f->p++;
}
static u32 bits(feed *f, int n)
{
  while (f->have < n) { f->bits |= (u32)next_byte(f) << f->have; f->have += 8; if (f->bad) return 0; }
  u32 v = f->bits & ((1u << n) - 1);
  f->bits >>= n; f->have -= n;
  return v;
}

typedef struct { u16 count[16], sym[288]; } code;
static int code_of(code *c, const u8 *len, int n)      /* 0: such lengths make no code */
{
  int at[16], left = 1;
  for (int i = 0; i < 16; i++) c->count[i] = 0;
  for (int i = 0; i < n; i++) c->count[len[i]]++;
  for (int i = 1; i < 16; i++) { left = left * 2 - c->count[i]; if (left < 0) return 0; }
  at[1] = 0;
  for (int i = 1; i < 15; i++) at[i + 1] = at[i] + c->count[i];
  for (int i = 0; i < n; i++) if (len[i]) c->sym[at[len[i]]++] = (u16)i;
  return 1;
}
static int symbol(feed *f, const code *c)
{
  int v = 0, first = 0, index = 0;
  for (int i = 1; i < 16; i++) {
    v |= (int)bits(f, 1);
    if (f->bad) return -1;
    int n = c->count[i];
    if (v - n < first) return c->sym[index + (v - first)];
    index += n; first = (first + n) << 1; v <<= 1;
  }
  return -1;
}

static int unpack(feed *f, u8 *to, u32 size)           /* 1: just so many bytes came, or more */
{
  static const u16 base[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
  static const u8 more[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
  static const u16 far_base[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
  static const u8 order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
  code words, ways;
  u8 len[320];
  u32 n = 0;
  int last;
  bits(f, 16);                                         /* zlib's own two bytes */
  do {
    last = (int)bits(f, 1);
    int kind = (int)bits(f, 2);
    if (f->bad || kind == 3) return 0;
    if (!kind) {
      f->bits = 0; f->have = 0;
      u32 l = bits(f, 16), not = bits(f, 16);
      if (f->bad || (l ^ not) != 0xFFFF) return 0;
      while (l--) { u8 b = (u8)next_byte(f); if (f->bad) return 0; if (n < size) to[n++] = b; }
      continue;
    }
    if (kind == 1) {
      for (int i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
      if (!code_of(&words, len, 288)) return 0;
      for (int i = 0; i < 30; i++) len[i] = 5;
      if (!code_of(&ways, len, 30)) return 0;
    } else {
      int a = (int)bits(f, 5) + 257, b = (int)bits(f, 5) + 1, c = (int)bits(f, 4) + 4, i = 0;
      if (f->bad || a > 286 || b > 30) return 0;
      for (; i < c; i++) len[order[i]] = (u8)bits(f, 3);
      for (; i < 19; i++) len[order[i]] = 0;
      if (f->bad || !code_of(&words, len, 19)) return 0;
      for (i = 0; i < a + b; ) {
        int s = symbol(f, &words), again = 0, what = 0;
        if (s < 0) return 0;
        if (s < 16) { len[i++] = (u8)s; continue; }
        if (s == 16) { if (!i) return 0; what = len[i - 1]; again = 3 + (int)bits(f, 2); }
        else again = s == 17 ? 3 + (int)bits(f, 3) : 11 + (int)bits(f, 7);
        if (f->bad || i + again > a + b) return 0;
        while (again--) len[i++] = (u8)what;
      }
      if (!len[256] || !code_of(&ways, len + a, b) || !code_of(&words, len, a)) return 0;
    }
    for (;;) {
      int s = symbol(f, &words);
      if (s < 0) return 0;
      if (s < 256) { if (n < size) to[n++] = (u8)s; continue; }
      if (s == 256) break;
      if (s > 285) return 0;
      u32 l = base[s - 257] + bits(f, more[s - 257]);
      int d = symbol(f, &ways);
      if (d < 0 || d > 29) return 0;
      u32 back = far_base[d] + bits(f, d < 4 ? 0 : d / 2 - 1);
      if (f->bad || back > n) return 0;
      for (; l && n < size; l--, n++) to[n] = to[n - back];
    }
  } while (!last && n < size);
  return n == size;
}

int turnpic_read(const u8 *p, unsigned n, u8 *work, unsigned size, int *wide, int *high)
{
  static const u8 parts[7] = { 1, 0, 3, 1, 2, 0, 4 };
  const u8 *colours = 0, *clear = 0, *at = p + 8;
  u32 n_colours = 0, n_clear = 0;
  feed f;
  if (n < 8 + 25 + 12 || be(p) != 0x89504E47 || be(p + 4) != 0x0D0A1A0A || be(p + 8) != 13 || !is(p + 12, "IHDR")) return 0;
  u32 w = be(p + 16), h = be(p + 20), deep = p[24], kind = p[25];
  if (w < 16 || h < 16 || w > TURNPIC_MOST || h > TURNPIC_MOST || p[26] || p[27] || p[28]) return 0;      /* p[28]: interlaced */
  if (kind > 6 || !parts[kind] || (deep != 8 && deep != 16 && (kind == 2 || kind == 4 || kind == 6 || (deep != 1 && deep != 2 && deep != 4))) || (kind == 3 && deep == 16)) return 0;
  for (;;) {                                           /* up to the first piece of the stream */
    if ((u32)(p + n - at) < 12 || be(at) > (u32)(p + n - at) - 12) return 0;
    u32 l = be(at);
    if (is(at + 4, "IDAT")) { f.p = at + 8; f.end = f.p + l; break; }
    if (is(at + 4, "PLTE")) { colours = at + 8; n_colours = l / 3; }
    if (is(at + 4, "tRNS")) { clear = at + 8; n_clear = l; }
    at += 12 + l;
  }
  f.file_end = p + n; f.bits = 0; f.have = f.bad = 0;
  if (kind == 3 && !colours) return 0;
  u32 step = parts[kind] * deep, row = (w * step + 7) / 8, raw = (row + 1) * h, out = w * h * 4, back = (step + 7) / 8;
  if (size < out + raw) return 0;
  u8 *r = work + out;                                  /* the rows as they come, behind the picture that is made of them */
  if (!unpack(&f, r, raw)) return 0;
  for (u32 y = 0; y < h; y++) {
    u8 *t = r + y * (row + 1), how = *t++;
    const u8 *up = y ? t - (row + 1) : 0;
    if (how > 4) return 0;
    for (u32 x = 0; x < row; x++) {
      int a = x >= back ? t[x - back] : 0, b = up ? up[x] : 0, c = up && x >= back ? up[x - back] : 0, add = 0;
      if (how == 1) add = a; else if (how == 2) add = b; else if (how == 3) add = (a + b) / 2;
      else if (how == 4) { int q = a + b - c, pa = q > a ? q - a : a - q, pb = q > b ? q - b : b - q, pc = q > c ? q - c : c - q; add = pa <= pb && pa <= pc ? a : pb <= pc ? b : c; }
      t[x] = (u8)(t[x] + add);
    }
    u8 *o = work + y * w * 4;
    for (u32 x = 0; x < w; x++, o += 4) {              /* 16 bits a part: the upper eight are enough */
      const u8 *s = t + x * step / 8;
      if (deep == 16) { u8 v[4]; for (u32 i = 0; i < parts[kind]; i++) v[i] = s[2 * i]; o[0] = v[0]; o[1] = v[kind & 2 ? 1 : 0]; o[2] = v[kind & 2 ? 2 : 0]; o[3] = kind == 6 ? v[3] : kind == 4 ? v[1] : 255; }
      else if (kind == 2 || kind == 6) { o[0] = s[0]; o[1] = s[1]; o[2] = s[2]; o[3] = kind == 6 ? s[3] : 255; }
      else if (kind == 4) { o[0] = o[1] = o[2] = s[0]; o[3] = s[1]; }
      else {
        u32 v = (u32)*s >> (8 - deep - x * step % 8) & ((1u << deep) - 1);
        if (kind == 3) { if (v >= n_colours) return 0; o[0] = colours[3 * v]; o[1] = colours[3 * v + 1]; o[2] = colours[3 * v + 2]; o[3] = v < n_clear ? clear[v] : 255; }
        else { o[0] = o[1] = o[2] = (u8)(v * 255 / ((1u << deep) - 1)); o[3] = n_clear == 2 && v == ((u32)clear[0] << 8 | clear[1]) ? 0 : 255; }
      }
    }
  }
  *wide = (int)w; *high = (int)h;
  return 1;
}

/* ---- where the arrow leaves the ring ---- */
enum { WAYS = 24 };                                    /* steps of 15 degrees, from the bottom to the right */
static const short SIN[WAYS] = { 0, 265, 512, 724, 887, 989, 1024, 989, 887, 724, 512, 265, 0, -265, -512, -724, -887, -989, -1024, -989, -887, -724, -512, -265 };
static int sin_of(int k) { return SIN[(k + WAYS) % WAYS]; }
static int cos_of(int k) { return SIN[(k + WAYS / 4) % WAYS]; }
static int off(const u8 *a, const u8 *b)               /* how much two points differ, with what is clear in them counted as black */
{
  int most = a[3] > b[3] ? a[3] - b[3] : b[3] - a[3];
  for (int i = 0; i < 3; i++) { int d = (a[i] * a[3] - b[i] * b[3]) / 255; if (d < 0) d = -d; if (d > most) most = d; }
  return most;
}
static int spread(u8 *m, int w, int h, u32 *todo, int from, u8 was, u8 as, int corners, int *box)      /* fills what hangs together; how many points that are */
{
  int n = 0, done = 0;
  todo[n++] = (u32)from; m[from] = as;
  while (done < n) {
    int at = (int)todo[done++], x = at % w, y = at / w;
    if (box) { if (x < box[0]) box[0] = x; if (x > box[1]) box[1] = x; if (y < box[2]) box[2] = y; if (y > box[3]) box[3] = y; box[4] += x; box[5] += y; }
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
      if (!(i || j) || (i && j && !corners) || x + i < 0 || x + i >= w || y + j < 0 || y + j >= h) continue;
      int next = at + j * w + i;
      if (m[next] == was) { m[next] = as; todo[n++] = (u32)next; }
    }
  }
  return n;
}

int turnpic_way(const u8 *rgba, int w, int h, int cw, u8 *work, unsigned size)
{
  enum { EMPTY, FAINT, ROUTE, OUTER, HOLE, SEEN };
  u32 points = (u32)w * (u32)h;
  if (w < 16 || h < 16 || w > TURNPIC_MOST || h > TURNPIC_MOST || size < points * 6) return -1;
  u32 *todo = (u32 *)work;                             /* work begins on a multiple of four */
  u8 *m = work + points * 4, *t = m + points;
  const u8 *corner = rgba, *ink = 0;
  int low = -1, best = 0;
  for (int k = 1; k < 4; k++) if (off(corner, rgba + 4 * ((k & 1 ? w - 1 : 0) + (k & 2 ? h - 1 : 0) * w)) > 24) return -2;      /* no plain ground */
  for (u32 i = 0; i < points; i++) if ((m[i] = off(rgba + 4 * i, corner) > 24)) low = (int)(i / (u32)w);
  if (low < h / 2) return -3;
  for (int y = low - h / 20; y <= low; y++) for (int x = 0; x < w; x++) { int d = off(rgba + 4 * (y * w + x), corner); if (d > best) { best = d; ink = rgba + 4 * (y * w + x); } }
  if (best < 96) return -3;                            /* the way in, at the bottom, is a part of the route: its colour is the route's */
  for (u32 i = 0; i < points; i++) if (m[i] && off(rgba + 4 * i, ink) <= 64) m[i] = ROUTE;

  /* the middle of the ring is the middle of what it closes in. There may be small gaps beside the arrow, so in need all lines are made thicker */
  int box[6], found = 0;
  for (int thick = 0; thick <= w / 20 && !found; thick += 1 + w / 128) {
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
      int any = 0;
      for (int j = -thick; j <= thick && !any; j++) for (int i = -thick; i <= thick && !any; i++) if (i * i + j * j <= thick * thick && x + i >= 0 && x + i < w && y + j >= 0 && y + j < h) any = m[(y + j) * w + x + i] != EMPTY;
      t[y * w + x] = any ? FAINT : EMPTY;
    }
    for (int x = 0; x < w; x++) for (int k = 0; k < 2; k++) if (t[x + k * (h - 1) * w] == EMPTY) spread(t, w, h, todo, x + k * (h - 1) * w, EMPTY, OUTER, 0, 0);
    for (int y = 0; y < h; y++) for (int k = 0; k < 2; k++) if (t[y * w + k * (w - 1)] == EMPTY) spread(t, w, h, todo, y * w + k * (w - 1), EMPTY, OUTER, 0, 0);
    int most = 0;
    for (u32 i = 0; i < points; i++) if (t[i] == EMPTY) {
      int b[6] = { w, 0, h, 0, 0, 0 };
      int n = spread(t, w, h, todo, (int)i, EMPTY, HOLE, 0, b), bw = b[1] - b[0] + 1, bh = b[3] - b[2] + 1;
      if (n > most && n > (int)points / 400 && bw * 5 > bh * 3 && bh * 5 > bw * 3) { most = n; for (int k = 0; k < 4; k++) box[k] = b[k]; found = 1 + thick; }
    }
  }
  if (!found) return -4;
  int cx = box[0] + box[1], cy = box[2] + box[3], in = (box[1] - box[0] + box[3] - box[2] + 2) / 4 + found - 1;      /* cx, cy: doubled */

  /* how far the ring reaches, and which part of it the route takes */
  int reach[WAYS], on = 0;
  u8 taken[WAYS];
  for (int k = 0; k < WAYS; k++) {
    int r = in > 2 ? in - 2 : 1, begun = 0, route = 0, all = 0;
    for (; r < w; r++) {
      int x = (cx * 512 + sin_of(k) * r + 512) >> 10, y = (cy * 512 + cos_of(k) * r + 512) >> 10;
      if (x < 0 || y < 0 || x >= w || y >= h) break;
      u8 v = m[y * w + x];
      if (v == EMPTY) { if (begun || r > in * 2 + 4) break; continue; }
      begun = 1; all++; route += v == ROUTE;
    }
    reach[k] = r; taken[k] = all && route * 2 > all; on += taken[k];
  }
  for (int i = 1; i < WAYS; i++) for (int k = i; k > 0 && reach[k] < reach[k - 1]; k--) { int s = reach[k]; reach[k] = reach[k - 1]; reach[k - 1] = s; }
  int ring = reach[WAYS / 3];                          /* most ways end at the ring's edge, those with a road on it further out */
  if (ring <= in || ring > in * 4 + 8) return -5;

  /* outside the ring the route has two parts: the way in, and the arrow */
  int limit = ring * 2 + ring / 8 + 2, arrow = 0, arrow_way = -1, in_way = -1, parts = 0;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { int dx = 2 * x - cx, dy = 2 * y - cy; t[y * w + x] = m[y * w + x] == ROUTE && dx * dx + dy * dy > limit * limit; }
  for (u32 i = 0; i < points; i++) if (t[i] == 1) {
    int b[6] = { w, 0, h, 0, 0, 0 };
    int n = spread(t, w, h, todo, (int)i, 1, SEEN, 1, b), way = 0, far_ = -2147483647 - 1;
    if (n * 60 < ring * ring) continue;                /* an edge */
    int dx = b[4] * 2 / n - cx, dy = b[5] * 2 / n - cy;
    for (int k = 0; k < WAYS; k++) { int d = dx * sin_of(k) + dy * cos_of(k); if (d > far_) { far_ = d; way = k; } }
    parts++;
    if (b[3] >= low - 1 - h / 50 && in_way < 0 && (way <= 3 || way >= WAYS - 3)) { in_way = way; continue; }
    if (n > arrow) { arrow = n; arrow_way = way; }
  }
  if (in_way < 0 || arrow_way < 0 || parts != 2) return -6;
  int k = cw ? (WAYS - arrow_way) % WAYS : arrow_way;  /* steps from the way in to the way out, as one drives */
  if (k == 0) k = WAYS;
  if (k < 2) return -7;                                /* out where one came in, but the wrong way round */

  /* what the route takes of the ring has to lead there. Where the whole ring has one colour that says nothing */
  if (on < WAYS - 2) {
    int wrong = 0;
    for (int i = 2; i < WAYS - 1; i++) { if (i >= k - 1 && i <= k + 1) continue; if (taken[cw ? (WAYS - i) % WAYS : i] != (i < k)) wrong++; }
    if (wrong > 4) return -8;
  }
  return k * 15;
}
