// Exact replica of the physics QWOP runs, for searching input sequences offline.
//
// This is an ALTERED, re-implemented derivative of Box2D (contact solver, joints, dynamic tree, island order)
// and is not the original software. Box2D: Copyright (c) 2006-2007 Erin Catto, http://www.gphysics.com
// zlib licence, see licenses/BOX2D.txt. No QWOP source code or assets are included; body sizes, joint limits and the
// starting pose below are values measured from the running game.
#include "sim.h"
#include "trig.h"
#include <cstdlib>
Shape SH[NB + 1];
BodyC BC[NB + 1];
JointC JC[12];
static const R AS = 2.0 / 180.0 * M_PI, LS = 0.005, MA = 8.0 / 180.0 * M_PI, RAD = 0.005, TR = 0.01, TY = 10.74275,
               THX = 16, THY = 1.6;
static R BAUM = 1.0;
thread_local bool NOSH = false;
static inline R cl(R a, R l, R h) { return a < l ? l : a > h ? h : a; }
static inline void sync(Body& b) { csincos(b.a, b.c1y, b.c1x); }
struct XF {
  V p;
  R c, s;
};
static inline V mul(const XF& x, V v) { return {x.p.x + (x.c * v.x + -x.s * v.y), x.p.y + (x.s * v.x + x.c * v.y)}; }
static inline V mulL(const XF& x, V v) { return {x.p.x + x.c * v.x + -x.s * v.y, x.p.y + x.s * v.x + x.c * v.y}; }
static inline V rot(const XF& x, V v) { return {x.c * v.x + -x.s * v.y, x.s * v.x + x.c * v.y}; }
static inline XF xf(const World& w, int i, int tile) {
  if (i == NB) return {{32.0 * tile, TY}, 1, 0};
  return {w.b[i].c, w.b[i].c1x, w.b[i].c1y};
}
static inline V vert(int s, int i) {
  const Shape& h = SH[s];
  switch (i) {
    case 0:
      return {-h.hx, -h.hy};
    case 1:
      return {h.hx, -h.hy};
    case 2:
      return {h.hx, h.hy};
    default:
      return {-h.hx, h.hy};
  }
}
static const V NRM[4] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
static R edgeSep(int s1, const XF& x1, int e, int s2, const XF& x2) {
  V n = rot(x1, NRM[e]);
  R nx = x2.c * n.x + x2.s * n.y, ny = -x2.s * n.x + x2.c * n.y;
  int idx = 0;
  R md = 1e300;
  for (int i = 0; i < 4; i++) {
    V v = vert(s2, i);
    R d = v.x * nx + v.y * ny;
    if (d < md) {
      md = d;
      idx = i;
    }
  }
  V a = mul(x1, vert(s1, e)), b = mul(x2, vert(s2, idx));
  return (b.x - a.x) * n.x + (b.y - a.y) * n.y;
}
static R maxSep(int& edge, int s1, const XF& x1, int s2, const XF& x2) {
  R dx = x2.p.x - x1.p.x, dy = x2.p.y - x1.p.y;
  R lx = dx * x1.c + dy * x1.s, ly = dx * -x1.s + dy * x1.c;
  int e = 0;
  R m = -1e300;
  for (int i = 0; i < 4; i++) {
    R d = NRM[i].x * lx + NRM[i].y * ly;
    if (d > m) {
      m = d;
      e = i;
    }
  }
  R s = edgeSep(s1, x1, e, s2, x2);
  int pe = e ? e - 1 : 3;
  R sp = edgeSep(s1, x1, pe, s2, x2);
  int ne = (e + 1) & 3;
  R sn = edgeSep(s1, x1, ne, s2, x2);
  int be, inc;
  R bs;
  if (sp > s && sp > sn) {
    inc = -1;
    be = pe;
    bs = sp;
  } else if (sn > s) {
    inc = 1;
    be = ne;
    bs = sn;
  } else {
    edge = e;
    return s;
  }
  for (;;) {
    e = inc == -1 ? (be ? be - 1 : 3) : ((be + 1) & 3);
    s = edgeSep(s1, x1, e, s2, x2);
    if (s > bs) {
      be = e;
      bs = s;
    } else
      break;
  }
  edge = be;
  return bs;
}
struct CV {
  V v;
  int id;
};
static int clip(CV* o, const CV* in, V n, R off) {
  int k = 0;
  R d0 = n.x * in[0].v.x + n.y * in[0].v.y - off, d1 = n.x * in[1].v.x + n.y * in[1].v.y - off;
  if (d0 <= 0) o[k++] = in[0];
  if (d1 <= 0) o[k++] = in[1];
  if (d0 * d1 < 0) {
    R t = d0 / (d0 - d1);
    o[k].v = {in[0].v.x + t * (in[1].v.x - in[0].v.x), in[0].v.y + t * (in[1].v.y - in[0].v.y)};
    o[k].id = d0 > 0 ? in[0].id : in[1].id;
    k++;
  }
  return k;
}
static void collide(Contact& c, const XF& xa, const XF& xb) {
  c.n = 0;
  int ea, eb;
  R sa = maxSep(ea, c.a, xa, c.b, xb);
  if (sa > TR) return;
  R sb = maxSep(eb, c.b, xb, c.a, xa);
  if (sb > TR) return;
  int s1, s2, e1, flip;
  const XF *x1, *x2;
  if (sb > .98 * sa + .001) {
    s1 = c.b;
    s2 = c.a;
    x1 = &xb;
    x2 = &xa;
    e1 = eb;
    c.type = 2;
    flip = 1;
  } else {
    s1 = c.a;
    s2 = c.b;
    x1 = &xa;
    x2 = &xb;
    e1 = ea;
    c.type = 1;
    flip = 0;
  }
  V n = rot(*x1, NRM[e1]);
  R nx = x2->c * n.x + x2->s * n.y, ny = -x2->s * n.x + x2->c * n.y;
  int idx = 0;
  R md = 1e300;
  for (int i = 0; i < 4; i++) {
    R d = nx * NRM[i].x + ny * NRM[i].y;
    if (d < md) {
      md = d;
      idx = i;
    }
  }
  int i2 = (idx + 1) & 3;
  CV in[2] = {{mul(*x2, vert(s2, idx)), e1 | idx << 8 | 0 << 16}, {mul(*x2, vert(s2, i2)), e1 | i2 << 8 | 1 << 16}};
  V v1 = vert(s1, e1), v2 = vert(s1, (e1 + 1) & 3);
  V lt = {v2.x - v1.x, v2.y - v1.y};
  R L = 1 / sqrt(lt.x * lt.x + lt.y * lt.y);
  lt.x *= L;
  lt.y *= L;
  V ln = {lt.y, -lt.x};
  V pp = {.5 * (v1.x + v2.x), .5 * (v1.y + v2.y)};
  V t = rot(*x1, lt);
  V t2 = {-t.x, -t.y};
  V nn = {t.y, -t.x};
  V a = mul(*x1, v1), b = mul(*x1, v2);
  R fo = nn.x * a.x + nn.y * a.y, s1o = -t.x * a.x - t.y * a.y + TR, s2o = t.x * b.x + t.y * b.y + TR;
  CV c1[3], c2[3];
  if (clip(c1, in, t2, s1o) < 2) return;
  if (clip(c2, c1, t, s2o) < 2) return;
  c.ln = ln;
  c.lpnt = pp;
  int k = 0;
  for (int i = 0; i < 2; i++) {
    R sep = nn.x * c2[i].v.x + nn.y * c2[i].v.y - fo;
    if (sep <= TR) {
      MP& m = c.p[k];
      R tx = c2[i].v.x - x2->p.x, ty = c2[i].v.y - x2->p.y;
      m.lp = {tx * x2->c + ty * x2->s, tx * -x2->s + ty * x2->c};
      m.id = c2[i].id | flip << 24;
      k++;
    }
  }
  c.n = k;
}
struct CP {
  V lp, rA, rB;
  R ni, ti, nm, tm, em;
};
struct CC {
  int a, b;
  Contact* m;
  V n;
  int cnt;
  R fr;
  R k11, k12, k22, n11, n12, n22;
  CP p[2];
};
static inline bool ov(V al, V ah, V bl, V bh) {
  return !(bl.x - ah.x > 0 || bl.y - ah.y > 0 || al.x - bh.x > 0 || al.y - bh.y > 0);
}
static void aabb(const Body& b, int i, R cx, R cy, R c, R s, V& lo, V& hi) {
  for (int k = 0; k < 4; k++) {
    V v = vert(i, k);
    R x = cx + (c * v.x + -s * v.y), y = cy + (s * v.x + c * v.y);
    if (!k) {
      lo = hi = {x, y};
    } else {
      lo.x = lo.x < x ? lo.x : x;
      lo.y = lo.y < y ? lo.y : y;
      hi.x = hi.x > x ? hi.x : x;
      hi.y = hi.y > y ? hi.y : y;
    }
  }
  lo.x -= RAD;
  lo.y -= RAD;
  hi.x += RAD;
  hi.y += RAD;
}
static void refresh(World& w, int i, uint32_t& moved) {
  Body& b = w.b[i];
  V l1, h1, l2, h2;
  aabb(b, i, b.c0.x, b.c0.y, b.oc, b.os, l1, h1);
  aabb(b, i, b.c.x, b.c.y, b.c1x, b.c1y, l2, h2);
  b.tlo = {std::min(l1.x, l2.x), std::min(l1.y, l2.y)};
  b.thi = {std::max(h1.x, h2.x), std::max(h1.y, h2.y)};
  if (b.flo.x <= b.tlo.x && b.flo.y <= b.tlo.y && b.fhi.x >= b.thi.x && b.fhi.y >= b.thi.y) return;
  R ex = .1 + 2 * fabs(b.c.x - b.c0.x), ey = .1 + 2 * fabs(b.c.y - b.c0.y);
  b.flo = {b.tlo.x - ex, b.tlo.y - ey};
  b.fhi = {b.thi.x + ex, b.thi.y + ey};
  moved |= 1u << i;
}
static bool RSTART;
static void add(World& w, int a, int b, int tile) {
  // The body with the lower proxy number comes first in a contact. Pressing R renumbers them, so that every limb and
  // the head (but not the torso) come before the hurdle top.
  if (RSTART && a == HTOP && b < TORSO) std::swap(a, b);
  for (int k = 0; k < w.nc; k++) {
    Contact& c = w.c[k];
    if (c.tile == tile && ((c.a == a && c.b == b) || (c.a == b && c.b == a))) return;
  }
  if (w.nc >= MAXC) return;
  memmove(w.c + 1, w.c, sizeof(Contact) * w.nc);
  w.nc++;
  Contact& c = w.c[0];
  memset(&c, 0, sizeof c);
  c.a = a;
  c.b = b;
  c.tile = tile;
}
static const R FTY = TY - THY - RAD - .1;
static void pairs(World& w, uint32_t moved) {
  for (int i = 0; i < NB; i++)
    if (moved >> i & 1) {
      Body& b = w.b[i];
      if (b.fhi.y >= FTY) {
        int lo = (int)ceil((b.flo.x - 16.105) / 32), hi = (int)floor((b.fhi.x + 16.105) / 32);
        for (int t = NOSH ? hi : std::min(hi, w.base + 1); t >= (NOSH ? lo : std::max(lo, w.base - 1)); t--)
          add(w, NB, i, t);
      }
      if (i < HTOP) {
        if (b.fhi.x > 490 && b.flo.x < w.b[HTOP].fhi.x + 1) {
          {
            const int h = HTOP;
            if (ov(b.flo, b.fhi, w.b[h].flo, w.b[h].fhi)) add(w, h, i, 0);
          }
        }
      } else if (i == HTOP)
        for (int k = 0; k < HTOP; k++)
          if (ov(b.flo, b.fhi, w.b[k].flo, w.b[k].fhi)) add(w, i, k, 0);
    }
}
static const TN T0[35] = {
    {{0.2834680209263867, -0.7694560783234787}, {2.9405692062093682, 4.8925201906997815}, 30, -1, -1},
    {{-2.7556414758103345, 6.108845863862311}, {0.5046929470285932, 9.025540475388825}, 23, -1, -1},
    {{-2.507631772384073, 2.9783957346300105}, {2.362553657648263, 7.717368007496306}, 22, -1, -1},
    {{-0.9879654129434807, -5.227734085771592}, {3.350426145598051, -1.77231721794861}, 32, -1, -1},
    {{-0.7689923024779193, -3.4760750869166013}, {1.5846335866374048, 1.356084440299767}, 28, -1, -1},
    {{2.4006845260510166, 7.151736373958566}, {5.453159159562317, 9.025944267033873}, 24, -1, -1},
    {{2.2220024598451666, 2.906292202234506}, {4.029712179636573, 8.144731108488092}, 29, -1, -1},
    {{2.677569188006774, -4.7518577698600915}, {6.158152840954981, -0.8612694429610863}, 32, -1, -1},
    {{0.46682311413044864, -1.166098951882915}, {4.662974411510326, 4.462280289247959}, 30, -1, -1},
    {{4.585401512950296, -4.809301214203633}, {7.0746156938994895, -0.9374067120282833}, 26, -1, -1},
    {{2.708130278719558, -7.051802929095265}, {5.068130278719558, -4.191802929095266}, 31, -1, -1},
    {{0.025045498061576382, -5.5327436499510085}, {4.997299747138455, 1.7908401431594216}, 28, -1, -1},
    {{500.2224999999999, 1.3025000000000002}, {501.5075, 8.8125}, 34, -1, -1},
    {{498.21999999999997, 8.37}, {501.78000000000003, 9.180000000000001}, 34, -1, -1},
    {{-46.37625, -5.473749999999999}, {-33.616249999999994, 9.686250000000001}, 33, -1, -1},
    {{-48.105000000000004, 9.037749999999999}, {-15.895, 12.44775}, 33, -1, -1},
    {{-16.105, 9.037749999999999}, {16.105, 12.44775}, 23, -1, -1},
    {{15.895, 9.037749999999999}, {48.105000000000004, 12.44775}, 24, -1, -1},
    {{-48.105000000000004, -7.051802929095265}, {501.78000000000003, 12.44775}, -1, 19, 34},
    {{-48.105000000000004, -7.051802929095265}, {48.105000000000004, 12.44775}, 18, 20, 33},
    {{-16.105, -7.051802929095265}, {48.105000000000004, 12.44775}, 19, 21, 25},
    {{-16.105, 2.9783957346300105}, {48.105000000000004, 12.44775}, 20, 22, 24},
    {{-16.105, 2.9783957346300105}, {16.105, 12.44775}, 21, 2, 23},
    {{-16.105, 6.108845863862311}, {16.105, 12.44775}, 22, 1, 16},
    {{2.4006845260510166, 7.151736373958566}, {48.105000000000004, 12.44775}, 21, 5, 17},
    {{-2.755, -7.051802929095265}, {7.0746156938994895, 8.144731108488092}, 20, 26, 31},
    {{-2.755, -5.5327436499510085}, {7.0746156938994895, 8.144731108488092}, 25, 27, 9},
    {{-2.755, -5.5327436499510085}, {4.997299747138455, 8.144731108488092}, 26, 28, 29},
    {{-0.7689923024779193, -5.5327436499510085}, {4.997299747138455, 1.7908401431594216}, 27, 11, 4},
    {{0.2834680209263867, -1.166098951882915}, {4.662974411510326, 8.144731108488092}, 27, 30, 6},
    {{0.2834680209263867, -1.166098951882915}, {4.662974411510326, 4.8925201906997815}, 29, 8, 0},
    {{-0.9879654129434807, -7.051802929095265}, {6.158152840954981, -0.8612694429610863}, 25, 10, 32},
    {{-0.9879654129434807, -5.227734085771592}, {6.158152840954981, -0.8612694429610863}, 31, 7, 3},
    {{-48.105000000000004, -5.473749999999999}, {-15.895, 12.44775}, 19, 14, 15},
    {{498.21999999999997, 1.3025000000000002}, {501.78000000000003, 9.180000000000001}, 18, 13, 12}};
