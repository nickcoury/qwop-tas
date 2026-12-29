// 12-thread Continuous Pause-Duration & Action Polisher for QWOP TAS.
// Stage 1: Exact backward coordinate descent on (n_i, a_i) + paired (n_i, n_{i+1}) across the whole run.
// Stage 2: Multi-tick window continuous random-direction search (CMA-ES style multiplicative pause mutations)
//          maximizing (early finish t, then leftFoot.x at finish-1 to pull landing 1 tick earlier!).
#include "seq.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <string>
#include <algorithm>
#include <omp.h>

using namespace std;

struct Rng {
  uint64_t s;
  uint32_t n() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (uint32_t)(s >> 32); }
  double u() { return n() / 4294967296.0; }
  int i(int k) { return (int)(n() % (uint32_t)k); }
};

struct EvalRes {
  bool landed;
  int t;
  double lfootPenult; // leftFoot.x on tick t-1 (pushing this >1000 pulls landing 1 tick earlier!)
  double comPenult;
  long paused;
};

static EvalRes evalFrom(const World& wStart, const vector<St>& seq, int fromIdx, int maxT, double yguard) {
  World w = wStart;
  double lfPrev = w.b[LFOOT].c.x, cxPrev = w.b[TORSO].c.x;
  long p = 0;
  for (int i = fromIdx; i < (int)seq.size() && w.t < maxT; i++) {
    if (seq[i].n > 0) { pauseT(w, seq[i].n); p += seq[i].n; }
    lfPrev = w.b[LFOOT].c.x;
    cxPrev = w.b[TORSO].c.x;
    w.step(seq[i].a);
    if (w.fallen || w.b[TORSO].c.y < yguard) return {false, 1 << 30, -1e9, -1e9, p};
    if (w.landed) return {true, w.t, lfPrev, cxPrev, p};
  }
  return {false, 1 << 30, -1e9, -1e9, p};
}

static bool better(const EvalRes& a, const EvalRes& b) {
  if (a.landed != b.landed) return a.landed;
  if (!a.landed) return false;
  if (a.t != b.t) return a.t < b.t;
  if (fabs(a.lfootPenult - b.lfootPenult) > 1e-6) return a.lfootPenult > b.lfootPenult;
  return a.paused < b.paused;
}

static void saveRun(const string& fn, int t, int pre, const vector<St>& seq) {
  string s;
  for (int i = 0; i < t && i < (int)seq.size(); i++) put(s, seq[i]);
  FILE* f = fopen(fn.c_str(), "w");
  fprintf(f, "%d %d %s\n", t, pre, s.c_str());
  fclose(f);
}

