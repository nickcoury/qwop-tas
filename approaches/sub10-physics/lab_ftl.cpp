// Zero-copy 12-thread AVX2/OpenMP physics lab for sub-19s / FTL discovery on shared sim/sim.cpp
#include "seq.h"
#include <cstdio>
#include <cmath>
#include <vector>
#include <algorithm>
#include <omp.h>

static inline double comX(const World& w) {
  double sx = 0, sm = 0;
  for (int i = 0; i < 12; i++) { sx += BC[i].m * w.b[i].c.x; sm += BC[i].m; }
  return sx / sm;
}
static inline double comVx(const World& w) {
  double sv = 0, sm = 0;
  for (int i = 0; i < 12; i++) { sv += BC[i].m * w.b[i].v.x; sm += BC[i].m; }
  return sv / sm;
}
static inline long ticksForTargetTq(const World& w, double targetTq) {
  double rate = -4.0 * (w.b[HEAD].a + 0.2);
  if (fabs(rate) < 1e-4) return -1;
  double diff = targetTq - w.b[HEAD].tq;
  if (diff * rate <= 0) return -1;
  double n = diff / rate;
  if (n < 1 || n > 20000000.0) return -1;
  return (long)llround(n);
}

struct Cand {
  float score;
  int parent;
  int n;
  uint8_t a;
  uint16_t bin;
  float cvx;
  float dcom;
};

struct Hist {
  int prev;
  int n;
  uint8_t a;
};

