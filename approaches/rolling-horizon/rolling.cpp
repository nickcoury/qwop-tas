// Rolling-horizon evolution. From the current state, evolve a plan of H steps (keys and pause lengths), commit its
// first C steps, shift the plan and repeat. usage: rolling key=value ... (options in README.md)
#include "seq.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
using namespace std;
struct Gene {
  uint8_t a;
  int n;
};
static map<string, string> O;
static double A(const char* k, double d) {
  auto i = O.find(k);
  return i == O.end() ? d : atof(i->second.c_str());
}
static string T(const char* k, string d) {
  auto i = O.find(k);
  return i == O.end() ? d : i->second;
}
struct Rng {
  uint64_t s;
  uint32_t n() {
    s ^= s << 13;
    s ^= s >> 7;
    s ^= s << 17;
    return s >> 32;
  }
  double u() { return n() / 4294967296.0; }
  int i(int k) { return n() % k; }
};
static void com(const World& w, double& x, double& y, double& vx, double& vy) {
  double m = 0;
  x = y = vx = vy = 0;
  for (int k = 0; k < 12; k++) {
    double M = BC[k].m;
    m += M;
    x += M * w.b[k].c.x;
    y += M * w.b[k].c.y;
    vx += M * w.b[k].v.x;
    vy += M * w.b[k].v.y;
  }
  x /= m;
  y /= m;
  vx /= m;
  vy /= m;
}
int main(int c, char** v) {
  for (int i = 1; i < c; i++) {
    string s = v[i];
    size_t e = s.find('=');
    O[s.substr(0, e)] = s.substr(e + 1);
  }
  initConst();
  initBatch();
  int H = A("H", 30), CM = A("C", 6), P = A("P", 24), stop = A("stop", 99999);
  double sec = A("sec", 20), vw = A("vw", .6), lam = A("lam", 3e-7), nmax = A("nmax", 400000), yw = A("yw", 0),
         pp = A("pp", .3);
  Rng r{(uint64_t)A("seed", 1) * 0x9E3779B97F4A7C15ull + 1};
  int t, pre;
  string q;
  if (!rd(T("from", ""), t, pre, q)) return 1;
  auto done = parseSeq(q);
  vector<St> rest;
  int at = A("at", 100);
  rest.assign(done.begin() + min<size_t>(at, done.size()), done.end());
  done.resize(min<size_t>(at, done.size()));
  setPre(pre);
  World S;
  initWorld(S);
  for (auto z : done) {
    pauseT(S, z.n);
    S.step(z.a);
  }
  auto rn = [&] { return (int)exp(r.u() * log(nmax)); };
  auto rg = [&](uint8_t last) { return Gene{(uint8_t)(r.u() < .6 ? last : r.i(9)), r.u() < pp ? rn() : 0}; };
  vector<vector<Gene>> pop;
  {
    vector<Gene> g;
    for (int i = 0; i < H; i++)
      g.push_back(i < (int)rest.size() ? Gene{rest[i].a, rest[i].n} : rg(g.empty() ? 0 : g.back().a));
    pop.push_back(g);
  }
  string out = T("out", "work/rolling.txt");
  double X0, y, V, W;
  com(S, X0, y, V, W);
  int t0 = S.t;
  static World bw[8];
  int bestFin = 1 << 30;
  vector<Gene> finPlan;
  vector<St> finPre;
  while (S.t < stop) {
    struct Ind {
      vector<Gene> g;
      double f;
    };
    vector<Ind> E;
    long evals = 0;
    auto eval = [&](vector<vector<Gene>>& G, vector<double>& f) {
      World* Q[8];
      int ac[8];
      long tk[8] = {0};
      f.assign(G.size(), -1e18);
      for (size_t l = 0; l < 8; l++) {
        Q[l] = 0;
        if (l < G.size()) {
          bw[l] = S;
          Q[l] = &bw[l];
        }
      }
      for (int i = 0; i < H; i++) {
        bool any = 0;
        for (size_t l = 0; l < G.size(); l++)
          if (Q[l]) {
            any = 1;
            auto& z = G[l][i];
            if (z.n) {
              pauseT(bw[l], z.n);
              tk[l] += z.n;
            }
            ac[l] = z.a;
          }
        if (!any) break;
        step8(Q, ac);
        for (size_t l = 0; l < G.size(); l++)
          if (Q[l]) {
            if (bw[l].landed) {
              f[l] = 1e6 - 100 * bw[l].t - lam * tk[l];
              if (bw[l].t < bestFin) {
                bestFin = bw[l].t;
                finPlan.assign(G[l].begin(), G[l].begin() + i + 1);
                finPre = done;
              }
              Q[l] = 0;
            } else if (bw[l].fallen || !(fabs(bw[l].b[TORSO].c.x) < 1e5)) {
              f[l] = -1e9 + bw[l].t;
              Q[l] = 0;
            }
          }
      }
      for (size_t l = 0; l < G.size(); l++)
        if (Q[l]) {
          double x, y, vx, vy;
          com(bw[l], x, y, vx, vy);
          f[l] = x + vw * vx - yw * max(0.0, y + .0) - lam * tk[l];
        }
      evals += G.size();
    };
    auto put_ = [&](vector<vector<Gene>>& G) {
      vector<double> f;
      eval(G, f);
      for (size_t l = 0; l < G.size(); l++) {
        bool dup = 0;
        for (auto& e : E)
          if (e.f == f[l]) dup = 1;
        if (dup) continue;
        E.push_back({G[l], f[l]});
      }
      sort(E.begin(), E.end(), [](const Ind& a, const Ind& b) { return a.f > b.f; });
      if ((int)E.size() > P) E.resize(P);
    };
    auto T0 = chrono::steady_clock::now();
    auto el = [&] { return chrono::duration<double>(chrono::steady_clock::now() - T0).count(); };
    for (size_t i = 0; i < pop.size(); i += 8) {
      vector<vector<Gene>> G(pop.begin() + i, pop.begin() + min(pop.size(), i + 8));
      put_(G);
    }
    while (el() < sec) {
      vector<vector<Gene>> G;
      for (int l = 0; l < 8; l++) {
        int a = (int)(r.u() * r.u() * E.size());
        vector<Gene> g = E[a].g;
        if (r.u() < .25 && E.size() > 1) {
          auto& h = E[r.i(E.size())].g;
          int k = r.i(H);
          copy(h.begin() + k, h.end(), g.begin() + k);
        }
        int m = 1 + r.i(3);
        while (m--) {
          int j = r.i(H);
          double z = r.u();
          if (z < .3) {
            int len = 1 + r.i(6), a = r.i(9);
            for (int k = j; k < min(H, j + len); k++) g[k].a = a;
          } else if (z < .4) {
            if (j) g[j].a = g[j - 1].a;
          } else if (z < .7) {
            if (g[j].n) {
              double s = pow(10, -r.u() * 4);
              g[j].n = max(0.0, min(nmax, g[j].n * (1 + (r.u() - .5) * 2 * s) + r.i(3) - 1));
            } else
              g[j].n = r.u() < .5 ? r.i(6) : rn();
          } else if (z < .8)
            g[j].n = 0;
          else if (z < .9)
            g[j].n = rn();
          else {
            int k = min(H - 1, max(0, j + (r.i(2) ? 1 : -1)));
            swap(g[j], g[k]);
          }
        }
        G.push_back(g);
      }
      put_(G);
    }
    if (E.empty() || E[0].f < -1e8) {
      printf("dead at %d\n", S.t);
      return 1;
    }
    auto& b = E[0].g;
    if (E[0].f > 1e5) break;
    for (int i = 0; i < CM; i++) {
      pauseT(S, b[i].n);
      S.step(b[i].a);
      done.push_back({b[i].a, b[i].n});
    }
    pop.clear();
    for (auto& e : E) {
      vector<Gene> g(e.g.begin() + CM, e.g.end());
      while ((int)g.size() < H) g.push_back(rg(g.back().a));
      pop.push_back(g);
    }
    double x, vx, vy;
    com(S, x, y, vx, vy);
    static int k = 0;
    if (k++ % 5 == 0) {
      printf("t%d x%.1f v%.1f rate %.4f  %ld evals, plan rate %.3f\n", S.t, x, vx, (x - X0) / max(1, S.t - t0), evals,
             (E[0].f - vw * 45 - x) / (H - CM));
      fflush(stdout);
    }
    string s;
    for (auto z : done) put(s, z);
    FILE* f = fopen(out.c_str(), "w");
    fprintf(f, "-%d %d %s\n", S.t, pre, s.c_str());
    fclose(f);
  }
  if (bestFin < (1 << 30)) {
    string s;
    long tk = 0;
    for (auto z : finPre) put(s, z), tk += z.n;
    for (auto g : finPlan) put(s, {g.a, g.n}), tk += g.n;
    FILE* f = fopen(out.c_str(), "w");
    fprintf(f, "%d %d %s\n", bestFin, pre, s.c_str());
    fclose(f);
    printf("GOAL t=%d (%.3fs) ticks%ld %s\n", bestFin, bestFin / 30.0, tk, out.c_str());
  }
}