static const int ROOT0 = 18;

static void tremove(World& w, int L) {
  TN* n = w.tn;
  int p = n[L].par;
  if (L == w.root) {
    w.root = -1;
    return;
  }
  int g = n[p].par;
  int sib = n[p].c1 == L ? n[p].c2 : n[p].c1;
  if (g >= 0) {
    if (n[g].c1 == p)
      n[g].c1 = sib;
    else
      n[g].c2 = sib;
    n[sib].par = g;
    w.fre = p;
    while (g >= 0) {
      TN& q = n[g];
      V ol = q.lo, oh = q.hi;
      const TN &a = n[q.c1], &b = n[q.c2];
      q.lo = {std::min(a.lo.x, b.lo.x), std::min(a.lo.y, b.lo.y)};
      q.hi = {std::max(a.hi.x, b.hi.x), std::max(a.hi.y, b.hi.y)};
      if (ol.x <= q.lo.x && ol.y <= q.lo.y && oh.x >= q.hi.x && oh.y >= q.hi.y) break;
      g = q.par;
    }
  } else {
    w.root = sib;
    n[sib].par = -1;
    w.fre = p;
  }
}
static void tinsert(World& w, int L) {
  TN* n = w.tn;
  V c = {.5 * (n[L].lo.x + n[L].hi.x), .5 * (n[L].lo.y + n[L].hi.y)};
  int s = w.root;
  while (n[s].c1 >= 0) {
    const TN &a = n[n[s].c1], &b = n[n[s].c2];
    double n1 = fabs((a.lo.x + a.hi.x) / 2 - c.x) + fabs((a.lo.y + a.hi.y) / 2 - c.y),
           n2 = fabs((b.lo.x + b.hi.x) / 2 - c.x) + fabs((b.lo.y + b.hi.y) / 2 - c.y);
    s = n1 < n2 ? n[s].c1 : n[s].c2;
  }
  int g = n[s].par, m = w.fre;
  auto comb = [&](int i, int a, int b) {
    n[i].lo = {std::min(n[a].lo.x, n[b].lo.x), std::min(n[a].lo.y, n[b].lo.y)};
    n[i].hi = {std::max(n[a].hi.x, n[b].hi.x), std::max(n[a].hi.y, n[b].hi.y)};
  };
  n[m].par = g;
  comb(m, L, s);
  if (g >= 0) {
    if (n[g].c1 == s)
      n[g].c1 = m;
    else
      n[g].c2 = m;
  } else
    w.root = m;
  n[m].c1 = s;
  n[m].c2 = L;
  n[s].par = m;
  n[L].par = m;
  int k = m;
  while (g >= 0) {
    if (n[g].lo.x <= n[k].lo.x && n[g].lo.y <= n[k].lo.y && n[g].hi.x >= n[k].hi.x && n[g].hi.y >= n[k].hi.y) break;
    comb(g, n[g].c1, n[g].c2);
    k = g;
    g = n[g].par;
  }
}
static void pairT(World& w, int a, int b) {  // leaf indices
  auto tl = [&](int i) { return w.base - 1 + (i - 15); };
  if (a > b) std::swap(a, b);
  if (a == 14 || b == 14) return;
  if (b >= 15) {
    if (a >= 15) return;
    add(w, NB, a, tl(b));
    return;
  }
  if (b == HTOP && a < HTOP) add(w, HTOP, a, 0);
}
static void query(World& w, int L) {
  if (L < HTOP && w.tn[L].hi.y < FTY && (w.tn[L].hi.x < w.tn[HTOP].lo.x || w.tn[L].lo.x > w.tn[HTOP].hi.x)) return;
  const TN* n = w.tn;
  V lo = n[L].lo, hi = n[L].hi;
  int st[40], k = 0;
  st[k++] = w.root;
  while (k) {
    int i = st[--k];
    if (!ov(n[i].lo, n[i].hi, lo, hi)) continue;
    if (n[i].c1 < 0) {
      if (i != L) pairT(w, L, i);
    } else {
      st[k++] = n[i].c1;
      st[k++] = n[i].c2;
    }
  }
}
static void shift(World& w, int d = 1) {
  w.base += d;
  for (int k = 0; k < w.nc; k++)
    if (w.c[k].a == NB || w.c[k].b == NB) w.c[k].tile += d;
  for (int q = 0; q < 3; q++) {
    double x = 32.0 * (w.base - 1 + q);
    tremove(w, 15 + q);
    w.tn[15 + q].lo = {x + -16.0 - RAD - .1, FTY};
    w.tn[15 + q].hi = {x + 16.0 + RAD + .1, TY + THY + RAD + .1};
    tinsert(w, 15 + q);
    query(w, 15 + q);
  }
}
static const int NE[NB + 1] = {2, 1, 2, 2, 1, 1, 2, 2, 2, 1, 1, 5, 1, 1, 0};
static const int JE[NB + 1][5] = {{2, 6}, {0}, {0, 2}, {4, 9},           {4},  {1}, {1, 3}, {5, 8},
                                  {3, 7}, {5}, {10},   {6, 7, 8, 9, 10}, {11}, {11}};
