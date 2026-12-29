// Correctly rounded sin/cos (table + double-double fallback). The browser returned the same values in every test so
// far.
#pragma once
#include <cmath>
#include <cstring>
static const double PI1 = 0x1.921fb54442000p-4, PI2 = 0x1.a308d313198a3p-45, PI3 = -0x1.fc8f8cbb5bf6cp-101;
static const double TB[64][4] = {
    {0x0.0p+0, 0x0.0p+0, 0x1.0000000000000p+0, 0x0.0p+0},
    {0x1.917a6bc29b42cp-4, -0x1.e2718d26ed688p-60, 0x1.fd88da3d12526p-1, -0x1.87df6378811c7p-55},
    {0x1.8f8b83c69a60bp-3, -0x1.26d19b9ff8d82p-57, 0x1.f6297cff75cb0p-1, 0x1.562172a361fd3p-56},
    {0x1.294062ed59f06p-2, -0x1.5d28da2c4612dp-56, 0x1.e9f4156c62ddap-1, 0x1.760b1e2e3f81ep-55},
    {0x1.87de2a6aea963p-2, -0x1.72cedd3d5a610p-57, 0x1.d906bcf328d46p-1, 0x1.457e610231ac2p-56},
    {0x1.e2b5d3806f63bp-2, 0x1.e0d891d3c6841p-58, 0x1.c38b2f180bdb1p-1, -0x1.6e0b1757c8d07p-56},
    {0x1.1c73b39ae68c8p-1, 0x1.b25dd267f6600p-55, 0x1.a9b66290ea1a3p-1, 0x1.9f630e8b6dac8p-60},
    {0x1.44cf325091dd6p-1, 0x1.8076a2cfdc6b3p-57, 0x1.8bc806b151741p-1, -0x1.2c5e12ed1336dp-55},
    {0x1.6a09e667f3bcdp-1, -0x1.bdd3413b26456p-55, 0x1.6a09e667f3bcdp-1, -0x1.bdd3413b26456p-55},
    {0x1.8bc806b151741p-1, -0x1.2c5e12ed1336dp-55, 0x1.44cf325091dd6p-1, 0x1.8076a2cfdc6b3p-57},
    {0x1.a9b66290ea1a3p-1, 0x1.9f630e8b6dac8p-60, 0x1.1c73b39ae68c8p-1, 0x1.b25dd267f6600p-55},
    {0x1.c38b2f180bdb1p-1, -0x1.6e0b1757c8d07p-56, 0x1.e2b5d3806f63bp-2, 0x1.e0d891d3c6841p-58},
    {0x1.d906bcf328d46p-1, 0x1.457e610231ac2p-56, 0x1.87de2a6aea963p-2, -0x1.72cedd3d5a610p-57},
    {0x1.e9f4156c62ddap-1, 0x1.760b1e2e3f81ep-55, 0x1.294062ed59f06p-2, -0x1.5d28da2c4612dp-56},
    {0x1.f6297cff75cb0p-1, 0x1.562172a361fd3p-56, 0x1.8f8b83c69a60bp-3, -0x1.26d19b9ff8d82p-57},
    {0x1.fd88da3d12526p-1, -0x1.87df6378811c7p-55, 0x1.917a6bc29b42cp-4, -0x1.e2718d26ed688p-60},
    {0x1.0000000000000p+0, 0x0.0p+0, 0x0.0p+0, 0x0.0p+0},
    {0x1.fd88da3d12526p-1, -0x1.87df6378811c7p-55, -0x1.917a6bc29b42cp-4, 0x1.e2718d26ed688p-60},
    {0x1.f6297cff75cb0p-1, 0x1.562172a361fd3p-56, -0x1.8f8b83c69a60bp-3, 0x1.26d19b9ff8d82p-57},
    {0x1.e9f4156c62ddap-1, 0x1.760b1e2e3f81ep-55, -0x1.294062ed59f06p-2, 0x1.5d28da2c4612dp-56},
    {0x1.d906bcf328d46p-1, 0x1.457e610231ac2p-56, -0x1.87de2a6aea963p-2, 0x1.72cedd3d5a610p-57},
    {0x1.c38b2f180bdb1p-1, -0x1.6e0b1757c8d07p-56, -0x1.e2b5d3806f63bp-2, -0x1.e0d891d3c6841p-58},
    {0x1.a9b66290ea1a3p-1, 0x1.9f630e8b6dac8p-60, -0x1.1c73b39ae68c8p-1, -0x1.b25dd267f6600p-55},
    {0x1.8bc806b151741p-1, -0x1.2c5e12ed1336dp-55, -0x1.44cf325091dd6p-1, -0x1.8076a2cfdc6b3p-57},
    {0x1.6a09e667f3bcdp-1, -0x1.bdd3413b26456p-55, -0x1.6a09e667f3bcdp-1, 0x1.bdd3413b26456p-55},
    {0x1.44cf325091dd6p-1, 0x1.8076a2cfdc6b3p-57, -0x1.8bc806b151741p-1, 0x1.2c5e12ed1336dp-55},
    {0x1.1c73b39ae68c8p-1, 0x1.b25dd267f6600p-55, -0x1.a9b66290ea1a3p-1, -0x1.9f630e8b6dac8p-60},
    {0x1.e2b5d3806f63bp-2, 0x1.e0d891d3c6841p-58, -0x1.c38b2f180bdb1p-1, 0x1.6e0b1757c8d07p-56},
    {0x1.87de2a6aea963p-2, -0x1.72cedd3d5a610p-57, -0x1.d906bcf328d46p-1, -0x1.457e610231ac2p-56},
    {0x1.294062ed59f06p-2, -0x1.5d28da2c4612dp-56, -0x1.e9f4156c62ddap-1, -0x1.760b1e2e3f81ep-55},
    {0x1.8f8b83c69a60bp-3, -0x1.26d19b9ff8d82p-57, -0x1.f6297cff75cb0p-1, -0x1.562172a361fd3p-56},
    {0x1.917a6bc29b42cp-4, -0x1.e2718d26ed688p-60, -0x1.fd88da3d12526p-1, 0x1.87df6378811c7p-55},
    {0x0.0p+0, 0x0.0p+0, -0x1.0000000000000p+0, 0x0.0p+0},
    {-0x1.917a6bc29b42cp-4, 0x1.e2718d26ed688p-60, -0x1.fd88da3d12526p-1, 0x1.87df6378811c7p-55},
    {-0x1.8f8b83c69a60bp-3, 0x1.26d19b9ff8d82p-57, -0x1.f6297cff75cb0p-1, -0x1.562172a361fd3p-56},
    {-0x1.294062ed59f06p-2, 0x1.5d28da2c4612dp-56, -0x1.e9f4156c62ddap-1, -0x1.760b1e2e3f81ep-55},
    {-0x1.87de2a6aea963p-2, 0x1.72cedd3d5a610p-57, -0x1.d906bcf328d46p-1, -0x1.457e610231ac2p-56},
    {-0x1.e2b5d3806f63bp-2, -0x1.e0d891d3c6841p-58, -0x1.c38b2f180bdb1p-1, 0x1.6e0b1757c8d07p-56},
    {-0x1.1c73b39ae68c8p-1, -0x1.b25dd267f6600p-55, -0x1.a9b66290ea1a3p-1, -0x1.9f630e8b6dac8p-60},
    {-0x1.44cf325091dd6p-1, -0x1.8076a2cfdc6b3p-57, -0x1.8bc806b151741p-1, 0x1.2c5e12ed1336dp-55},
    {-0x1.6a09e667f3bcdp-1, 0x1.bdd3413b26456p-55, -0x1.6a09e667f3bcdp-1, 0x1.bdd3413b26456p-55},
    {-0x1.8bc806b151741p-1, 0x1.2c5e12ed1336dp-55, -0x1.44cf325091dd6p-1, -0x1.8076a2cfdc6b3p-57},
    {-0x1.a9b66290ea1a3p-1, -0x1.9f630e8b6dac8p-60, -0x1.1c73b39ae68c8p-1, -0x1.b25dd267f6600p-55},
    {-0x1.c38b2f180bdb1p-1, 0x1.6e0b1757c8d07p-56, -0x1.e2b5d3806f63bp-2, -0x1.e0d891d3c6841p-58},
    {-0x1.d906bcf328d46p-1, -0x1.457e610231ac2p-56, -0x1.87de2a6aea963p-2, 0x1.72cedd3d5a610p-57},
    {-0x1.e9f4156c62ddap-1, -0x1.760b1e2e3f81ep-55, -0x1.294062ed59f06p-2, 0x1.5d28da2c4612dp-56},
    {-0x1.f6297cff75cb0p-1, -0x1.562172a361fd3p-56, -0x1.8f8b83c69a60bp-3, 0x1.26d19b9ff8d82p-57},
    {-0x1.fd88da3d12526p-1, 0x1.87df6378811c7p-55, -0x1.917a6bc29b42cp-4, 0x1.e2718d26ed688p-60},
    {-0x1.0000000000000p+0, 0x0.0p+0, 0x0.0p+0, 0x0.0p+0},
    {-0x1.fd88da3d12526p-1, 0x1.87df6378811c7p-55, 0x1.917a6bc29b42cp-4, -0x1.e2718d26ed688p-60},
    {-0x1.f6297cff75cb0p-1, -0x1.562172a361fd3p-56, 0x1.8f8b83c69a60bp-3, -0x1.26d19b9ff8d82p-57},
    {-0x1.e9f4156c62ddap-1, -0x1.760b1e2e3f81ep-55, 0x1.294062ed59f06p-2, -0x1.5d28da2c4612dp-56},
    {-0x1.d906bcf328d46p-1, -0x1.457e610231ac2p-56, 0x1.87de2a6aea963p-2, -0x1.72cedd3d5a610p-57},
    {-0x1.c38b2f180bdb1p-1, 0x1.6e0b1757c8d07p-56, 0x1.e2b5d3806f63bp-2, 0x1.e0d891d3c6841p-58},
    {-0x1.a9b66290ea1a3p-1, -0x1.9f630e8b6dac8p-60, 0x1.1c73b39ae68c8p-1, 0x1.b25dd267f6600p-55},
    {-0x1.8bc806b151741p-1, 0x1.2c5e12ed1336dp-55, 0x1.44cf325091dd6p-1, 0x1.8076a2cfdc6b3p-57},
    {-0x1.6a09e667f3bcdp-1, 0x1.bdd3413b26456p-55, 0x1.6a09e667f3bcdp-1, -0x1.bdd3413b26456p-55},
    {-0x1.44cf325091dd6p-1, -0x1.8076a2cfdc6b3p-57, 0x1.8bc806b151741p-1, -0x1.2c5e12ed1336dp-55},
    {-0x1.1c73b39ae68c8p-1, -0x1.b25dd267f6600p-55, 0x1.a9b66290ea1a3p-1, 0x1.9f630e8b6dac8p-60},
    {-0x1.e2b5d3806f63bp-2, -0x1.e0d891d3c6841p-58, 0x1.c38b2f180bdb1p-1, -0x1.6e0b1757c8d07p-56},
    {-0x1.87de2a6aea963p-2, 0x1.72cedd3d5a610p-57, 0x1.d906bcf328d46p-1, 0x1.457e610231ac2p-56},
    {-0x1.294062ed59f06p-2, 0x1.5d28da2c4612dp-56, 0x1.e9f4156c62ddap-1, 0x1.760b1e2e3f81ep-55},
    {-0x1.8f8b83c69a60bp-3, 0x1.26d19b9ff8d82p-57, 0x1.f6297cff75cb0p-1, 0x1.562172a361fd3p-56},
    {-0x1.917a6bc29b42cp-4, 0x1.e2718d26ed688p-60, 0x1.fd88da3d12526p-1, -0x1.87df6378811c7p-55}};