int main(int argc, char** argv) {
  initConst();
  int startTick = argc > 1 ? atoi(argv[1]) : 100;
  int horizon   = argc > 2 ? atoi(argv[2]) : 50;
  int W         = argc > 3 ? atoi(argv[3]) : 2000;
  int mode      = argc > 4 ? atoi(argv[4]) : 0; // 0=cruise, 1=hurdle-FTL, 2=2D-vertical-clamp, 3=standing-start
  int preTicks  = argc > 5 ? atoi(argv[5]) : -1;

  int t, p; std::string s;
  rd("runs/help-glitch/19.233.txt", t, p, s);
  setPre(preTicks >= 0 ? preTicks : p);
  World w0; initWorld(w0);
  auto q = parseSeq(s);
  if (startTick > 0) {
    for (int i = 0; i < startTick; i++) { pauseT(w0, q[i].n); w0.step(q[i].a); }
  }

  World wb = w0;
  double baseX0 = comX(wb);
  if (preTicks < 0) {
    for (int i = startTick; i < startTick + horizon && i < (int)q.size(); i++) {
      pauseT(wb, q[i].n); wb.step(q[i].a);
    }
  }
  double baseDX = comX(wb) - baseX0;
  printf("================================================================\n");
  printf("Start tick=%d (pre=%d, torsoX=%.2f, comX=%.2f, comVx=%.2f, htopX=%.2f) | H=%d | W=%d | mode=%d\n",
         startTick, preTicks >= 0 ? preTicks : p, w0.b[TORSO].c.x, baseX0, comVx(w0), w0.b[HTOP].c.x, horizon, W, mode);
  if (preTicks < 0)
    printf("Baseline 19.233 over %d ticks: dCOM=%.3f (avg %.4f/step = %.3f m/s), end comVx=%.2f\n",
           horizon, baseDX, baseDX / horizon, (baseDX / horizon) * 3.0, comVx(wb));

  std::vector<World> beamW = {w0};
  std::vector<int> beamH = {-1};
  std::vector<float> beamMaxV = {(float)comVx(w0)};
  std::vector<float> beamMaxD = {0.0f};
  std::vector<Hist> hist;
  hist.reserve(W * horizon);

  const double targetTqs[] = {
    -2e6, -5e5, -2e5, -1.2e5, -7e4, -4e4, -2e4, -8e3, -2e3,
    0, 2e3, 8e3, 2e4, 4e4, 7e4, 1.2e5, 2e5, 5e5, 2e6
  };
  const long direct[] = {100, 500, 2500, 12000, 60000};
  const int NBINS = 14 * 11 * 6;
  double tStart = omp_get_wtime();

  for (int step = 1; step <= horizon; step++) {
    int nThreads = omp_get_max_threads();
    std::vector<std::vector<Cand>> locals(nThreads);

    #pragma omp parallel
    {
      int tid = omp_get_thread_num();
      auto& out = locals[tid];
      out.reserve(W * 120 / nThreads);

      #pragma omp for schedule(dynamic, 8)
      for (int bi = 0; bi < (int)beamW.size(); bi++) {
        const World& cur = beamW[bi];
        double cx0 = comX(cur);

        long ns[32]; int nn = 0;
        ns[nn++] = 0;
        for (double ttq : targetTqs) {
          long n = ticksForTargetTq(cur, ttq);
          if (n > 0) ns[nn++] = n;
        }
        for (long dn : direct) ns[nn++] = dn;
        std::sort(ns, ns + nn);
        nn = (int)(std::unique(ns, ns + nn) - ns);

        for (int ni = 0; ni < nn; ni++) {
          long n = ns[ni];
          World wp = cur;
          if (n > 0) pauseT(wp, n);
          for (int a = 0; a < 9; a++) {
            // For speed, try all 9 actions on n==0 and subset {0,1,2,3,4,6,7} on pauses if large W
            if (n > 0 && W >= 2000 && (a == 5 || a == 8)) continue;
            World wn = wp;
            wn.step(a);
            if (wn.fallen) continue;
            if (wn.b[TORSO].c.y < -4.9) continue; // avoid y<-5 camera freeze mismatch!

            double cx1 = comX(wn);
            double dcom = cx1 - cx0;
            double cvx = comVx(wn);
            double sc = 0;
            if (mode == 0) {
              sc = (cx1 - baseX0) + 2.0 * cvx;
            } else if (mode == 1) {
              double hdx = wn.b[TORSO].c.x - wn.b[HTOP].c.x;
              double sBonus = (hdx > -1.0 && hdx < 4.0) ? 12.0 * std::max(0.0, 2.5 - fabs(hdx - 0.8)) : 0.0;
              double ftlBonus = (dcom > 1.95) ? 60.0 * (dcom - 1.95) : 0.0;
              sc = (cx1 - baseX0) + 1.8 * cvx + sBonus + ftlBonus;
            } else if (mode == 2) {
              // Strongly reward breaking 44.5 -> 47+ via 2D vertical clamp!
              sc = (cx1 - baseX0) + 3.5 * cvx + (cvx > 44.5 ? 25.0 * (cvx - 44.5) : 0.0);
            } else {
              // Mode 3: Standing start optimization (maximize x + 2.2 * vx!)
              sc = (cx1 - baseX0) + 2.2 * cvx;
            }

            int bta = std::clamp((int)floor((wn.b[TORSO].a + 3.5) * 2.0), 0, 13);
            int bha = std::clamp((int)floor((wn.b[HEAD].a + 3.5) * 1.5), 0, 10);
            int by  = std::clamp((int)floor((wn.b[TORSO].c.y + 5.0) * 0.4), 0, 5);
            uint16_t bin = (uint16_t)((bta * 11 + bha) * 6 + by);

            out.push_back({(float)sc, bi, (int)n, (uint8_t)a, bin, (float)cvx, (float)dcom});
          }
        }
      }
    }

    // Merge lightweight 24-byte Cands
    size_t tot = 0;
    for (auto& v : locals) tot += v.size();
    std::vector<Cand> all;
    all.reserve(tot);
    for (auto& v : locals) {
      all.insert(all.end(), v.begin(), v.end());
      v.clear();
    }
    // Partial sort top ~W*12 candidates for bin selection (way faster than full sort!)
    size_t keep = std::min(all.size(), (size_t)W * 12);
    std::partial_sort(all.begin(), all.begin() + keep, all.end(),
                      [](const Cand& a, const Cand& b) { return a.score > b.score; });

    std::vector<Cand> sel;
    sel.reserve(W);
    int binCnt[NBINS] = {0};
    int perBin = std::max(4, W / 180);
    for (size_t i = 0; i < keep && (int)sel.size() < W; i++) {
      if (binCnt[all[i].bin] >= perBin) continue;
      binCnt[all[i].bin]++;
      sel.push_back(all[i]);
    }
    // Fill any remaining slots if bins were sparse
    if ((int)sel.size() < W) {
      for (size_t i = 0; i < keep && (int)sel.size() < W; i++) {
        if (binCnt[all[i].bin] < perBin * 3) {
          binCnt[all[i].bin]++;
          sel.push_back(all[i]);
        }
      }
    }

    // Materialize ONLY the W survivors in parallel!
    std::vector<World> nextW(sel.size());
    std::vector<int> nextH(sel.size());
    std::vector<float> nextMaxV(sel.size()), nextMaxD(sel.size());
    int hBase = (int)hist.size();
    hist.resize(hBase + sel.size());

    #pragma omp parallel for schedule(static)
    for (int i = 0; i < (int)sel.size(); i++) {
      const Cand& c = sel[i];
      World wn = beamW[c.parent];
      if (c.n > 0) pauseT(wn, c.n);
      wn.step(c.a);
      nextW[i] = wn;
      hist[hBase + i] = {beamH[c.parent], c.n, c.a};
      nextH[i] = hBase + i;
      nextMaxV[i] = std::max(beamMaxV[c.parent], c.cvx);
      nextMaxD[i] = std::max(beamMaxD[c.parent], c.dcom);
    }
    beamW.swap(nextW);
    beamH.swap(nextH);
    beamMaxV.swap(nextMaxV);
    beamMaxD.swap(nextMaxD);

    if (step % 10 == 0 || step == horizon) {
      double bestDX = -1e9, bestV = -1e9, bestMaxD = 0;
      int bestIdx = 0;
      for (int i = 0; i < (int)beamW.size(); i++) {
        double dx = comX(beamW[i]) - baseX0;
        if (dx > bestDX) { bestDX = dx; bestIdx = i; }
        bestV = std::max(bestV, comVx(beamW[i]));
        bestMaxD = std::max(bestMaxD, (double)beamMaxD[i]);
      }
      const World& b = beamW[bestIdx];
      printf("step %2d/%d (%.1fs) | best dCOM=%6.2f (avg %.4f/step = %.3f m/s) | comVx=%.2f (beamMaxV=%.2f) | maxStepD=%.4f | ta=%.2f y=%.2f htop-t=%+.1f\n",
             step, horizon, omp_get_wtime() - tStart, bestDX, bestDX/step, (bestDX/step)*3.0,
             comVx(b), bestV, bestMaxD, b.b[TORSO].a, b.b[TORSO].c.y, b.b[HTOP].c.x - b.b[TORSO].c.x);
      fflush(stdout);
    }
  }
  return 0;
}