void World::step(int act) {
  static const int Q[9] = {0, 1, -1, 0, 0, 1, 1, -1, -1}, O[9] = {0, 0, 0, 1, -1, 1, -1, 1, -1};
  int q = Q[act], o = O[act];
  j[6].sp = 2.5 * q;
  j[7].sp = -2.5 * q;
  j[8].sp = 2.0 * q;
  j[9].sp = -2.0 * q;
  j[2].sp = 2.5 * o;
  j[3].sp = -2.5 * o;
  if (o > 0) {
    j[6].lo = -1.3;
    j[6].hi = .7;
    j[7].lo = -1;
    j[7].hi = 1;
  } else if (o < 0) {
    j[6].lo = -.8;
    j[6].hi = 1.2;
    j[7].lo = -1.5;
    j[7].hi = .5;
  }
  const bool cam =
      b[TORSO].c.y >= -5;  // the camera, and with it the track, stops following while he is higher than this
  if (!NOSH && cam && base < 33 && b[TORSO].c.x > 14 + 32.0 * base) shift(*this);  // the camera also stops near 104.7 m: no track right of x = 1104
  if (!NOSH && cam && base > -1 && b[TORSO].c.x < 14 + 32.0 * (base - 1))
    shift(*this, -1);  // the camera stops at the wall, so there is no track left of x = -80
  b[HEAD].tq += -4 * (b[HEAD].a + .2);
  solve();
  t++;
  // The wall behind the start (x -46.27..-33.72, top at y -5.37) is not simulated: stop the run before anything touches
  // it.
  if (b[TORSO].c.x < -12 && b[TORSO].c.x > -70)
    for (int i = 0; i < HTOP; i++)
      if (b[i].tlo.x < -33.7 && b[i].thi.x > -46.3 && b[i].thi.y > -5.4) fallen = true;
}

