// The fast pause shortcut must equal adding the torque one tick at a time.
#include "seq.h"
#include <chrono>
int main() {
  World w;
  memset(&w, 0, sizeof w);
  long bad = 0;
  double tm = 0;
  for (int i = 0; i < 20000; i++) {
    double a = (rand() / 2147483648.0 - .5) * 12, t = (rand() / 2147483648.0 - .5) * pow(10, rand() % 7);
    long n = (long)exp(rand() / 2147483648.0 * 11);
    w.b[HEAD].a = a;
    w.b[HEAD].tq = t;
    double d = -4 * (a + .2), s = t;
    for (long k = 0; k < n; k++) s += d;
    auto t0 = std::chrono::steady_clock::now();
    pauseT(w, n);
    tm += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (s != w.b[HEAD].tq) {
      bad++;
      if (bad < 4) printf("a%.17g t%.17g n%ld got %.17g want %.17g\n", a, t, n, w.b[HEAD].tq, s);
    }
  }
  printf("bad %ld, %.0f ns each\n", bad, tm / 20000 * 1e9);
  return bad ? 1 : 0;
}