int main(int argc, char** argv) {
  if (argc < 3) {
    printf("usage: polish in.txt out.txt [rounds=8] [yguard=-4.95]\n");
    return 1;
  }
  initConst();
  string inPath = argv[1], outPath = argv[2];
  int rounds = argc > 3 ? atoi(argv[3]) : 8;
  double yguard = argc > 4 ? atof(argv[4]) : -4.95;

  int t0, pre; string s0;
  if (!rd(inPath, t0, pre, s0)) { fprintf(stderr, "Cannot read %s\n", inPath.c_str()); return 1; }
  vector<St> seq = parseSeq(s0);
  setPre(pre);

  auto buildCache = [&](const vector<St>& sq) {
    vector<World> cache(sq.size() + 1);
    initWorld(cache[0]);
    for (size_t i = 0; i < sq.size(); i++) {
      cache[i + 1] = cache[i];
      if (sq[i].n > 0) pauseT(cache[i + 1], sq[i].n);
      cache[i + 1].step(sq[i].a);
    }
    return cache;
  };

  vector<World> cache = buildCache(seq);
  EvalRes best = evalFrom(cache[0], seq, 0, (int)seq.size() + 5, yguard);
  if (!best.landed) { fprintf(stderr, "Input run did not land (or violated yguard)\n"); return 1; }
  seq.resize(best.t);
  printf("[polish] Start: %d steps (%.3fs), penult LFOOT.x=%.3f\n", best.t, best.t / 30.0, best.lfootPenult);
  fflush(stdout);

  const double scales[] = {
    0.0, 0.5, 0.7, 0.82, 0.90, 0.95, 0.98, 0.99, 0.995, 1.005, 1.01, 1.02, 1.05, 1.10, 1.18, 1.30, 1.5, 2.0
  };
  const int deltas[] = {-200, -50, -10, -2, -1, 1, 2, 10, 50, 200};
  const int freshN[] = {50, 300, 1500, 6000, 25000, 50000, 80000};

  for (int rdIdx = 1; rdIdx <= rounds; rdIdx++) {
    int improved = 0;
    double tStart = omp_get_wtime();

    // Stage 1: Backward single-tick coordinate descent on (n_i, a_i)
    for (int i = best.t - 1; i >= 0; i--) {
      // Build candidates for tick i
      vector<St> cands;
      cands.reserve(64);
      int curN = seq[i].n;
      uint8_t curA = seq[i].a;

      // Action mutations with current n
      for (uint8_t a = 0; a < 9; a++) if (a != curA) cands.push_back({a, curN});

      // Continuous pause mutations
      if (curN > 0) {
        for (double sc : scales) {
          int nn = (int)llround(curN * sc);
          if (nn != curN && nn >= 0 && nn <= 2000000) cands.push_back({curA, nn});
        }
        for (int dl : deltas) {
          int nn = curN + dl;
          if (nn >= 0 && nn <= 2000000) cands.push_back({curA, nn});
        }
      } else {
        for (int fn : freshN) cands.push_back({curA, fn});
      }

      // Evaluate all candidates in parallel
      EvalRes locBest = best;
      St locSt = seq[i];
      bool found = false;

      #pragma omp parallel
      {
        EvalRes tb = best;
        St ts = seq[i];
        bool tf = false;
        vector<St> tmp = seq;

        #pragma omp for schedule(static)
        for (int ci = 0; ci < (int)cands.size(); ci++) {
          tmp[i] = cands[ci];
          EvalRes r = evalFrom(cache[i], tmp, i, best.t, yguard);
          if (better(r, tb)) {
            tb = r; ts = cands[ci]; tf = true;
          }
        }
        if (tf) {
          #pragma omp critical
          {
            if (better(tb, locBest)) { locBest = tb; locSt = ts; found = true; }
          }
        }
      }

      if (found) {
        bool tickDrop = (locBest.t < best.t);
        seq[i] = locSt;
        best = locBest;
        seq.resize(best.t);
        cache = buildCache(seq);
        improved++;
        if (tickDrop) {
          printf("  [R%d S1] TICK DROP at i=%d! -> %d steps (%.3fs) penultLF=%.3f\n",
                 rdIdx, i, best.t, best.t / 30.0, best.lfootPenult);
          fflush(stdout);
          saveRun(outPath, best.t, pre, seq);
          if (i >= best.t) i = best.t - 1;
        }
      }
    }

    // Stage 2: Windowed multi-pause random-direction continuous search (CMA-ES style)
    int nTrials = 4000;
    for (int winEnd = best.t; winEnd >= 30; winEnd -= 35) {
      int winStart = max(0, winEnd - 45);
      EvalRes locBest = best;
      vector<St> locSeq;
      bool found = false;

      #pragma omp parallel
      {
        int tid = omp_get_thread_num();
        Rng r{((uint64_t)rdIdx * 1000003ull) ^ ((uint64_t)winStart * 9176ull) ^ ((uint64_t)(tid + 1) * 0x9E3779B97F4A7C15ull)};
        EvalRes tb = best;
        vector<St> tBest;
        bool tf = false;
        vector<St> tmp = seq;

        #pragma omp for schedule(static)
        for (int tr = 0; tr < nTrials; tr++) {
          // Restore window
          for (int k = winStart; k < min(winEnd, (int)seq.size()); k++) tmp[k] = seq[k];

          int nMut = 1 + r.i(4);
          int firstIdx = winEnd;
          double sigma = (tr % 4 == 0) ? 0.02 : (tr % 4 == 1) ? 0.06 : (tr % 4 == 2) ? 0.15 : 0.35;
          for (int m = 0; m < nMut; m++) {
            int idx = winStart + r.i(min(winEnd, (int)seq.size()) - winStart);
            if (idx < firstIdx) firstIdx = idx;
            if (r.u() < 0.30) {
              tmp[idx].a = (uint8_t)r.i(9);
            }
            if (tmp[idx].n > 0) {
              double factor = exp((r.u() * 2.0 - 1.0) * sigma);
              int nn = max(0, min(2000000, (int)llround(tmp[idx].n * factor)));
              tmp[idx].n = nn;
            } else if (r.u() < 0.25) {
              tmp[idx].n = (int)exp(r.u() * log(120000.0));
            }
          }
          if (firstIdx >= (int)cache.size()) continue;
          EvalRes res = evalFrom(cache[firstIdx], tmp, firstIdx, best.t, yguard);
          if (better(res, tb)) {
            tb = res;
            tBest.assign(tmp.begin(), tmp.begin() + res.t);
            tf = true;
          }
        }
        if (tf) {
          #pragma omp critical
          {
            if (better(tb, locBest)) { locBest = tb; locSeq = tBest; found = true; }
          }
        }
      }

      if (found) {
        bool tickDrop = (locBest.t < best.t);
        seq = locSeq;
        best = locBest;
        cache = buildCache(seq);
        improved++;
        if (tickDrop) {
          printf("  [R%d S2] TICK DROP in [%d..%d]! -> %d steps (%.3fs) penultLF=%.3f\n",
                 rdIdx, winStart, winEnd, best.t, best.t / 30.0, best.lfootPenult);
          fflush(stdout);
          saveRun(outPath, best.t, pre, seq);
        }
      }
    }

    printf("[polish R%d] best=%d (%.3fs) penultLF=%.4f improved=%d (%.1fs)\n",
           rdIdx, best.t, best.t / 30.0, best.lfootPenult, improved, omp_get_wtime() - tStart);
    fflush(stdout);
    saveRun(outPath, best.t, pre, seq);
    if (improved == 0) break;
  }
  return 0;
}