void World::solve() {
  const R dt = .04, id = 1.0 / .04;
  int n = 0;
  for (int k = 0; k < nc; k++) {
    Contact& q = c[k];
    bool aw = q.a == NB || q.b == NB || b[q.a].awake || b[q.b].awake;
    if (!aw) {
      if (n != k) c[n] = q;
      n++;
      continue;
    }
    V al, ah, bl, bh, tl, th, ul, uh;
    if (q.a == NB) {
      al = {32.0 * q.tile - 16.105, FTY};
      ah = {32.0 * q.tile + 16.105, TY + 1.705};
      tl = {32.0 * q.tile - 16.005, TY - 1.605};
      th = {32.0 * q.tile + 16.005, TY + 1.605};
    } else {
      al = b[q.a].flo;
      ah = b[q.a].fhi;
      tl = b[q.a].tlo;
      th = b[q.a].thi;
    }
    if (q.b == NB) {
      bl = {32.0 * q.tile - 16.105, FTY};
      bh = {32.0 * q.tile + 16.105, TY + 1.705};
      ul = {32.0 * q.tile - 16.005, TY - 1.605};
      uh = {32.0 * q.tile + 16.005, TY + 1.605};
    } else {
      bl = b[q.b].flo;
      bh = b[q.b].fhi;
      ul = b[q.b].tlo;
      uh = b[q.b].thi;
    }
    if (!ov(al, ah, bl, bh)) {
      continue;
    }
    int on = q.n;
    MP old[2] = {q.p[0], q.p[1]};
    bool was = q.touching;
    q.n = 0;
    if (ov(tl, th, ul, uh)) {
      collide(q, xf(*this, q.a, q.tile), xf(*this, q.b, q.tile));
      for (int i = 0; i < q.n; i++) {
        q.p[i].ni = q.p[i].ti = 0;
        for (int m = 0; m < on; m++)
          if (old[m].id == q.p[i].id) {
            q.p[i].ni = old[m].ni;
            q.p[i].ti = old[m].ti;
            break;
          }
      }
    }
    q.touching = q.n > 0;
    if (q.touching != was) {
      if (q.a < NB && !b[q.a].awake) {
        b[q.a].awake = true;
        b[q.a].slp = 0;
      }
      if (q.b < NB && !b[q.b].awake) {
        b[q.b].awake = true;
        b[q.b].slp = 0;
      }
    }
    if (q.touching && !was) {
      int p = q.a == NB ? q.b : q.b == NB ? q.a : -1;
      if (p >= 0 && p < HTOP) {
        if (p == HEAD || p == RARM || p == LARM || p == RFORE || p == LFORE) {
          if (jumped && FINISH_ANY && !fallen) {
            landed = early = true;
          } else if (!fallen) {
            fallen = true;
            fallPart = p;
          }
        }
        legx = std::max(legx, b[p].c.x);
        if (p == LFOOT && (q.a == NB || q.b == NB) && b[p].c.x > 975 && !fallen) {
          XF f = xf(*this, q.type == 1 ? q.b : q.a, q.tile);
          R x = mulL(f, q.p[0].lp).x;
          if (x > 989) jumped = true;
          if (x > 1000) landed = true;
        }
      }
    }
    if (n != k) c[n] = q;
    n++;
  }
  nc = n;
  // islands
  uint32_t bi = 0, ci = 0, ji = 0;
  uint32_t moved = 0;
  int st[32];
  for (int seed = 0; seed < NB; seed++) {
    if (bi >> seed & 1 || !b[seed].awake) continue;
    int sp = 0, order[NB], no = 0, co[MAXC], ncn = 0, jo[12], nj = 0;
    st[sp++] = seed;
    bi |= 1u << seed;
    while (sp) {
      int x = st[--sp];
      order[no++] = x;
      if (!b[x].awake) {
        b[x].awake = true;
        b[x].slp = 0;
      }
      for (int k = 0; k < nc; k++) {
        Contact& q = c[k];
        if ((q.a != x && q.b != x) || (ci >> k & 1) || !q.touching) continue;
        co[ncn++] = k;
        ci |= 1u << k;
        int o = q.a == x ? q.b : q.a;
        if (o == NB || (bi >> o & 1)) continue;
        st[sp++] = o;
        bi |= 1u << o;
      }
      for (int e = 0; e < NE[x]; e++) {
        int J = JE[x][e];
        if (ji >> J & 1) continue;
        jo[nj++] = J;
        ji |= 1u << J;
        int o = JC[J].a == x ? JC[J].b : JC[J].a;
        if (bi >> o & 1) continue;
        st[sp++] = o;
        bi |= 1u << o;
      }
    }
    for (int i = 0; i < no; i++) {
      Body& q = b[order[i]];
      const BodyC& B = BC[order[i]];
      q.v.x += dt * 0;
      q.v.y += dt * (10 + B.im * 0);
      q.w += dt * B.iI * q.tq;
    }
    static thread_local Body SB;
    SB.v = {0, 0};
    SB.w = 0;
    CC cc[MAXC];
    auto P = [&](int i) -> Body& { return i == NB ? SB : b[i]; };
    for (int i = 0; i < ncn; i++) {
      Contact& q = c[co[i]];
      CC& d = cc[i];
      d.a = q.a;
      d.b = q.b;
      d.m = &q;
      XF xa = xf(*this, q.a, q.tile), xb = xf(*this, q.b, q.tile);
      const XF &x1 = q.type == 1 ? xa : xb, &x2 = q.type == 1 ? xb : xa;
      V nr = rot(x1, q.ln);
      V pp = mulL(x1, q.lpnt);
      d.n = q.type == 1 ? nr : V{-nr.x, -nr.y};
      d.cnt = q.n;
      d.fr = sqrt(SH[q.a].fr * SH[q.b].fr);
      const BodyC &A = BC[q.a], &B = BC[q.b];
      for (int m = 0; m < q.n; m++) {
        CP& p = d.p[m];
        p.ni = q.p[m].ni;
        p.ti = q.p[m].ti;
        p.lp = q.p[m].lp;
        V cl_ = mulL(x2, p.lp);
        R dd = .5 * (RAD - (cl_.x - pp.x) * nr.x - (cl_.y - pp.y) * nr.y - RAD);
        V wp = {cl_.x + dd * nr.x, cl_.y + dd * nr.y};
        p.rA = {wp.x - xa.p.x, wp.y - xa.p.y};
        p.rB = {wp.x - xb.p.x, wp.y - xb.p.y};
        R ra = p.rA.x * d.n.y - p.rA.y * d.n.x, rb = p.rB.x * d.n.y - p.rB.y * d.n.x;
        ra *= ra;
        rb *= rb;
        p.nm = 1 / (A.im + B.im + A.iI * ra + B.iI * rb);
        R ke = A.m * A.im + B.m * B.im;
        ke += A.m * A.iI * ra + B.m * B.iI * rb;
        p.em = 1 / ke;
        R tx = d.n.y, ty = -d.n.x;
        R ta = p.rA.x * ty - p.rA.y * tx, tb = p.rB.x * ty - p.rB.y * tx;
        ta *= ta;
        tb *= tb;
        p.tm = 1 / (A.im + B.im + A.iI * ta + B.iI * tb);
      }
      if (d.cnt == 2) {
        R a1 = d.p[0].rA.x * d.n.y - d.p[0].rA.y * d.n.x, b1 = d.p[0].rB.x * d.n.y - d.p[0].rB.y * d.n.x,
          a2 = d.p[1].rA.x * d.n.y - d.p[1].rA.y * d.n.x, b2 = d.p[1].rB.x * d.n.y - d.p[1].rB.y * d.n.x;
        R k11 = A.im + B.im + A.iI * a1 * a1 + B.iI * b1 * b1, k22 = A.im + B.im + A.iI * a2 * a2 + B.iI * b2 * b2,
          k12 = A.im + B.im + A.iI * a1 * a2 + B.iI * b1 * b2;
        if (k11 * k11 < 100 * (k11 * k22 - k12 * k12)) {
          d.k11 = k11;
          d.k12 = k12;
          d.k22 = k22;
          R det = 1 / (k11 * k22 - k12 * k12);
          d.n11 = det * k22;
          d.n12 = -det * k12;
          d.n22 = det * k11;
        } else
          d.cnt = 1;
      }
    }
    R ratio = inv_dt0 * dt;
    for (int i = 0; i < ncn; i++) {
      CC& d = cc[i];
      Body &A = P(d.a), &B = P(d.b);
      const BodyC &a = BC[d.a], &e = BC[d.b];
      R tx = d.n.y, ty = -d.n.x;
      for (int m = 0; m < d.cnt; m++) {
        CP& p = d.p[m];
        p.ni *= ratio;
        p.ti *= ratio;
        R px = p.ni * d.n.x + p.ti * tx, py = p.ni * d.n.y + p.ti * ty;
        A.w -= a.iI * (p.rA.x * py - p.rA.y * px);
        A.v.x -= a.im * px;
        A.v.y -= a.im * py;
        B.w += e.iI * (p.rB.x * py - p.rB.y * px);
        B.v.x += e.im * px;
        B.v.y += e.im * py;
      }
    }
    struct JR {
      R r1x, r1y, r2x, r2y;
    } jr[12];
    for (int i = 0; i < nj; i++) {
      int J = jo[i];
      Joint& q = j[J];
      const JointC& C = JC[J];
      Body &A = b[C.a], &B = b[C.b];
      const R m1 = BC[C.a].im, m2 = BC[C.b].im, i1 = BC[C.a].iI, i2 = BC[C.b].iI;
      R r1x = A.c1x * C.l1.x + -A.c1y * C.l1.y, r1y = A.c1y * C.l1.x + A.c1x * C.l1.y,
        r2x = B.c1x * C.l2.x + -B.c1y * C.l2.y, r2y = B.c1y * C.l2.x + B.c1x * C.l2.y;
      jr[i] = {r1x, r1y, r2x, r2y};
      R k11 = m1 + m2 + i1 * r1y * r1y + i2 * r2y * r2y, k12 = -i1 * r1x * r1y + -i2 * r2x * r2y,
        k22 = m1 + m2 + i1 * r1x * r1x + i2 * r2x * r2x, det = 1 / (k11 * k22 - k12 * k12);
      q.p11 = det * k22;
      q.p12 = -det * k12;
      q.p22 = det * k11;
      q.mm = 1 / (i1 + i2);
      if (!C.em) q.fm = 0;
      R ja = B.a - A.a - C.ref;
      if (fabs(q.hi - q.lo) < 2 * AS)
        q.st = 3;
      else if (ja <= q.lo) {
        if (q.st != 1) q.fl = 0;
        q.st = 1;
      } else if (ja >= q.hi) {
        if (q.st != 2) q.fl = 0;
        q.st = 2;
      } else {
        q.st = 0;
        q.fl = 0;
      }
      A.v.x -= dt * m1 * q.fx;
      A.v.y -= dt * m1 * q.fy;
      A.w -= dt * i1 * ((r1x * q.fy - r1y * q.fx) + q.fm + q.fl);
      B.v.x += dt * m2 * q.fx;
      B.v.y += dt * m2 * q.fy;
      B.w += dt * i2 * ((r2x * q.fy - r2y * q.fx) + q.fm + q.fl);
      q.lp = 0;
    }
    for (int it = 0; it < 5; it++) {
      for (int i = 0; i < nj; i++) {
        int J = jo[i];
        Joint& q = j[J];
        const JointC& C = JC[J];
        Body &A = b[C.a], &B = b[C.b];
        const R m1 = BC[C.a].im, m2 = BC[C.b].im, i1 = BC[C.a].iI, i2 = BC[C.b].iI;
        const JR& r = jr[i];
        R cx = B.v.x + (-B.w * r.r2y) - A.v.x - (-A.w * r.r1y), cy = B.v.y + (B.w * r.r2x) - A.v.y - (A.w * r.r1x);
        R fx = -id * (q.p11 * cx + q.p12 * cy), fy = -id * (q.p12 * cx + q.p22 * cy);
        q.fx += fx;
        q.fy += fy;
        R px = dt * fx, py = dt * fy;
        A.v.x -= m1 * px;
        A.v.y -= m1 * py;
        A.w -= i1 * (r.r1x * py - r.r1y * px);
        B.v.x += m2 * px;
        B.v.y += m2 * py;
        B.w += i2 * (r.r2x * py - r.r2y * px);
        if (C.em && q.st != 3) {
          R c_ = B.w - A.w - q.sp, f = -id * q.mm * c_, o = q.fm;
          q.fm = cl(q.fm + f, -C.mt, C.mt);
          f = q.fm - o;
          A.w -= i1 * dt * f;
          B.w += i2 * dt * f;
        }
        if (q.st != 0) {
          R c_ = B.w - A.w, f = -id * q.mm * c_;
          if (q.st == 3)
            q.fl += f;
          else {
            R o = q.fl;
            q.fl = q.st == 1 ? std::max(q.fl + f, 0.0) : std::min(q.fl + f, 0.0);
            f = q.fl - o;
          }
          A.w -= i1 * dt * f;
          B.w += i2 * dt * f;
        }
      }
      for (int i = 0; i < ncn; i++) {
        CC& d = cc[i];
        Body &A = P(d.a), &B = P(d.b);
        const BodyC &a = BC[d.a], &e = BC[d.b];
        R wA = A.w, wB = B.w;
        V &vA = A.v, &vB = B.v;
        R nx = d.n.x, ny = d.n.y, tx = ny, ty = -nx;
        for (int m = 0; m < d.cnt; m++) {
          CP& p = d.p[m];
          R dx = vB.x - wB * p.rB.y - vA.x + wA * p.rA.y, dy = vB.y + wB * p.rB.x - vA.y - wA * p.rA.x;
          R vt = dx * tx + dy * ty, la = p.tm * -vt, mf = d.fr * p.ni, ni = cl(p.ti + la, -mf, mf);
          la = ni - p.ti;
          R px = la * tx, py = la * ty;
          vA.x -= a.im * px;
          vA.y -= a.im * py;
          wA -= a.iI * (p.rA.x * py - p.rA.y * px);
          vB.x += e.im * px;
          vB.y += e.im * py;
          wB += e.iI * (p.rB.x * py - p.rB.y * px);
          p.ti = ni;
        }
        if (d.cnt == 1) {
          CP& p = d.p[0];
          R dx = vB.x + (-wB * p.rB.y) - vA.x - (-wA * p.rA.y), dy = vB.y + (wB * p.rB.x) - vA.y - (wA * p.rA.x);
          R vn = dx * nx + dy * ny, la = -p.nm * vn, ni = p.ni + la;
          ni = ni > 0 ? ni : 0;
          la = ni - p.ni;
          R px = la * nx, py = la * ny;
          vA.x -= a.im * px;
          vA.y -= a.im * py;
          wA -= a.iI * (p.rA.x * py - p.rA.y * px);
          vB.x += e.im * px;
          vB.y += e.im * py;
          wB += e.iI * (p.rB.x * py - p.rB.y * px);
          p.ni = ni;
        } else {
          CP &p = d.p[0], &q = d.p[1];
          R ax = p.ni, ay = q.ni;
          R v1x = vB.x - wB * p.rB.y - vA.x + wA * p.rA.y, v1y = vB.y + wB * p.rB.x - vA.y - wA * p.rA.x,
            v2x = vB.x - wB * q.rB.y - vA.x + wA * q.rA.y, v2y = vB.y + wB * q.rB.x - vA.y - wA * q.rA.x;
          R bx = v1x * nx + v1y * ny, by = v2x * nx + v2y * ny;
          bx -= d.k11 * ax + d.k12 * ay;
          by -= d.k12 * ax + d.k22 * ay;
          R X, Y;
          bool ok = true;
          X = -(d.n11 * bx + d.n12 * by);
          Y = -(d.n12 * bx + d.n22 * by);
          if (!(X >= 0 && Y >= 0)) {
            X = -p.nm * bx;
            Y = 0;
            if (!(X >= 0 && d.k12 * X + by >= 0)) {
              X = 0;
              Y = -q.nm * by;
              if (!(Y >= 0 && d.k12 * Y + bx >= 0)) {
                X = 0;
                Y = 0;
                ok = bx >= 0 && by >= 0;
              }
            }
          }
          if (ok) {
            R d1 = X - ax, d2 = Y - ay;
            R P1x = d1 * nx, P1y = d1 * ny, P2x = d2 * nx, P2y = d2 * ny;
            vA.x -= a.im * (P1x + P2x);
            vA.y -= a.im * (P1y + P2y);
            wA -= a.iI * (p.rA.x * P1y - p.rA.y * P1x + q.rA.x * P2y - q.rA.y * P2x);
            vB.x += e.im * (P1x + P2x);
            vB.y += e.im * (P1y + P2y);
            wB += e.iI * (p.rB.x * P1y - p.rB.y * P1x + q.rB.x * P2y - q.rB.y * P2x);
            p.ni = X;
            q.ni = Y;
          }
        }
        A.w = wA;
        B.w = wB;
      }
    }
    for (int i = 0; i < ncn; i++)
      for (int m = 0; m < cc[i].cnt; m++) {
        cc[i].m->p[m].ni = cc[i].p[m].ni;
        cc[i].m->p[m].ti = cc[i].p[m].ti;
      }
    for (int i = 0; i < no; i++) {
      Body& q = b[order[i]];
      R tx = dt * q.v.x, ty = dt * q.v.y;
      if (tx * tx + ty * ty > 4) {
        R l = 1 / sqrt(q.v.x * q.v.x + q.v.y * q.v.y);
        q.v.x *= l;
        q.v.y *= l;
        q.v.x *= 2 * id;
        q.v.y *= 2 * id;
      }
      R ro = dt * q.w;
      const R MR = .5 * M_PI;
      if (ro * ro > MR * MR) q.w = q.w < 0 ? -MR * id : MR * id;
      q.c0 = q.c;
      q.a0 = q.a;
      q.oc = q.c1x;
      q.os = q.c1y;
      q.c.x += dt * q.v.x;
      q.c.y += dt * q.v.y;
      q.a += dt * q.w;
      sync(q);
    }
    for (int it = 0; it < 5; it++) {
      R ms = 0;
      for (int i = 0; i < ncn; i++) {
        CC& d = cc[i];
        Contact& q = *d.m;
        const BodyC &a = BC[d.a], &e = BC[d.b];
        R ima = a.m * a.im, iia = a.m * a.iI, imb = e.m * e.im, iib = e.m * e.iI;
        XF xa = xf(*this, d.a, q.tile), xb = xf(*this, d.b, q.tile);
        const XF &x1 = q.type == 1 ? xa : xb, &x2 = q.type == 1 ? xb : xa;
        V nr = rot(x1, q.ln), pp = mul(x1, q.lpnt);
        V pt[2];
        R se[2];
        for (int m = 0; m < d.cnt; m++) {
          pt[m] = mul(x2, d.p[m].lp);
          se[m] = (pt[m].x - pp.x) * nr.x + (pt[m].y - pp.y) * nr.y - TR;
        }
        if (q.type == 2) {
          nr.x = -nr.x;
          nr.y = -nr.y;
        }
        for (int m = 0; m < d.cnt; m++) {
          V ca = d.a == NB ? V{32.0 * q.tile, TY} : b[d.a].c, cb = d.b == NB ? V{32.0 * q.tile, TY} : b[d.b].c;
          R rax = pt[m].x - ca.x, ray = pt[m].y - ca.y, rbx = pt[m].x - cb.x, rby = pt[m].y - cb.y;
          ms = ms < se[m] ? ms : se[m];
          R C = cl(BAUM * (se[m] + LS), -.2, 0), im = -d.p[m].em * C, px = im * nr.x, py = im * nr.y;
          if (d.a != NB) {
            Body& A = b[d.a];
            A.c.x -= ima * px;
            A.c.y -= ima * py;
            A.a -= iia * (rax * py - ray * px);
            sync(A);
          }
          if (d.b != NB) {
            Body& B = b[d.b];
            B.c.x += imb * px;
            B.c.y += imb * py;
            B.a += iib * (rbx * py - rby * px);
            sync(B);
          }
        }
      }
      bool cok = ms > -1.5 * LS, jok = true;
      for (int i = 0; i < nj; i++) {
        int J = jo[i];
        Joint& q = j[J];
        const JointC& C = JC[J];
        Body &A = b[C.a], &B = b[C.b];
        const R m1 = BC[C.a].im, m2 = BC[C.b].im, i1 = BC[C.a].iI, i2 = BC[C.b].iI;
        R r1x = A.c1x * C.l1.x + -A.c1y * C.l1.y, r1y = A.c1y * C.l1.x + A.c1x * C.l1.y,
          r2x = B.c1x * C.l2.x + -B.c1y * C.l2.y, r2y = B.c1y * C.l2.x + B.c1x * C.l2.y;
        R cx = B.c.x + r2x - (A.c.x + r1x), cy = B.c.y + r2y - (A.c.y + r1y), pe = sqrt(cx * cx + cy * cy);
        R k11 = m1 + m2 + i1 * r1y * r1y + i2 * r2y * r2y, k12 = -i1 * r1x * r1y + -i2 * r2x * r2y,
          k22 = m1 + m2 + i1 * r1x * r1x + i2 * r2x * r2x, det = 1 / (k11 * k22 - k12 * k12),
          ix = det * (k22 * -cx - k12 * -cy), iy = det * (k11 * -cy - k12 * -cx);
        A.c.x -= m1 * ix;
        A.c.y -= m1 * iy;
        A.a -= i1 * (r1x * iy - r1y * ix);
        B.c.x += m2 * ix;
        B.c.y += m2 * iy;
        B.a += i2 * (r2x * iy - r2y * ix);
        R ae = 0;
        if (q.st != 0) {
          R an = B.a - A.a - C.ref, li = 0, cc_, o;
          if (q.st == 3) {
            cc_ = cl(an, -MA, MA);
            li = -q.mm * cc_;
            ae = fabs(cc_);
          } else if (q.st == 1) {
            cc_ = an - q.lo;
            ae = std::max(0.0, -cc_);
            cc_ = cl(cc_ + AS, -MA, 0);
            li = -q.mm * cc_;
            o = q.lp;
            q.lp = std::max(q.lp + li, 0.0);
            li = q.lp - o;
          } else {
            cc_ = an - q.hi;
            ae = std::max(0.0, cc_);
            cc_ = cl(cc_ - AS, 0, MA);
            li = -q.mm * cc_;
            o = q.lp;
            q.lp = std::min(q.lp + li, 0.0);
            li = q.lp - o;
          }
          A.a -= i1 * li;
          B.a += i2 * li;
        }
        csincos2(A.a, B.a, A.c1y, A.c1x, B.c1y, B.c1x);
        jok = jok && (pe <= LS && ae <= AS);
      }
      if (cok && jok) break;
    }
    R mst = 1e30;
    const R AT = 2.0 / 180 * M_PI;
    for (int i = 0; i < no; i++) {
      Body& q = b[order[i]];
      if (q.w * q.w > AT * AT || q.v.x * q.v.x + q.v.y * q.v.y > .01 * .01) {
        q.slp = 0;
        mst = 0;
      } else {
        q.slp += (float)dt;
        mst = std::min(mst, (R)q.slp);
      }
    }
    if (mst >= .5)
      for (int i = 0; i < no; i++) {
        Body& q = b[order[i]];
        q.awake = false;
        q.slp = 0;
        q.v = {0, 0};
        q.w = 0;
        q.tq = 0;
      }
  }
  for (int i = 0; i < NB; i++)
    if (b[i].awake) {
      uint32_t m0 = moved;
      refresh(*this, i, moved);
      if (moved != m0) {
        tremove(*this, i);
        tn[i].lo = b[i].flo;
        tn[i].hi = b[i].fhi;
        tinsert(*this, i);
      }
    }
  for (int i = 0; i < NB; i++)
    if (moved >> i & 1) query(*this, i);
  inv_dt0 = id;
}
bool FINISH_ANY = false;
void initConst() {
  if (const char* e = getenv("QWOP_FINISH")) FINISH_ANY = !strcmp(e, "any");
  R hx[NB] = {2.65, 1.35, 2.5, 1.95, 2.225, 1.35, 2.5, 1.85, 2.525, 1.75, 1.075, 3.275, .5375, 1.675},
    hy[NB] = {1, .725, .75, .75, .675, .675, .75, .625, 1, .55, 1.325, 1.425, 3.65, .3};
  for (int i = 0; i < NB; i++) {
    R de = (i == RFOOT || i == LFOOT) ? 3 : 1;
    SH[i] = {hx[i], hy[i], (i == RFOOT || i == LFOOT) ? 1.5 : .2};
    R m = 4 * hx[i] * hy[i] * de, I = m * (4 * hx[i] * hx[i] + 4 * hy[i] * hy[i]) / 12;
    BC[i] = {m, 1 / m, I, 1 / I};
  }
  SH[NB] = {16, 1.6, .2};
  BC[NB] = {0, 0, 0, 0};
  JointC jc[12] = {{RFOOT,
                    RCALF,
                    {-0.7779783144804977, -0.20811593451266924},
                    {-2.2591139640195603, 0.08142886510219238},
                    -1.5708045825942758,
                    2000,
                    0},
                   {LFOOT,
                    LCALF,
                    {-0.6270934582479109, -0.06637286435491148},
                    {-2.425382538900126, 0.13895539751438638},
                    -1.7244327585010226,
                    2000,
                    0},
                   {RCALF,
                    RTHIGH,
                    {1.9464226250774301, 0.23026118775573867},
                    {2.0958596632699917, 0.29461641905670727},
                    2.2893406247158676,
                    3000,
                    1},
                   {LCALF,
                    LTHIGH,
                    {2.0031668711363886, 0.29778450493880393},
                    {-2.039930985466258, -0.06884320616201656},
                    -0.3953113764119829,
                    3000,
                    1},
                   {RFORE,
                    RARM,
                    {1.786878910753607, -0.0875161173956252},
                    {-1.3780071636887363, 0.014064825719664498},
                    1.2968199012274688,
                    0,
                    0},
                   {LFORE,
                    LARM,
                    {-1.2620587423023988, 0.15722668659641342},
                    {1.6027887369842992, -0.14793204384539627},
                    2.09438311816829,
                    0,
                    0},
                   {RTHIGH,
                    TORSO,
                    {-2.0961942262183917, 0.18536556036297194},
                    {-2.162191390759836, -0.6165265219145436},
                    -2.719359381718199,
                    6000,
                    1},
                   {LTHIGH,
                    TORSO,
                    {1.5149934600879298, 0.10302974517488483},
                    {-2.1617729534350554, 0.17997450596313957},
                    0.7258477508944043,
                    6000,
                    1},
                   {LARM,
                    TORSO,
                    {-1.06207890966549, 0.17409394631566927},
                    {1.9283425691848988, 0.5346402981158307},
                    -2.09438311816829,
                    1000,
                    1},
                   {RARM,
                    TORSO,
                    {1.2001841231501342, 0.014095940491621661},
                    {2.0154692227269657, -0.963716471396211},
                    -0.7853907065463961,
                    1000,
                    1},
                   {HEAD,
                    TORSO,
                    {-0.22839485113389013, 1.1126087775923434},
                    {2.859519853416241, 0.1894010834667077},
                    -1.308996406363529,
                    0,
                    0},
                   {HTOP, HBASE, {0.18, 3.7299999999999995}, {1.045, 0.0125}, 0, 0, 0}};
  memcpy(JC, jc, sizeof jc);
  double M[NB][4] = {{10.6, 0.09433962264150944, 28.34616666666666, 0.03527813872540085},
                     {11.745000000000001, 0.08514261387824605, 9.192909375000001, 0.10877949071482061},
                     {7.5, 0.13333333333333333, 17.03125, 0.05871559633027523},
                     {5.85, 0.17094017094017094, 8.51175, 0.1174846535671278},
                     {6.0075, 0.16645859342488556, 10.826015625000002, 0.09237008652479196},
                     {10.935000000000002, 0.09144947416552353, 8.303765625000002, 0.1204272910821709},
                     {7.5, 0.13333333333333333, 17.03125, 0.05871559633027523},
                     {4.625, 0.21621621621621623, 5.8785677083333345, 0.17010946366789667},
                     {10.1, 0.09900990099009901, 24.831270833333328, 0.04027180109757439},
                     {3.8500000000000005, 0.2597402597402597, 4.318416666666668, 0.23156635340884965},
                     {5.6975, 0.17551557700745943, 5.528948958333332, 0.18086620215453098},
                     {18.6675, 0.053569037096558185, 79.37576562499999, 0.012598303677779489},
                     {7.847499999999999, 0.12742911755336095, 35.60517018229166, 0.028085808742949164},
                     {2.01, 0.49751243781094534, 1.9400687499999996, 0.5154456510883958}};
  for (int i = 0; i < NB; i++) BC[i] = {M[i][0], M[i][1], M[i][2], M[i][3]};
}
double TQ0 = 0;
// n: ticks on the "click to begin" screen of a fresh page. -1: the run starts by pressing R (or space) instead.
void setPre(int n) {
  RSTART = n == -1;
  TQ0 = 0;
  for (int i = 0; i < n; i++) TQ0 += -4 * (0.06448415835225099 + .2);
}
// Dynamic tree after a restart with R: same boxes, different shape, so contacts are found in another order.
static const int PAR_R[18] = {29, 32, 32, 34, 27, 30, 31, 34, 29, 25, 33, 27, 21, 21, 23, 22, 19, 20};
static const TN TREE_R[17] = {
    {{-48.105000000000004, -7.051802929095265}, {501.78000000000003, 12.44775}, -1, 19, 22},
    {{-16.105, 1.3025000000000002}, {501.78000000000003, 12.44775}, 18, 16, 20},
    {{15.895, 1.3025000000000002}, {501.78000000000003, 12.44775}, 19, 17, 21},
    {{498.21999999999997, 1.3025000000000002}, {501.78000000000003, 9.180000000000001}, 20, 13, 12},
    {{-48.105000000000004, -7.051802929095265}, {7.685008603424892, 12.44775}, 18, 23, 15},
    {{-46.37625, -7.051802929095265}, {7.685008603424892, 9.686250000000001}, 22, 14, 24},
    {{-2.7556414758103345, -7.051802929095265}, {7.0746156938994895, 9.025944267033873}, 23, 25, 33},
    {{-2.7556414758103345, -5.5327436499510085}, {7.0746156938994895, 9.025944267033873}, 24, 26, 9},
    {{-2.7556414758103345, -5.5327436499510085}, {5.453159159562317, 9.025944267033873}, 25, 27, 28},
    {{-0.7689923024779193, -5.5327436499510085}, {4.997299747138455, 1.7908401431594216}, 26, 11, 4},
    {{-2.7556414758103345, -1.166098951882915}, {5.453159159562317, 9.025944267033873}, 26, 29, 30},
    {{0.2834680209263867, -1.166098951882915}, {4.662974411510326, 4.8925201906997815}, 28, 8, 0},
    {{-2.7556414758103345, 2.906292202234506}, {5.453159159562317, 9.025944267033873}, 28, 31, 5},
    {{-2.7556414758103345, 2.906292202234506}, {4.029712179636573, 9.025540475388825}, 30, 6, 32},
    {{-2.7556414758103345, 2.9783957346300105}, {2.362553657648263, 9.025540475388825}, 31, 2, 1},
    {{-0.9879654129434807, -7.051802929095265}, {6.158152840954981, -0.8612694429610863}, 24, 10, 34},
    {{-0.9879654129434807, -5.227734085771592}, {6.158152840954981, -0.8612694429610863}, 33, 7, 3}};