#include <immintrin.h>
static inline double fm(double a, double b, double c) {
  return _mm_cvtsd_f64(_mm_fmadd_sd(_mm_set_sd(a), _mm_set_sd(b), _mm_set_sd(c)));
}
static inline bool fin(double A, double B, double C, double low, double& r) {
  double s = A + C, bb = s - A, e = (A - (s - bb)) + (C - bb);
  double t = s + B, b2 = t - s, e2 = (s - (t - b2)) + (B - b2);
  double lo = low + e + e2;
  r = t + lo;
  double ep = fabs(r) * 0x1p-66 + 0x1.4p-66;
  return t + (lo + ep) == t + (lo - ep);
}
// accurate double-double fallback
struct DD {
  double h, l;
};
static inline DD ddq(double a, double b) {
  double s = a + b;
  return {s, b - (s - a)};
}
static inline DD ddadd(DD a, DD b) {
  double s = a.h + b.h, v = s - a.h, e = (a.h - (s - v)) + (b.h - v);
  double t = a.l + b.l, w = t - a.l, f = (a.l - (t - w)) + (b.l - w);
  e += t;
  DD r = ddq(s, e);
  return ddq(r.h, r.l + f);
}
static inline DD ddmul(DD a, DD b) {
  double p = a.h * b.h, e = fm(a.h, b.h, -p);
  e += a.h * b.l + a.l * b.h;
  return ddq(p, e);
}
static inline DD dddiv(DD a, double d) {
  double q = a.h / d, r = -fm(q, d, -a.h);
  return ddq(q, (r + a.l) / d);
}
static __attribute__((noinline)) void scdd(double x, double& S, double& Co) {
  double k = __builtin_rint(x * 0x1.45f306dc9c883p+3);
  int i = ((int)k) & 63;
  double y0 = x - k * PI1;
  double p = k * PI2, pe = fm(k, PI2, -p);
  double r = k * PI3, re = fm(k, PI3, -r);
  double s = y0 - p, v = s - y0, e = (y0 - (s - v)) + (-p - v);
  DD y = ddadd(ddadd({s, e}, {-pe, 0}), {-r, -re});
  DD y2 = ddmul(y, y);
  y2.h = -y2.h;
  y2.l = -y2.l;
  DD t = y, sy = y, c = {1, 0}, u = {1, 0};
  for (int n = 1; n < 11; n++) {
    u = dddiv(ddmul(u, y2), (2 * n - 1) * (2 * n));
    c = ddadd(c, u);
    t = dddiv(ddmul(t, y2), (2 * n) * (2 * n + 1));
    sy = ddadd(sy, t);
  }
  DD a = {TB[i][0], TB[i][1]}, b = {TB[i][2], TB[i][3]};
  DD rs = ddadd(ddmul(a, c), ddmul(b, sy));
  DD na = {-a.h, -a.l};
  DD rc = ddadd(ddmul(b, c), ddmul(na, sy));
  S = rs.h + rs.l;
  Co = rc.h + rc.l;
}
static inline void csincos(double x, double& S, double& Co) {
  double k = __builtin_rint(x * 0x1.45f306dc9c883p+3);
  int i = ((int)k) & 63;
  double y0 = x - k * PI1;
  double q = k * PI2, qe = fm(k, PI2, -q);
  double yh = y0 - q, bb = yh - y0, yl = ((y0 - (yh - bb)) + (-q - bb)) - qe - k * PI3;
  double h2 = yh + yl;
  yl = yl - (h2 - yh);
  yh = h2;
  double y2 = yh * yh, hq = .5 * y2, hqe = .5 * fm(yh, yh, -y2) + yh * yl;
  double sl = yl * (1 - hq) + yh * y2 * (-1.0 / 6 + y2 * (1.0 / 120 - y2 * (1.0 / 5040 - y2 / 362880)));
  double clw = -hqe + y2 * y2 * (1.0 / 24 - y2 * (1.0 / 720 - y2 / 40320));
  const double* t = TB[i];
  double sh = t[0], sL = t[1], ch = t[2], cL = t[3];
  double c1 = ch * yh, e1 = fm(ch, yh, -c1), b1 = -sh * hq, f1 = fm(-sh, hq, -b1);
  if (!fin(sh, b1, c1, sL + e1 + f1 + cL * yh + ch * sl + sh * clw - sL * hq, S)) {
    double q_;
    scdd(x, S, q_);
  }
  double c2 = -sh * yh, e2 = fm(-sh, yh, -c2), b2 = -ch * hq, f2 = fm(-ch, hq, -b2);
  if (!fin(ch, b2, c2, cL + e2 + f2 - sL * yh - sh * sl + ch * clw - cL * hq, Co)) {
    double q_;
    scdd(x, q_, Co);
  }
}
// four lanes: sinA cosA sinB cosB, correctly rounded
static double TBV[64][8] __attribute__((aligned(32)));
static bool TBI = []() {
  for (int i = 0; i < 64; i++) {
    const double* t = TB[i];
    double v[8] = {t[0], t[2], t[2], -t[0], t[1], t[3], t[3], -t[1]};
    memcpy(TBV[i], v, 64);
  }
  return true;
}();
static inline void csincos2(double a, double b, double& Sa, double& Ca, double& Sb, double& Cb) {
  __m128d x = _mm_set_pd(b, a), k = _mm_round_pd(_mm_mul_pd(x, _mm_set1_pd(0x1.45f306dc9c883p+3)),
                                                 _MM_FROUND_TO_NEAREST_INT | _MM_FROUND_NO_EXC);
  __m128i ki = _mm_cvtpd_epi32(k);
  int i = _mm_cvtsi128_si32(ki) & 63, j = _mm_extract_epi32(ki, 1) & 63;
  __m128d y0 = _mm_sub_pd(x, _mm_mul_pd(k, _mm_set1_pd(PI1))), p2 = _mm_set1_pd(PI2), q = _mm_mul_pd(k, p2),
          qe = _mm_fmsub_pd(k, p2, q);
  __m128d yh = _mm_sub_pd(y0, q), bb = _mm_sub_pd(yh, y0);
  __m128d yl = _mm_add_pd(_mm_sub_pd(y0, _mm_sub_pd(yh, bb)), _mm_sub_pd(_mm_sub_pd(_mm_setzero_pd(), q), bb));
  yl = _mm_sub_pd(_mm_sub_pd(yl, qe), _mm_mul_pd(k, _mm_set1_pd(PI3)));
  __m128d h2 = _mm_add_pd(yh, yl);
  yl = _mm_sub_pd(yl, _mm_sub_pd(h2, yh));
  yh = h2;
  __m128d y2 = _mm_mul_pd(yh, yh), half = _mm_set1_pd(.5), hq = _mm_mul_pd(half, y2),
          hqe = _mm_add_pd(_mm_mul_pd(half, _mm_fmsub_pd(yh, yh, y2)), _mm_mul_pd(yh, yl));
  auto C = [](double v) { return _mm_set1_pd(v); };
  __m128d ps = _mm_fmadd_pd(y2, C(1.0 / 362880), C(-1.0 / 5040));
  ps = _mm_fmadd_pd(y2, ps, C(1.0 / 120));
  ps = _mm_fmadd_pd(y2, ps, C(-1.0 / 6));
  __m128d sl = _mm_fmadd_pd(_mm_mul_pd(yh, y2), ps, _mm_mul_pd(yl, _mm_sub_pd(C(1), hq)));
  __m128d pc = _mm_fmadd_pd(y2, C(1.0 / 40320), C(-1.0 / 720));
  pc = _mm_fmadd_pd(y2, pc, C(1.0 / 24));
  __m128d cw = _mm_fmsub_pd(_mm_mul_pd(y2, y2), pc, hqe);
#define DUP(v) _mm256_permute4x64_pd(_mm256_castpd128_pd256(v), 0x50)
  __m256d Y = DUP(yh), SL = DUP(sl), CW = DUP(cw), HQ = DUP(hq);
  __m256d P = _mm256_insertf128_pd(_mm256_castpd128_pd256(_mm_load_pd(TBV[i])), _mm_load_pd(TBV[j]), 1),
          Q = _mm256_insertf128_pd(_mm256_castpd128_pd256(_mm_load_pd(TBV[i] + 2)), _mm_load_pd(TBV[j] + 2), 1),
          PL = _mm256_insertf128_pd(_mm256_castpd128_pd256(_mm_load_pd(TBV[i] + 4)), _mm_load_pd(TBV[j] + 4), 1),
          QL = _mm256_insertf128_pd(_mm256_castpd128_pd256(_mm_load_pd(TBV[i] + 6)), _mm_load_pd(TBV[j] + 6), 1);
  __m256d c1 = _mm256_mul_pd(Q, Y), e1 = _mm256_fmsub_pd(Q, Y, c1), b1 = _mm256_fnmadd_pd(P, HQ, _mm256_setzero_pd()),
          f1 = _mm256_fnmsub_pd(P, HQ, b1);
  __m256d low = _mm256_add_pd(PL, _mm256_add_pd(e1, f1));
  low = _mm256_fmadd_pd(QL, Y, low);
  low = _mm256_fmadd_pd(Q, SL, low);
  low = _mm256_fmadd_pd(P, CW, low);
  low = _mm256_fnmadd_pd(PL, HQ, low);
  auto sub = [](__m256d a, __m256d b) { return _mm256_sub_pd(a, b); };
  auto add = [](__m256d a, __m256d b) { return _mm256_add_pd(a, b); };
  __m256d s = add(P, c1), v = sub(s, P), e = add(sub(P, sub(s, v)), sub(c1, v));
  __m256d t = add(s, b1), v2 = sub(t, s), e2 = add(sub(s, sub(t, v2)), sub(b1, v2));
  __m256d lo = add(low, add(e, e2)), r = add(t, lo);
  __m256d ep = _mm256_add_pd(_mm256_mul_pd(_mm256_andnot_pd(_mm256_set1_pd(-0.0), r), _mm256_set1_pd(0x1p-66)),
                             _mm256_set1_pd(0x1.4p-66));
  int bad = _mm256_movemask_pd(_mm256_cmp_pd(add(t, add(lo, ep)), add(t, sub(lo, ep)), _CMP_NEQ_UQ));
  double o[4];
  _mm256_storeu_pd(o, r);
  if (__builtin_expect(bad, 0)) {
    double u, v;
    if (bad & 3) {
      scdd(a, u, v);
      o[0] = u;
      o[1] = v;
    }
    if (bad & 12) {
      scdd(b, u, v);
      o[2] = u;
      o[3] = v;
    }
  }
  Sa = o[0];
  Ca = o[1];
  Sb = o[2];
  Cb = o[3];
}
