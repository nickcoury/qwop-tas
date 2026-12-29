// sin/cos must be correctly rounded (reference: libquadmath).
#include <quadmath.h>
#include "batch.cpp"
#include <cstdio>
#include <cstdlib>
int main() {
  long bad = 0, n = 0;
  for (int i = 0; i < 3000000; i++) {
    d8 x, s, c;
    for (int k = 0; k < 8; k++) {
      double u = (rand() + rand() / 2147483648.0) / 2147483648.0;
      x[k] = (u - .5) * (k < 4 ? 9 : k < 6 ? .3 : 80);
    }
    sc8(x, s, c);
    if (i % 4 == 0)
      for (int k = 0; k < 8; k++) {
        n++;
        double S0 = (double)sinq((__float128)x[k]), C0 = (double)cosq((__float128)x[k]), a, b;
        int f = 0;
        if (s[k] != S0 || c[k] != C0) f |= 1;
        scdd(x[k], a, b);
        if (a != S0 || b != C0) f |= 2;
        csincos(x[k], a, b);
        if (a != S0 || b != C0) f |= 4;
        double e1, e2, e3, e4;
        csincos2(x[k], x[(k + 1) % 8], e1, e2, e3, e4);
        if (e1 != S0 || e2 != C0) f |= 8;
        if (f) {
          bad++;
          if (bad < 14) printf("k%d f%d x%.17g s%.3g c%.3g\n", k, f, x[k], S0, C0);
        }
      }
  }
  printf("trig checked %ld bad %ld\n", n, bad);
  return bad ? 1 : 0;
}