void initWorld(World& w) {
  memset(&w, 0, sizeof w);
  static const R p[NB][3] = {{1.6120186135678773, 2.0615320561881516, 1.4849422964528027},
                             {-1.1254742643908706, 7.567193169625567, 0.5897605418219602},
                             {-0.07253905736790486, 5.347881871063159, -0.7588859967104447},
                             {1.1812303663272852, -3.5000256518601014, -0.5222217404634386},
                             {0.4078206420797428, -1.0599953233084172, -1.7553358283857299},
                             {3.926921842806667, 8.08884032049622, 0.12027524643408766},
                             {3.12585731974087, 5.525511655361298, -1.5903971528225265},
                             {4.417861014480877, -2.806563606410589, 0.9040095895272826},
                             {2.5648987628203876, 1.648090668682522, -2.0177234426823394},
                             {5.830008603424893, -2.8733539631159584, -1.2049772618421237},
                             {3.888130278719558, -5.621802929095265, 0.06448415835225099},
                             {2.5111726226000157, -1.8709517533957938, -1.2514497119301329},
                             {500.86499999999995, 5.0575, 0},
                             {500, 8.775, 0}};
  static const R lo[12] = {-.5, -.5, -1.3, -1.6, -.1, -.1, -1.3, -1.5, -2, -.5, -.5, 0},
                 hi[12] = {.5, .5, .3, 0, .5, .5, .7, .5, 0, 1.5, 0, 0};
  for (int i = 0; i < 12; i++) {
    w.j[i].lo = lo[i];
    w.j[i].hi = hi[i];
  }
  for (int i = 0; i < NB; i++) {
    Body& b = w.b[i];
    b.c = b.c0 = {p[i][0], p[i][1]};
    b.a = b.a0 = p[i][2];
    sync(b);
    b.oc = b.c1x;
    b.os = b.c1y;
    b.awake = i < HTOP;
    V l, h;
    aabb(b, i, b.c.x, b.c.y, b.c1x, b.c1y, l, h);
    b.tlo = l;
    b.thi = h;
    b.flo = {l.x - .1, l.y - .1};
    b.fhi = {h.x + .1, h.y + .1};
  }
  w.b[HEAD].tq = TQ0;
  w.inv_dt0 = 0;
  memcpy(w.tn, T0, sizeof T0);
  if (RSTART) {
    for (int i = 0; i < 18; i++) w.tn[i].par = PAR_R[i];
    memcpy(w.tn + 18, TREE_R, sizeof TREE_R);
    w.inv_dt0 = 1.0 / .04;
  }
  w.root = ROOT0;
  w.fre = -1;
  for (int i = 0; i < NB; i++) {
    w.b[i].flo = T0[i].lo;
    w.b[i].fhi = T0[i].hi;
  }
}
