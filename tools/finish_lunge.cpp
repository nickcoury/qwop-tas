// Shorten the end of a jump-fall run: evolve the last steps so that the left foot reaches 98.9 m, and a limb lands, sooner.
// LUNGE_NOPAUSE=1 uses no pauses, LUNGE_NOKEYS=1 no keys, LUNGE_MAXN=n no pause longer than n ticks.
// usage: QWOP_FINISH=any finish_lunge run.txt back seconds seed out.txt
#include "seq.h"
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <vector>
struct Mv {
  int a;
  long n;
};
int main(int c, char** v) {
  initConst();
  int t, p;
  std::string s;
  rd(v[1], t, p, s);
  int back = atoi(v[2]);
  double secs = atof(v[3]);
  uint64_t r = strtoull(v[4], 0, 10) * 0x9E3779B97F4A7C15ull + 1;
  auto u = [&] {
    r ^= r << 13;
    r ^= r >> 7;
    r ^= r << 17;
    return (r >> 11) * 0x1p-53;
  };
  setPre(p);
  World w0;
  initWorld(w0);
  std::vector<Mv> q;
  for (auto z : parseSeq(s)) q.push_back({z.a, z.n});
  int S = (int)q.size(), at = S - back;
  for (int i = 0; i < at; i++) {
    pauseT(w0, q[i].n);
    w0.step(q[i].a);
  }
  int T = S;  // steps of the best run so far; the aim is T - 1
  // Fitness when it does not finish by step T - 1: how close the foot came to a landing past 989, then how low the head or an arm got.
  auto run = [&](const std::vector<Mv>& m, int& done) {
    World w = w0;
    double best = -1e9;
    done = 0;
    for (int i = 0; i < (int)m.size() && at + i < T - 1; i++) {
      if (m[i].n) pauseT(w, m[i].n);
      w.step(m[i].a);
      if (w.landed) {
        done = at + i + 1;
        return 1e6 - done;
      }
      if (w.fallen) return best - 5;
      if (w.jumped) {
        double y = -1e9;
        for (int k : {(int)HEAD, (int)RARM, (int)LARM, (int)RFORE, (int)LFORE}) y = std::max(y, w.b[k].c.y);
        best = std::max(best, 100 + y);
      } else
        if (at + i + 1 <= T - 2) {  // contacts are found at the start of the next step
          bool down = false;
          for (int k = 0; k < w.nc; k++)
            if (w.c[k].touching && (w.c[k].a == LFOOT || w.c[k].b == LFOOT)) down = true;
          double C = cos(w.b[LFOOT].a), Z = sin(w.b[LFOOT].a), g = 1e9;
          for (int k = 0; k < 4; k++) {
            double X = (k & 1 ? 1 : -1) * SH[LFOOT].hx, Y = (k & 2 ? 1 : -1) * SH[LFOOT].hy;
            double cx = w.b[LFOOT].c.x + C * X - Z * Y, cy = w.b[LFOOT].c.y + Z * X + C * Y;
            g = std::min(g, std::max(0., 989.01 - cx) + .7 * std::max(0., 9.14275 - cy));
          }
          best = std::max(best, -g - (down ? 1 : 0));
        }
    }
    return best;
  };
  std::vector<Mv> B(q.begin() + at, q.end()), cur = B;
  int d;
  double fb = run(B, d), fc = fb;
  long n = 0, imp = 0;
  auto t0 = std::chrono::steady_clock::now();
  auto el = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
  const bool noPause = getenv("LUNGE_NOPAUSE"), noKeys = getenv("LUNGE_NOKEYS");
  const long maxN = getenv("LUNGE_MAXN") ? atol(getenv("LUNGE_MAXN")) : 1L << 40;
  double temp = .5;
  while (el() < secs) {
    n++;
    temp = .4 * pow(.02, fmod(el(), 60) / 60);
    auto m = cur;
    int k = 1 + (int)(u() * u() * 5);
    while (k--) {
      int i = (int)(u() * m.size());
      double z = u();
      if (z < .3)
        for (int j = i, e = i + 1 + (int)(u() * 5), a = (int)(u() * 9); j < e && j < (int)m.size(); j++) m[j].a = a;
      else if (z < .75 && m[i].n)
        m[i].n = std::max(0L, (long)(m[i].n * exp((u() - .5) * pow(10, -3 * u()) * 2)));
      else if (z < .85)
        m[i].n = u() < .5 ? 0 : (long)exp(u() * 11.5);
      else if (i + 1 < (int)m.size())
        std::swap(m[i].n, m[i + 1].n);
    }
    for (auto& z : m) {
      z.n = std::min(z.n, maxN);
      if (noPause) z.n = 0;
      if (noKeys) z.a = 0;
    }
    double f = run(m, d);
    if (f >= fc || u() < exp((f - fc) / temp)) cur = m, fc = f;
    if (f > fb) {
      fb = f, B = m, imp++;
      if (d) {
        T = d;
        printf("FINISH %d steps = %.3f s\n", d, d / 30.);
        fflush(stdout);
        FILE* o = fopen(v[5], "w");
        fprintf(o, "%d %d ", d, p);
        for (int i = 0; i < d; i++) {
          Mv z = i < at ? q[i] : m[i - at];
          if (z.n) fprintf(o, "(%ld)", z.n);
          fprintf(o, "%d", z.a);
        }
        fprintf(o, "\n");
        fclose(o);
        fb = fc = run(B, d);
      }
    }
    if (n % 20000 == 0 && fc < fb - 2) cur = B, fc = fb;
  }
  printf("evals %ld best %.4f target %d\n", n, fb, T - 1);
}
