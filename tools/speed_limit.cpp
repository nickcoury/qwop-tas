// Adversarial search for movement that beats the engine's speed cap: random keys and huge torques from many states.
// usage: speed_limit seed seconds steps legal(1: only torque signs the help screen can give, 0: any)
#include "seq.h"
#include <cmath>
#include <algorithm>
#include <chrono>
#include <glob.h>
static void com(const World& w, double& x, double& vx) {
  double m = 0;
  x = vx = 0;
  for (int k = 0; k < 12; k++) {
    double M = BC[k].m;
    m += M;
    x += M * w.b[k].c.x;
    vx += M * w.b[k].v.x;
  }
  x /= m;
  vx /= m;
}
struct Mv {
  int a;
  double tq;
};
int main(int c, char** v) {
  initConst();
  uint64_t s = strtoull(v[1], 0, 10) * 0x9E3779B97F4A7C15ull + 1;
  auto u = [&] {
    s ^= s << 13;
    s ^= s >> 7;
    s ^= s << 17;
    return (s >> 11) * 0x1p-53;
  };
  double secs = atof(v[2]);
  int H = atoi(v[3]);
  int legal = atoi(v[4]);
  std::vector<World> S;
  glob_t g;
  glob("approaches/beam-search/seeds/*/*.txt", 0, 0, &g);
  for (size_t f = 0; f < g.gl_pathc; f++) {
    int t, p;
    std::string q;
    if (!rd(g.gl_pathv[f], t, p, q)) continue;
    setPre(p);
    World w;
    initWorld(w);
    int i = 0;
    for (auto z : parseSeq(q)) {
      pauseT(w, z.n);
      w.step(z.a);
      if (w.fallen || w.landed) break;
      if (++i % 7 == 0) S.push_back(w);
    }
  }
  // evolutionary search per objective: 0 = correction travel over H steps, 1 = total travel over H steps
  auto T0 = std::chrono::steady_clock::now();
  auto el = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count(); };
  for (int obj = 0; obj < 2; obj++) {
    double best = -1e9, b1 = 0, bc = 0;
    int bs = 0;
    std::vector<Mv> B(H);
    long n = 0;
    double end = secs * (obj + 1);
    int stale = 0;
    double cur = -1e9;
    std::vector<Mv> C(H);
    int cs = 0;
    double top1 = 0;
    while (el() < end) {
      n++;
      std::vector<Mv> M = C;
      int si = cs;
      if (cur < -1e8 || stale > 20000) {
        si = u() * S.size();
        for (auto& m : M) m = {(int)(u() * 9), u() < .5 ? 0 : (u() < .5 ? -1 : 1) * pow(10, 2 + u() * 7)};
        if (stale > 20000) {
          cur = -1e9;
          stale = 0;
        }
      } else {
        if (u() < .1) si = u() * S.size();
        int k = 1 + u() * 3;
        while (k--) {
          int j = u() * H;
          if (u() < .4)
            M[j].a = u() * 9;
          else if (u() < .5)
            M[j].tq *= pow(10, (u() - .5));
          else
            M[j].tq = u() < .3 ? 0 : (u() < .5 ? -1 : 1) * pow(10, 2 + u() * 7);
        }
      }
      World w = S[si];
      double sc = 0, mx = 0;
      bool ok = true;
      double xs, vv;
      com(w, xs, vv);
      double x0 = xs;
      for (int j = 0; j < H; j++) {
        if (M[j].tq != 0) {
          double d = -4 * (w.b[HEAD].a + .2);
          if (!legal || (d > 0) == (M[j].tq > 0)) w.b[HEAD].tq += M[j].tq;
        }
        w.step(M[j].a);
        if (w.fallen) {
          ok = false;
          break;
        }
        double x1, v1;
        com(w, x1, v1);
        double gg = x1 - x0 - .04 * v1;
        if (obj == 0) sc += gg;
        mx = std::max(mx, obj ? x1 - x0 : gg);
        x0 = x1;
      }
      if (!ok || !(fabs(x0) < 1e6)) continue;
      if (obj == 1) sc = x0 - xs;
      if (sc > cur) {
        cur = sc;
        C = M;
        cs = si;
        stale = 0;
      } else
        stale++;
      top1 = std::max(top1, mx);
      if (sc > best) {
        best = sc;
        B = M;
        bs = si;
        b1 = mx;
      }
    }
    printf("%s over %d steps: best %.3f (%.3f per step), single step max %.3f, from step %d x%.0f, %ld tries\n",
           obj ? "total travel" : "correction only", H, best, best / H, top1, S[bs].t, S[bs].b[TORSO].c.x, n);
  }
}
