// Win as far left (side -1) or right (side 1) as possible: evolve the last steps of a run for the most extreme winning contact.
// The game's score is the largest x of the winning contact's two points; an unused point counts as 0.
// usage: QWOP_FINISH=any edge_win run.txt from_step length side seconds seed out.txt
#include "seq.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <vector>
struct Mv {
  int a;
  long n;
};
// Largest contact x as the game computes it. pre: the body positions before the step, because contacts are found before anything moves.
static double score(const World& w, const Body* pre) {
  double m = -1e9;
  for (int k = 0; k < w.nc; k++) {
    const auto& z = w.c[k];
    if (!z.touching || z.a != NB) continue;
    int l = z.b;
    if (!(l == HEAD || l == RARM || l == LARM || l == RFORE || l == LFORE || (l == LFOOT && !w.early))) continue;
    double h = z.n < 2 ? 0 : -1e9;
    const Body& o = pre[l];
    double C = cos(o.a), S = sin(o.a), tx = 32.0 * z.tile, ty = 10.74275;
    auto limb = [&](V p) { return V{o.c.x + C * p.x - S * p.y, o.c.y + S * p.x + C * p.y}; };
    for (int i = 0; i < z.n; i++) {
      V q, f, n;
      if (z.type == 1) {  // face on the track
        q = limb(z.p[i].lp), f = {tx + z.lpnt.x, ty + z.lpnt.y}, n = z.ln;
      } else
        q = {tx + z.p[i].lp.x, ty + z.p[i].lp.y}, f = limb(z.lpnt), n = {C * z.ln.x - S * z.ln.y, S * z.ln.x + C * z.ln.y};
      h = std::max(h, q.x - .5 * ((q.x - f.x) * n.x + (q.y - f.y) * n.y) * n.x);
    }
    m = std::max(m, h);
  }
  return m;
}
int main(int c, char** v) {
  initConst();
  int t, p;
  std::string s;
  rd(v[1], t, p, s);
  int at = atoi(v[2]), len = atoi(v[3]), side = atoi(v[4]);
  double secs = atof(v[5]);
  uint64_t r = strtoull(v[6], 0, 10) * 0x9E3779B97F4A7C15ull + 1;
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
  for (int i = 0; i < at; i++) {
    pauseT(w0, q[i].n);
    w0.step(q[i].a);
  }
  auto run = [&](const std::vector<Mv>& m, int& T, bool& won) {
    World w = w0;
    won = false;
    double best = -1e9;
    for (int i = 0; i < (int)m.size(); i++) {
      if (m[i].n) pauseT(w, m[i].n);
      Body pre[HTOP];
      std::copy(w.b, w.b + HTOP, pre);
      w.step(m[i].a);
      T = at + i + 1;
      double x = w.b[TORSO].c.x, y = w.b[TORSO].c.y;
      if (w.landed) {
        if (w.fallen) return best;
        won = true;
        double h = side * score(w, pre);
        if (h < -1e8) return best;
        return 1000 + h - T * 1e-4;
      }
      if (w.fallen) return best;
      double f;
      if (side > 0)
        f = std::min(x, 1104.) - 300;
      else {
        f = -x;
        if (x < -10 && x > -50) f -= std::max(0., y + 16) * 1.0;  // gain height before the wall
        if (x < -50) f = 50 - std::max(0., -80 - x) - .3 * std::max(0., 5 - y);
      }
      best = std::max(best, f);
      if (side < 0 && x < -110) return best;
      if (side > 0 && x > 1125) return best;
    }
    return best;
  };
  if (secs == 0) {  // only report the winning contact of a finished run
    World w = w0;
    Body pre[HTOP];
    for (int i = at; i < (int)q.size(); i++) {
      pauseT(w, q[i].n);
      std::copy(w.b, w.b + HTOP, pre);
      w.step(q[i].a);
    }
    double h = score(w, pre);
    printf("%s step %d: contact %.4f, score %.1f m\n", w.landed && !w.fallen ? "WIN" : "no win", (int)q.size(), h, floor(h + .5) / 10);
    return 0;
  }
  std::vector<Mv> B(len), cur;
  for (int i = 0; i < len; i++) B[i] = at + i < (int)q.size() ? q[at + i] : Mv{0, 0};
  cur = B;
  int T;
  bool won;
  double fb = run(B, T, won), fc = fb;
  auto t0 = std::chrono::steady_clock::now();
  auto el = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
  long n = 0;
  double said = -1e9;
  while (el() < secs) {
    n++;
    double temp = 3 * pow(.005, fmod(el(), 40) / 40);
    auto m = cur;
    int k = 1 + (int)(u() * u() * 5);
    while (k--) {
      int i = (int)(u() * len);
      double z = u();
      if (z < .3)
        for (int j = i, e = i + 1 + (int)(u() * 6), a = (int)(u() * 9); j < e && j < len; j++) m[j].a = a;
      else if (z < .6 && m[i].n)
        m[i].n = std::max(0L, (long)(m[i].n * exp((u() - .5) * pow(10, -3 * u()) * 2)));
      else if (z < .85)
        m[i].n = u() < .5 ? 0 : (long)exp(u() * 10.5);
      else if (i + 1 < len)
        std::swap(m[i].n, m[i + 1].n);
    }
    double f = run(m, T, won);
    if (f >= fc || u() < exp((f - fc) / temp)) cur = m, fc = f;
    if (f > fb) {
      fb = f, B = m;
      if (won) {
        if (f > said + .5) printf("%.0fs win at %.2f m, step %d (%.3f s)\n", el(), side * (f - 1000 + T * 1e-4) / 10, T, T / 30.), said = f, fflush(stdout);
        FILE* o = fopen(v[7], "w");
        fprintf(o, "%d %d ", T, p);
        for (int i = 0; i < T; i++) {
          Mv z = i < at ? q[i] : m[i - at];
          if (z.n) fprintf(o, "(%ld)", z.n);
          fprintf(o, "%d", z.a);
        }
        fprintf(o, "\n");
        fclose(o);
      }
    }
    if (fmod(el(), 40) < .01 && fc < fb - 5) cur = B, fc = fb;
  }
  printf("evals %ld best %.3f %s\n", n, fb, fb > 500 ? "won" : "no win");
}
