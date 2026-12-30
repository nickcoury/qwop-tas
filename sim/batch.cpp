// Exact replica of the physics QWOP runs, for searching input sequences offline.
//
// This is an ALTERED, re-implemented derivative of Box2D (contact solver, joints, dynamic tree, island order)
// and is not the original software. Box2D: Copyright (c) 2006-2007 Erin Catto, http://www.gphysics.com
// zlib licence, see licenses/BOX2D.txt. No QWOP source code or assets are included; body sizes, joint limits and the
// starting pose below are values measured from the running game.
// 8-lane AVX-512 stepper, bit-identical to World::step. Hurdle interaction falls back to the scalar path.
#include "sim.cpp"
#include <immintrin.h>
typedef double d8 __attribute__((vector_size(64)));
typedef long long l8 __attribute__((vector_size(64)));
static inline d8 S1(double x) { return (d8)_mm512_set1_pd(x); }
static inline d8 absd(d8 x) { return (d8)_mm512_abs_pd((__m512d)x); }
static inline d8 sq(d8 x) { return (d8)_mm512_sqrt_pd((__m512d)x); }
static inline d8 sel(__mmask8 m, d8 a, d8 b) { return (d8)_mm512_mask_blend_pd(m, (__m512d)b, (__m512d)a); }
static inline __mmask8 LT(d8 a, d8 b) { return _mm512_cmp_pd_mask((__m512d)a, (__m512d)b, _CMP_LT_OQ); }
static inline __mmask8 LE(d8 a, d8 b) { return _mm512_cmp_pd_mask((__m512d)a, (__m512d)b, _CMP_LE_OQ); }
static inline __mmask8 GT(d8 a, d8 b) { return LT(b, a); }
static inline __mmask8 GE(d8 a, d8 b) { return LE(b, a); }
static inline d8 clv(d8 a, d8 l, d8 h) { return sel(LT(a, l), l, sel(GT(a, h), h, a)); }
static inline d8 mx(d8 a, d8 b) { return sel(LT(a, b), b, a); }
static inline d8 mn(d8 a, d8 b) { return sel(LT(b, a), b, a); }
alignas(64) static double G0[64], G1[64], G2[64], G3[64];
static bool GI = []() {
  for (int i = 0; i < 64; i++) {
    G0[i] = TB[i][0];
    G1[i] = TB[i][1];
    G2[i] = TB[i][2];
    G3[i] = TB[i][3];
  }
  return true;
}();
static inline d8 fma8(d8 a, d8 b, d8 c) { return (d8)_mm512_fmadd_pd((__m512d)a, (__m512d)b, (__m512d)c); }
static inline d8 fms8(d8 a, d8 b, d8 c) { return (d8)_mm512_fmsub_pd((__m512d)a, (__m512d)b, (__m512d)c); }
static inline d8 fnma8(d8 a, d8 b, d8 c) { return (d8)_mm512_fnmadd_pd((__m512d)a, (__m512d)b, (__m512d)c); }
static inline d8 fnms8(d8 a, d8 b, d8 c) { return (d8)_mm512_fnmsub_pd((__m512d)a, (__m512d)b, (__m512d)c); }
static inline __mmask8 fin8(d8 A, d8 B, d8 C, d8 low, d8& r) {
  d8 s = A + C, v = s - A, e = (A - (s - v)) + (C - v);
  d8 t = s + B, v2 = t - s, e2 = (s - (t - v2)) + (B - v2);
  d8 lo = low + (e + e2);
  r = t + lo;
  d8 ep = absd(r) * S1(0x1p-66) + S1(0x1.4p-66);
  return _mm512_cmp_pd_mask((__m512d)(t + (lo + ep)), (__m512d)(t + (lo - ep)), _CMP_NEQ_UQ);
}
static inline void sc8(d8 x, d8& S, d8& C) {
  d8 k =
      (d8)_mm512_roundscale_pd((__m512d)(x * S1(0x1.45f306dc9c883p+3)), _MM_FROUND_TO_NEAREST_INT | _MM_FROUND_NO_EXC);
  __m256i ki = _mm256_and_si256(_mm512_cvtpd_epi32((__m512d)k), _mm256_set1_epi32(63));
  d8 y0 = x - k * S1(PI1), p2 = S1(PI2), q = k * p2, qe = fms8(k, p2, q);
  d8 yh = y0 - q, bb = yh - y0;
  d8 yl = (y0 - (yh - bb)) + ((S1(0) - q) - bb);
  yl = yl - qe - k * S1(PI3);
  d8 h2 = yh + yl;
  yl = yl - (h2 - yh);
  yh = h2;
  d8 y2 = yh * yh, hq = S1(.5) * y2, hqe = S1(.5) * fms8(yh, yh, y2) + yh * yl;
  d8 ps = fma8(y2, S1(1.0 / 362880), S1(-1.0 / 5040));
  ps = fma8(y2, ps, S1(1.0 / 120));
  ps = fma8(y2, ps, S1(-1.0 / 6));
  d8 sl = fma8(yh * y2, ps, yl * (S1(1) - hq));
  d8 pc = fma8(y2, S1(1.0 / 40320), S1(-1.0 / 720));
  pc = fma8(y2, pc, S1(1.0 / 24));
  d8 cw = fms8(y2 * y2, pc, hqe);
  d8 sh = (d8)_mm512_i32gather_pd(ki, G0, 8), sL = (d8)_mm512_i32gather_pd(ki, G1, 8),
     ch = (d8)_mm512_i32gather_pd(ki, G2, 8), cL = (d8)_mm512_i32gather_pd(ki, G3, 8);
  d8 c1 = ch * yh, e1 = fms8(ch, yh, c1), b1 = fnma8(sh, hq, S1(0)), f1 = fnms8(sh, hq, b1);
  d8 low = sL + (e1 + f1);
  low = fma8(cL, yh, low);
  low = fma8(ch, sl, low);
  low = fma8(sh, cw, low);
  low = fnma8(sL, hq, low);
  __mmask8 b_ = fin8(sh, b1, c1, low, S);
  d8 c2 = fnma8(sh, yh, S1(0)), e2 = fnms8(sh, yh, c2), b2 = fnma8(ch, hq, S1(0)), f2 = fnms8(ch, hq, b2);
  low = cL + (e2 + f2);
  low = fnma8(sL, yh, low);
  low = fnma8(sh, sl, low);
  low = fma8(ch, cw, low);
  low = fnma8(cL, hq, low);
  __mmask8 b3 = fin8(ch, b2, c2, low, C);
  if (__builtin_expect(b_ | b3, 0)) {
    for (int i = 0; i < 8; i++) {
      if ((b_ | b3) >> i & 1) {
        double u, v;
        scdd(x[i], u, v);
        S[i] = u;
        C[i] = v;
      }
    }
  }
}
static const int JO[11] = {2, 6, 7, 8, 9, 10, 4, 5, 3, 1, 0};
static int BO[12], BRANK[NB + 1];
void initBatch() {  // body visit order of the player island
  int st[32], sp = 0, no = 0;
  uint32_t bi = 1, ji = 0;
  st[sp++] = 0;
  while (sp) {
    int x = st[--sp];
    BO[no] = x;
    BRANK[x] = no++;
    for (int e = 0; e < NE[x]; e++) {
      int J = JE[x][e];
      if (ji >> J & 1) continue;
      ji |= 1u << J;
      int o = JC[J].a == x ? JC[J].b : JC[J].a;
      if (bi >> o & 1) continue;
      st[sp++] = o;
      bi |= 1u << o;
    }
  }
}
struct SC {
  int b;
  Contact* m;
  V n;
  int cnt;
  R k11, k12, k22, n11, n12, n22, fr;
  struct {
    V lp, rB;
    R ni, ti, nm, tm, em;
  } p[2];
  R im, iI;
};
static inline bool simple(const World& w) {
  if (w.b[TORSO].c.x < -12) return false;  // behind the start: scalar path only
  if (w.b[HTOP].awake || w.b[HBASE].awake) return false;
  for (int k = 0; k < w.nc; k++)
    if (w.c[k].a >= HTOP && w.c[k].a < NB || w.c[k].b == HTOP) return false;
  return true;
}
void step8(World** W, const int* act) {
  static const int Q[9] = {0, 1, -1, 0, 0, 1, 1, -1, -1}, O[9] = {0, 0, 0, 1, -1, 1, -1, 1, -1};
  const R dt = .04, id = 1.0 / .04;
  World* w8[8];
  int nl = 0;
  int lane[8];
  for (int l = 0; l < 8; l++) {
    if (!W[l]) continue;
    if (!simple(*W[l]) || NOSH) {
      W[l]->step(act[l]);
      continue;
    }
    w8[nl] = W[l];
    lane[nl] = l;
    nl++;
  }
  if (!nl) return;
  if (nl < 3) {
    for (int i = 0; i < nl; i++) w8[i]->step(act[lane[i]]);
    return;
  }
  alignas(64) static thread_local double vx[12][8], vy[12][8], w[12][8], co[12][8], si[12][8], cx[12][8], cy[12][8],
      a[12][8], jlo[11][8], jhi[11][8], jsp[11][8], fx[11][8], fy[11][8], fm[11][8], fl[11][8];
  alignas(64) static thread_local long long jst[11][8];
  static thread_local SC sc[8][24];
  int ns[8] = {0};
  for (int l = 0; l < nl; l++) {
    World& z = *w8[l];
    int ac = act[lane[l]], q = Q[ac], o = O[ac];
    Joint* j = z.j;
    Body* b = z.b;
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
    if (z.base < 33 && b[TORSO].c.y >= -5 && b[TORSO].c.x > 14 + 32.0 * z.base) shift(z);
    if (z.base > -1 && b[TORSO].c.y >= -5 && b[TORSO].c.x < 14 + 32.0 * (z.base - 1)) shift(z, -1);
    b[HEAD].tq += -4 * (b[HEAD].a + .2);
    int n = 0, tc[MAXC], nt = 0;
    Contact* c = z.c;
    for (int k = 0; k < z.nc; k++) {
      Contact& q = c[k];
      int p = q.b;
      const V &bl = b[p].flo, &bh = b[p].fhi, &ul = b[p].tlo, &uh = b[p].thi;
      V al = {32.0 * q.tile - 16.105, FTY}, ah = {32.0 * q.tile + 16.105, TY + 1.705},
        tl = {32.0 * q.tile - 16.005, TY - 1.605}, th = {32.0 * q.tile + 16.005, TY + 1.605};
      if (!ov(al, ah, bl, bh)) continue;
      int on = q.n;
      MP old[2] = {q.p[0], q.p[1]};
      bool was = q.touching;
      q.n = 0;
      if (ov(tl, th, ul, uh)) {
        collide(q, xf(z, NB, q.tile), xf(z, p, q.tile));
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
      if (q.touching && !was && p < HTOP) {
        if (p == HEAD || p == RARM || p == LARM || p == RFORE || p == LFORE) {
          if (z.jumped && FINISH_ANY && !z.fallen) {
            z.landed = z.early = true;
          } else if (!z.fallen) {
            z.fallen = true;
            z.fallPart = p;
          }
        }
        z.legx = std::max(z.legx, b[p].c.x);
        if (p == LFOOT && b[p].c.x > 975 && !z.fallen) {
          XF f = xf(z, q.type == 1 ? q.b : q.a, q.tile);
          R x = mulL(f, q.p[0].lp).x;
          if (x > 989) z.jumped = true;
          if (x > 1000) z.landed = true;
        }
      }
      if (n != k) c[n] = q;
      if (c[n].touching && p < HTOP) tc[nt++] = n;
      n++;
    }
    z.nc = n;
    if (nt > 1) std::stable_sort(tc, tc + nt, [&](int x, int y) { return BRANK[c[x].b] < BRANK[c[y].b]; });
    if (nt > 24) nt = 24;
    for (int i = 0; i < 12; i++) b[i].v.y += dt * 10;
    b[HEAD].w += dt * BC[HEAD].iI * b[HEAD].tq;
    ns[l] = nt;
    R ratio = z.inv_dt0 * dt;
    for (int i = 0; i < nt; i++) {
      Contact& q = c[tc[i]];
      SC& d = sc[l][i];
      d.b = q.b;
      d.m = &q;
      XF xa = xf(z, NB, q.tile), xb = xf(z, q.b, q.tile);
      const XF &x1 = q.type == 1 ? xa : xb, &x2 = q.type == 1 ? xb : xa;
      V nr = rot(x1, q.ln);
      V pp = mulL(x1, q.lpnt);
      d.n = q.type == 1 ? nr : V{-nr.x, -nr.y};
      d.cnt = q.n;
      d.fr = sqrt(SH[NB].fr * SH[q.b].fr);
      const BodyC& B = BC[q.b];
      d.im = B.im;
      d.iI = B.iI;
      d.m = &q;
      for (int m = 0; m < q.n; m++) {
        auto& p = d.p[m];
        p.ni = q.p[m].ni;
        p.ti = q.p[m].ti;
        p.lp = q.p[m].lp;
        V cl_ = mulL(x2, p.lp);
        R dd = .5 * (RAD - (cl_.x - pp.x) * nr.x - (cl_.y - pp.y) * nr.y - RAD);
        V wp = {cl_.x + dd * nr.x, cl_.y + dd * nr.y};
        p.rB = {wp.x - xb.p.x, wp.y - xb.p.y};
        R rb = p.rB.x * d.n.y - p.rB.y * d.n.x;
        rb *= rb;
        p.nm = 1 / (B.im + B.iI * rb);
        R ke = B.m * B.im;
        ke += B.m * B.iI * rb;
        p.em = 1 / ke;
        R tx = d.n.y, ty = -d.n.x;
        R tb = p.rB.x * ty - p.rB.y * tx;
        tb *= tb;
        p.tm = 1 / (B.im + B.iI * tb);
      }
      if (d.cnt == 2) {
        R b1 = d.p[0].rB.x * d.n.y - d.p[0].rB.y * d.n.x, b2 = d.p[1].rB.x * d.n.y - d.p[1].rB.y * d.n.x;
        R k11 = B.im + B.iI * b1 * b1, k22 = B.im + B.iI * b2 * b2, k12 = B.im + B.iI * b1 * b2;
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
    for (int i = 0; i < nt; i++) {
      SC& d = sc[l][i];
      Body& B = b[d.b];
      R tx = d.n.y, ty = -d.n.x;
      for (int m = 0; m < d.cnt; m++) {
        auto& p = d.p[m];
        p.ni *= ratio;
        p.ti *= ratio;
        R px = p.ni * d.n.x + p.ti * tx, py = p.ni * d.n.y + p.ti * ty;
        B.w += d.iI * (p.rB.x * py - p.rB.y * px);
        B.v.x += d.im * px;
        B.v.y += d.im * py;
      }
    }
    for (int i = 0; i < 12; i++) {
      vx[i][l] = b[i].v.x;
      vy[i][l] = b[i].v.y;
      w[i][l] = b[i].w;
      co[i][l] = b[i].c1x;
      si[i][l] = b[i].c1y;
      cx[i][l] = b[i].c.x;
      cy[i][l] = b[i].c.y;
      a[i][l] = b[i].a;
    }
    for (int i = 0; i < 11; i++) {
      jlo[i][l] = j[i].lo;
      jhi[i][l] = j[i].hi;
      jsp[i][l] = j[i].sp;
      fx[i][l] = j[i].fx;
      fy[i][l] = j[i].fy;
      fm[i][l] = j[i].fm;
      fl[i][l] = j[i].fl;
      jst[i][l] = j[i].st;
    }
  }
  for (int l = nl; l < 8; l++) {
    for (int i = 0; i < 12; i++) {
      vx[i][l] = vx[i][0];
      vy[i][l] = vy[i][0];
      w[i][l] = w[i][0];
      co[i][l] = co[i][0];
      si[i][l] = si[i][0];
      cx[i][l] = cx[i][0];
      cy[i][l] = cy[i][0];
      a[i][l] = a[i][0];
    }
    for (int i = 0; i < 11; i++) {
      jlo[i][l] = jlo[i][0];
      jhi[i][l] = jhi[i][0];
      jsp[i][l] = jsp[i][0];
      fx[i][l] = fx[i][0];
      fy[i][l] = fy[i][0];
      fm[i][l] = fm[i][0];
      fl[i][l] = fl[i][0];
      jst[i][l] = jst[i][0];
    }
  }
#define D(x) (*(d8*)(x))
  const d8 Z = S1(0), One = S1(1);
  d8 R1x[11], R1y[11], R2x[11], R2y[11], P11[11], P12[11], P22[11], LP[11];
  __mmask8 M1[11], M2[11];
  for (int z = 0; z < 11; z++) {
    int J = JO[z];
    const JointC& C = JC[J];
    int A = C.a, B = C.b;
    const d8 m1 = S1(BC[A].im), m2 = S1(BC[B].im), i1 = S1(BC[A].iI), i2 = S1(BC[B].iI);
    d8 Ac = D(co[A]), As = D(si[A]), Bc = D(co[B]), Bs = D(si[B]);
    d8 l1x = S1(C.l1.x), l1y = S1(C.l1.y), l2x = S1(C.l2.x), l2y = S1(C.l2.y);
    d8 r1x = Ac * l1x + -As * l1y, r1y = As * l1x + Ac * l1y, r2x = Bc * l2x + -Bs * l2y, r2y = Bs * l2x + Bc * l2y;
    R1x[J] = r1x;
    R1y[J] = r1y;
    R2x[J] = r2x;
    R2y[J] = r2y;
    d8 k11 = m1 + m2 + i1 * r1y * r1y + i2 * r2y * r2y, k12 = -i1 * r1x * r1y + -i2 * r2x * r2y,
       k22 = m1 + m2 + i1 * r1x * r1x + i2 * r2x * r2x, det = One / (k11 * k22 - k12 * k12);
    P11[J] = det * k22;
    P12[J] = -det * k12;
    P22[J] = det * k11;
    if (!C.em) D(fm[J]) = Z;
    d8 ja = D(a[B]) - D(a[A]) - S1(C.ref);
    __mmask8 lo = LE(ja, D(jlo[J])), hi = GE(ja, D(jhi[J])) & ~lo;
    __m512i ost = _mm512_load_si512(jst[J]);
    __mmask8 w1 = _mm512_cmpeq_epi64_mask(ost, _mm512_set1_epi64(1)),
             w2 = _mm512_cmpeq_epi64_mask(ost, _mm512_set1_epi64(2));
    __mmask8 keep = (lo & w1) | (hi & w2);
    D(fl[J]) = sel(keep, D(fl[J]), Z);
    M1[J] = lo;
    M2[J] = hi;
    _mm512_store_si512(
        jst[J], _mm512_mask_blend_epi64(lo, _mm512_mask_blend_epi64(hi, _mm512_setzero_si512(), _mm512_set1_epi64(2)),
                                        _mm512_set1_epi64(1)));
    d8 FX = D(fx[J]), FY = D(fy[J]), FM = D(fm[J]), FL = D(fl[J]);
    d8 dm1 = S1(dt * BC[A].im), dm2 = S1(dt * BC[B].im), di1 = S1(dt * BC[A].iI), di2 = S1(dt * BC[B].iI);
    D(vx[A]) -= dm1 * FX;
    D(vy[A]) -= dm1 * FY;
    D(w[A]) -= di1 * ((r1x * FY - r1y * FX) + FM + FL);
    D(vx[B]) += dm2 * FX;
    D(vy[B]) += dm2 * FY;
    D(w[B]) += di2 * ((r2x * FY - r2y * FX) + FM + FL);
    LP[J] = Z;
  }
  const d8 vdt = S1(dt), vid = S1(-id);
  for (int it = 0; it < 5; it++) {
    for (int z = 0; z < 11; z++) {
      int J = JO[z];
      const JointC& C = JC[J];
      int A = C.a, B = C.b;
      const d8 m1 = S1(BC[A].im), m2 = S1(BC[B].im), i1 = S1(BC[A].iI), i2 = S1(BC[B].iI);
      d8 Ax = D(vx[A]), Ay = D(vy[A]), Aw = D(w[A]), Bx = D(vx[B]), By = D(vy[B]), Bw = D(w[B]);
      d8 r1x = R1x[J], r1y = R1y[J], r2x = R2x[J], r2y = R2y[J];
      d8 c_x = Bx + (-Bw * r2y) - Ax - (-Aw * r1y), c_y = By + (Bw * r2x) - Ay - (Aw * r1x);
      d8 f_x = vid * (P11[J] * c_x + P12[J] * c_y), f_y = vid * (P12[J] * c_x + P22[J] * c_y);
      D(fx[J]) += f_x;
      D(fy[J]) += f_y;
      d8 px = vdt * f_x, py = vdt * f_y;
      Ax -= m1 * px;
      Ay -= m1 * py;
      Aw -= i1 * (r1x * py - r1y * px);
      Bx += m2 * px;
      By += m2 * py;
      Bw += i2 * (r2x * py - r2y * px);
      const double mm = 1 / (BC[A].iI + BC[B].iI);
      const d8 mf = S1(-id * mm), i1d = S1(BC[A].iI * dt), i2d = S1(BC[B].iI * dt);
      if (C.em) {
        d8 c_ = Bw - Aw - D(jsp[J]), f = mf * c_, o = D(fm[J]);
        d8 n = clv(o + f, S1(-C.mt), S1(C.mt));
        D(fm[J]) = n;
        f = n - o;
        Aw -= i1d * f;
        Bw += i2d * f;
      }
      __mmask8 any = M1[J] | M2[J];
      if (any) {
        d8 c_ = Bw - Aw, f = mf * c_, o = D(fl[J]);
        d8 s = o + f;
        d8 n = sel(M1[J], mx(s, Z), mn(s, Z));
        n = sel(any, n, o);
        D(fl[J]) = n;
        f = n - o;
        Aw = sel(any, Aw - i1d * f, Aw);
        Bw = sel(any, Bw + i2d * f, Bw);
      }
      D(vx[A]) = Ax;
      D(vy[A]) = Ay;
      D(w[A]) = Aw;
      D(vx[B]) = Bx;
      D(vy[B]) = By;
      D(w[B]) = Bw;
    }
    for (int l = 0; l < nl; l++)
      for (int i = 0; i < ns[l]; i++) {
        SC& d = sc[l][i];
        int B = d.b;
        R bx_ = vx[B][l], by_ = vy[B][l], wB = w[B][l];
        R nx = d.n.x, ny = d.n.y, tx = ny, ty = -nx;
        for (int m = 0; m < d.cnt; m++) {
          auto& p = d.p[m];
          R dx = bx_ - wB * p.rB.y, dy = by_ + wB * p.rB.x;
          R vt = dx * tx + dy * ty, la = p.tm * -vt, mf = d.fr * p.ni, ni = cl(p.ti + la, -mf, mf);
          la = ni - p.ti;
          R px = la * tx, py = la * ty;
          bx_ += d.im * px;
          by_ += d.im * py;
          wB += d.iI * (p.rB.x * py - p.rB.y * px);
          p.ti = ni;
        }
        if (d.cnt == 1) {
          auto& p = d.p[0];
          R dx = bx_ + (-wB * p.rB.y), dy = by_ + (wB * p.rB.x);
          R vn = dx * nx + dy * ny, la = -p.nm * vn, ni = p.ni + la;
          ni = ni > 0 ? ni : 0;
          la = ni - p.ni;
          R px = la * nx, py = la * ny;
          bx_ += d.im * px;
          by_ += d.im * py;
          wB += d.iI * (p.rB.x * py - p.rB.y * px);
          p.ni = ni;
        } else {
          auto &p = d.p[0], &q = d.p[1];
          R ax = p.ni, ay = q.ni;
          R v1x = bx_ - wB * p.rB.y, v1y = by_ + wB * p.rB.x, v2x = bx_ - wB * q.rB.y, v2y = by_ + wB * q.rB.x;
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
            bx_ += d.im * (P1x + P2x);
            by_ += d.im * (P1y + P2y);
            wB += d.iI * (p.rB.x * P1y - p.rB.y * P1x + q.rB.x * P2y - q.rB.y * P2x);
            p.ni = X;
            q.ni = Y;
          }
        }
        vx[B][l] = bx_;
        vy[B][l] = by_;
        w[B][l] = wB;
      }
  }
  alignas(64) static thread_local double ocx[12][8], ocy[12][8], oa[12][8], oco[12][8], osi[12][8];
  for (int i = 0; i < 12; i++) {
    d8 X = D(vx[i]), Y = D(vy[i]), Wv = D(w[i]);
    d8 tx = vdt * X, ty = vdt * Y;
    __mmask8 f = GT(tx * tx + ty * ty, S1(4));
    if (__builtin_expect(f, 0)) {
      d8 L = One / sq(X * X + Y * Y);
      X = sel(f, (X * L) * S1(2 * id), X);
      Y = sel(f, (Y * L) * S1(2 * id), Y);
      D(vx[i]) = X;
      D(vy[i]) = Y;
    }
    const R MR = .5 * M_PI;
    d8 ro = vdt * Wv;
    __mmask8 g = GT(ro * ro, S1(MR * MR));
    if (__builtin_expect(g, 0)) {
      Wv = sel(g, sel(LT(Wv, Z), S1(-MR * id), S1(MR * id)), Wv);
      D(w[i]) = Wv;
    }
    D(ocx[i]) = D(cx[i]);
    D(ocy[i]) = D(cy[i]);
    D(oa[i]) = D(a[i]);
    D(oco[i]) = D(co[i]);
    D(osi[i]) = D(si[i]);
    D(cx[i]) += vdt * X;
    D(cy[i]) += vdt * Y;
    D(a[i]) += vdt * Wv;
    sc8(D(a[i]), D(si[i]), D(co[i]));
  }
  __mmask8 act_ = (1u << nl) - 1;
  for (int it = 0; it < 5 && act_; it++) {
    __mmask8 cok = 0;
    for (int l = 0; l < nl; l++)
      if (act_ >> l & 1) {
        R ms = 0;
        for (int i = 0; i < ns[l]; i++) {
          SC& d = sc[l][i];
          Contact& q = *d.m;
          int B = d.b;
          const BodyC& e = BC[B];
          R imb = e.m * e.im, iib = e.m * e.iI;
          XF xa = {{32.0 * q.tile, TY}, 1, 0}, xb = {{cx[B][l], cy[B][l]}, co[B][l], si[B][l]};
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
            R rbx = pt[m].x - cx[B][l], rby = pt[m].y - cy[B][l];
            ms = ms < se[m] ? ms : se[m];
            R C = cl(BAUM * (se[m] + LS), -.2, 0), im = -d.p[m].em * C, px = im * nr.x, py = im * nr.y;
            cx[B][l] += imb * px;
            cy[B][l] += imb * py;
            a[B][l] += iib * (rbx * py - rby * px);
          }
          csincos(a[B][l], si[B][l], co[B][l]);
        }
        if (ms > -1.5 * LS) cok |= 1 << l;
      }
    __mmask8 jok = 0xff;
    for (int z = 0; z < 11; z++) {
      int J = JO[z];
      const JointC& C = JC[J];
      int A = C.a, B = C.b;
      const d8 m1 = S1(BC[A].im), m2 = S1(BC[B].im), i1 = S1(BC[A].iI), i2 = S1(BC[B].iI);
      d8 Ac = D(co[A]), As = D(si[A]), Bc = D(co[B]), Bs = D(si[B]);
      d8 l1x = S1(C.l1.x), l1y = S1(C.l1.y), l2x = S1(C.l2.x), l2y = S1(C.l2.y);
      d8 r1x = Ac * l1x + -As * l1y, r1y = As * l1x + Ac * l1y, r2x = Bc * l2x + -Bs * l2y, r2y = Bs * l2x + Bc * l2y;
      d8 Ax = D(cx[A]), Ay = D(cy[A]), Aa = D(a[A]), Bx = D(cx[B]), By = D(cy[B]), Ba = D(a[B]);
      d8 X = Bx + r2x - (Ax + r1x), Y = By + r2y - (Ay + r1y), pe = sq(X * X + Y * Y);
      d8 k11 = m1 + m2 + i1 * r1y * r1y + i2 * r2y * r2y, k12 = -i1 * r1x * r1y + -i2 * r2x * r2y,
         k22 = m1 + m2 + i1 * r1x * r1x + i2 * r2x * r2x, det = One / (k11 * k22 - k12 * k12),
         ix = det * (k22 * -X - k12 * -Y), iy = det * (k11 * -Y - k12 * -X);
      Ax -= m1 * ix;
      Ay -= m1 * iy;
      Aa -= i1 * (r1x * iy - r1y * ix);
      Bx += m2 * ix;
      By += m2 * iy;
      Ba += i2 * (r2x * iy - r2y * ix);
      __mmask8 ok = LE(pe, S1(LS));
      __mmask8 any = M1[J] | M2[J];
      if (any) {
        const d8 mm = S1(-(1 / (BC[A].iI + BC[B].iI)));
        d8 an = Ba - Aa - S1(C.ref);
        d8 c1 = an - D(jlo[J]), c2 = an - D(jhi[J]);
        d8 ae = sel(M1[J], mx(Z, -c1), mx(Z, c2));
        d8 cc = sel(M1[J], clv(c1 + S1(AS), S1(-MA), Z), clv(c2 - S1(AS), Z, S1(MA)));
        d8 li = mm * cc, o = LP[J], s = o + li;
        d8 n = sel(M1[J], mx(s, Z), mn(s, Z));
        n = sel(any, n, o);
        LP[J] = sel(act_, n, o);
        li = n - o;
        Aa = sel(any, Aa - i1 * li, Aa);
        Ba = sel(any, Ba + i2 * li, Ba);
        ok &= LE(ae, S1(AS)) | ~any;
      }
      d8 As2, Ac2, Bs2, Bc2;
      sc8(Aa, As2, Ac2);
      sc8(Ba, Bs2, Bc2);
      jok &= ok;
      D(cx[A]) = sel(act_, Ax, D(cx[A]));
      D(cy[A]) = sel(act_, Ay, D(cy[A]));
      D(a[A]) = sel(act_, Aa, D(a[A]));
      D(co[A]) = sel(act_, Ac2, Ac);
      D(si[A]) = sel(act_, As2, As);
      D(cx[B]) = sel(act_, Bx, D(cx[B]));
      D(cy[B]) = sel(act_, By, D(cy[B]));
      D(a[B]) = sel(act_, Ba, D(a[B]));
      D(co[B]) = sel(act_, Bc2, Bc);
      D(si[B]) = sel(act_, Bs2, Bs);
    }
    act_ &= ~(cok & jok);
  }
  // bounds
  alignas(64) static thread_local double lx[12][8], ly[12][8], hx_[12][8], hy_[12][8];
  const d8 rad = S1(RAD);
  for (int i = 0; i < 12; i++) {
    d8 HX = S1(SH[i].hx), HY = S1(SH[i].hy);
    auto bb = [&](d8 X, d8 Y, d8 c, d8 s, d8& l0, d8& l1, d8& h0, d8& h1) {
      d8 ch = c * HX, sh = s * HY, sx = s * HX, cy_ = c * HY;
      d8 x0 = X + (-ch + sh), x1 = X + (ch + sh), x2 = X + (ch + -sh), x3 = X + (-ch + -sh), y0 = Y + (-sx + -cy_),
         y1 = Y + (sx + -cy_), y2 = Y + (sx + cy_), y3 = Y + (-sx + cy_);
      l0 = mn(mn(x0, x1), mn(x2, x3)) - rad;
      h0 = mx(mx(x0, x1), mx(x2, x3)) + rad;
      l1 = mn(mn(y0, y1), mn(y2, y3)) - rad;
      h1 = mx(mx(y0, y1), mx(y2, y3)) + rad;
    };
    d8 a0, a1, a2, a3, b0, b1, b2, b3;
    bb(D(ocx[i]), D(ocy[i]), D(oco[i]), D(osi[i]), a0, a1, a2, a3);
    bb(D(cx[i]), D(cy[i]), D(co[i]), D(si[i]), b0, b1, b2, b3);
    D(lx[i]) = mn(a0, b0);
    D(ly[i]) = mn(a1, b1);
    D(hx_[i]) = mx(a2, b2);
    D(hy_[i]) = mx(a3, b3);
  }
  for (int l = 0; l < nl; l++) {
    World& z = *w8[l];
    for (int i = 0; i < ns[l]; i++)
      for (int m = 0; m < sc[l][i].cnt; m++) {
        sc[l][i].m->p[m].ni = sc[l][i].p[m].ni;
        sc[l][i].m->p[m].ti = sc[l][i].p[m].ti;
      }
    uint32_t moved = 0;
    for (int i = 0; i < 12; i++) {
      Body& b = z.b[i];
      b.v = {vx[i][l], vy[i][l]};
      b.w = w[i][l];
      b.c = {cx[i][l], cy[i][l]};
      b.a = a[i][l];
      b.c1x = co[i][l];
      b.c1y = si[i][l];
      b.c0 = {ocx[i][l], ocy[i][l]};
      b.a0 = oa[i][l];
      b.oc = oco[i][l];
      b.os = osi[i][l];
      b.tlo = {lx[i][l], ly[i][l]};
      b.thi = {hx_[i][l], hy_[i][l]};
      b.slp = 0;
      if (b.flo.x <= b.tlo.x && b.flo.y <= b.tlo.y && b.fhi.x >= b.thi.x && b.fhi.y >= b.thi.y) continue;
      R ex = .1 + 2 * fabs(b.c.x - b.c0.x), ey = .1 + 2 * fabs(b.c.y - b.c0.y);
      b.flo = {b.tlo.x - ex, b.tlo.y - ey};
      b.fhi = {b.thi.x + ex, b.thi.y + ey};
      moved |= 1u << i;
      tremove(z, i);
      z.tn[i].lo = b.flo;
      z.tn[i].hi = b.fhi;
      tinsert(z, i);
    }
    for (int i = 0; i < 11; i++) {
      Joint& j = z.j[i];
      j.fx = fx[i][l];
      j.fy = fy[i][l];
      j.fm = fm[i][l];
      j.fl = fl[i][l];
      j.st = jst[i][l];
    }
    for (int i = 0; i < 12; i++)
      if (moved >> i & 1) query(z, i);
    z.inv_dt0 = id;
    z.t++;
  }
}
