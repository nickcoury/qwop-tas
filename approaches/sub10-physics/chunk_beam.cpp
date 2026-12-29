// 12-thread OpenMP AVX2 Chunk-Beam Search for QWOP TAS (no AVX-512 required).
// Features:
//  - AVX2-vectorized k-NN fragment retrieval
//  - Adjacent-tick Double-Pause 2D Vertical-Clamp generator (whip + instant counter-settle!)
//  - Hurdle-Sandwich FTL trap rewards (torso ahead of hurdleTop, head/arms behind)
//  - Strict y >= -4.95 guard (avoids real-game y < -5 camera-freeze mismatch)
//  - Multi-seed / branching from any run & tick, or from scratch with custom pre
#include "seq.h"
#include <immintrin.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <vector>
#include <array>
#include <string>
#include <map>
#include <unordered_map>
#include <algorithm>
#include <chrono>
#include <dirent.h>
#include <omp.h>

using namespace std;

struct Rng {
  uint64_t s;
  uint32_t n() {
    s ^= s << 13;
    s ^= s >> 7;
    s ^= s << 17;
    return (uint32_t)(s >> 32);
  }
  float u() { return n() / 4294967296.0f; }
  int i(int k) { return (int)(n() % (uint32_t)k); }
};

static inline void comStats(const World& w, double& cx, double& cvx, double& cy, double& cvy) {
  double sx = 0, svx = 0, sy = 0, svy = 0, sm = 0;
  for (int i = 0; i <= TORSO; i++) {
    double m = BC[i].m;
    sm += m;
    sx += m * w.b[i].c.x;
    svx += m * w.b[i].v.x;
    sy += m * w.b[i].c.y;
    svy += m * w.b[i].v.y;
  }
  double inv = 1.0 / sm;
  cx = sx * inv;
  cvx = svx * inv;
  cy = sy * inv;
  cvy = svy * inv;
}

const int D = 48;
struct alignas(32) Feat {
  float v[D];
};

static void extractFeat(const World& w, int mir, Feat& o) {
  int i = 0;
  float* p = o.v;
  const Body& t = w.b[TORSO];
  p[i++] = (float)(t.c.y * 0.5);
  p[i++] = (float)(t.a * 3.0);
  p[i++] = (float)(t.v.x * 0.12);
  p[i++] = (float)(t.v.y * 0.1);
  p[i++] = (float)(t.w * 0.4);
  p[i++] = asinhf((float)(w.b[HEAD].tq / 250.0));
  static const int A[6] = {LTHIGH, LCALF, LFOOT, RTHIGH, RCALF, RFOOT};
  for (int k = 0; k < 6; k++) {
    const Body& b = w.b[A[mir ? (k + 3) % 6 : k]];
    p[i++] = (float)((b.c.x - t.c.x) * 0.4);
    p[i++] = (float)((b.c.y - t.c.y) * 0.4);
    p[i++] = (float)((b.v.x - t.v.x) * 0.05);
    p[i++] = (float)(b.v.y * 0.05);
    p[i++] = (float)(b.w * 0.08);
  }
  p[i++] = (float)((w.b[HEAD].a - t.a) * 0.8);
  p[i++] = (float)(w.b[HEAD].w * 0.05);
  double la = (w.b[LARM].a - t.a) * 0.3, ra = (w.b[RARM].a - t.a) * 0.3;
  p[i++] = (float)(mir ? ra : la);
  p[i++] = (float)(mir ? la : ra);
  double h = w.b[HTOP].c.x - t.c.x;
  p[i++] = (h > -15 && h < 45) ? (float)(1.5 * (1.0 - fabs(h - 15.0) / 30.0)) : 0.0f;
  while (i < D) p[i++] = 0.0f;
}

static inline float featDist(const Feat& a, const Feat& b) {
  __m256 s0 = _mm256_setzero_ps();
  __m256 s1 = _mm256_setzero_ps();
  for (int k = 0; k < D; k += 16) {
    __m256 d0 = _mm256_sub_ps(_mm256_load_ps(a.v + k), _mm256_load_ps(b.v + k));
    __m256 d1 = _mm256_sub_ps(_mm256_load_ps(a.v + k + 8), _mm256_load_ps(b.v + k + 8));
    s0 = _mm256_fmadd_ps(d0, d0, s0);
    s1 = _mm256_fmadd_ps(d1, d1, s1);
  }
  __m256 s = _mm256_add_ps(s0, s1);
  __m128 hi = _mm256_extractf128_ps(s, 1);
  __m128 lo = _mm256_castps256_ps128(s);
  __m128 sum = _mm_add_ps(lo, hi);
  sum = _mm_hadd_ps(sum, sum);
  sum = _mm_hadd_ps(sum, sum);
  return _mm_cvtss_f32(sum);
}

struct Lib {
  vector<Feat> f;
  vector<float> g;
  vector<pair<int, int>> idx;
} L;
vector<vector<St>> SQ;

static void loadLibDir(const string& dir, double qfrac, int cap, int HZ) {
  if (dir == "none" || dir.empty()) return;
  vector<string> fs;
  size_t pos = 0;
  while (pos < dir.size()) {
    size_t c = dir.find(',', pos);
    string item = dir.substr(pos, c == string::npos ? string::npos : c - pos);
    pos = (c == string::npos) ? dir.size() : c + 1;
    if (DIR* d = opendir(item.c_str())) {
      while (dirent* e = readdir(d))
        if (e->d_name[0] != '.' && strstr(e->d_name, ".txt"))
          fs.push_back(item + "/" + e->d_name);
      closedir(d);
    } else {
      fs.push_back(item);
    }
  }
  sort(fs.begin(), fs.end());
  static const int MR[9] = {0, 2, 1, 4, 3, 8, 7, 6, 5};
  struct Entry { float g; Feat f; int s, i; };
  vector<Entry> all;
  for (auto& fn : fs) {
    int t, p; string s;
    if (!rd(fn, t, p, s)) continue;
    vector<St> a = parseSeq(s), m = a;
    for (auto& z : m) z.a = MR[z.a];
    int si = (int)SQ.size();
    SQ.push_back(a);
    SQ.push_back(m);
    setPre(p);
    World w; initWorld(w);
    vector<float> x;
    vector<Feat> f0, f1;
    for (size_t i = 0; i < a.size() && !w.fallen; i++) {
      Feat u, v;
      extractFeat(w, 0, u);
      extractFeat(w, 1, v);
      f0.push_back(u);
      f1.push_back(v);
      if (a[i].n) {
        pauseT(w, a[i].n);
        SQ[si][i].n = SQ[si + 1][i].n = (int)std::clamp(w.b[HEAD].tq, -2e9, 2e9);
        if (!SQ[si][i].n) SQ[si][i].n = SQ[si + 1][i].n = 1;
      }
      w.step(a[i].a);
      x.push_back((float)w.b[TORSO].c.x);
    }
    for (int i = 0; i + HZ < (int)x.size(); i++) {
      float g = (x[i + HZ] - x[i]) / HZ * 3.0f;
      all.push_back({g, f0[i], si, i});
      if (i >= 40) all.push_back({g, f1[i], si + 1, i});
    }
  }
  if (all.empty()) return;
  sort(all.begin(), all.end(), [](const Entry& a, const Entry& b) { return a.g > b.g; });
  size_t keep = min((size_t)cap, max((size_t)400, (size_t)(all.size() * qfrac)));
  all.resize(min(keep, all.size()));
  for (auto& z : all) {
    L.f.push_back(z.f);
    L.g.push_back(z.g);
    L.idx.push_back({z.s, z.i});
  }
  printf("[Lib] Loaded %zu fragments from %zu files\n", L.f.size(), fs.size());
}

template <int K>
static void knn(const Feat& f, float gw, int* bi) {
  float bd[K];
  for (int k = 0; k < K; k++) { bd[k] = 1e9f; bi[k] = 0; }
  int n = (int)L.f.size();
  for (int i = 0; i < n; i++) {
    float d = featDist(f, L.f[i]) - gw * L.g[i];
    if (d < bd[K - 1]) {
      int m = K - 1;
      while (m > 0 && bd[m - 1] > d) { bd[m] = bd[m - 1]; bi[m] = bi[m - 1]; m--; }
      bd[m] = d; bi[m] = i;
    }
  }
}

struct Chunk {
  uint8_t a[10];
  int n[10];
};

struct LogNode {
  int prev;
  Chunk ch;
};

struct State {
  World w;
  int log;
  uint8_t last;
  long ticks;
  float maxV;
  float maxStepD;
};

struct Cand {
  float sc;
  float cvx;
  int par;
  uint32_t bin;
  Chunk ch;
  long ticks;
  float maxV;
  float maxStepD;
};

static map<string, string> O;
static double optD(const char* k, double d) { auto i = O.find(k); return i == O.end() ? d : atof(i->second.c_str()); }
static string optS(const char* k, string d) { auto i = O.find(k); return i == O.end() ? d : i->second; }

int main(int argc, char** argv) {
  for (int i = 1; i < argc; i++) {
    string s = argv[i];
    size_t e = s.find('=');
    if (e != string::npos) O[s.substr(0, e)] = s.substr(e + 1);
  }

  int W = (int)optD("W", 1600);
  int K = (int)optD("K", 28);
  int CH = (int)optD("CH", 5);
  int per = (int)optD("per", 5);
  int cpar = (int)optD("cp", 4);
  int PRE = (int)optD("pre", 15);
  int tmax = (int)optD("tmax", 577);
  int hold = (int)optD("hold", 7);
  double vw = optD("vw", 5.5);
  double goal = optD("goal", 1000.0);
  double tb = optD("tb", 90.0);
  double pp = optD("pp", 0.55);
  double ppPair = optD("ppPair", 0.45); // chance a pause is paired with an immediate counter-settle pause on z+1!
  double nmax = optD("nmax", 450000.0);
  double tmaxq = optD("tqmax", 2e7);
  double pl = optD("pl", 0.45);
  double mut = optD("mut", 0.45);
  double gw = optD("gw", 0.8);
  double lam = optD("lam", 0.0);
  double vcw = optD("vcw", 3.0);
  double ftlw = optD("ftlw", 0.0);
  double airw = optD("airw", 0.0);   // bonus for low-friction gliding / airborne speed
  double flatw = optD("flatw", 0.0); // bonus for flatter back-angle (torsoA near -2.85) for vertical neck whip!
  double yguard = optD("yguard", -4.95);
  int seed = (int)optD("seed", 1);
  string out = optS("out", "work/out.txt");

  initConst();
  loadLibDir(optS("lib", "work/lib_runs,approaches/beam-search/seeds/glitch"), optD("q", 0.30), (int)optD("cap", 2200), (int)optD("hz", 50));
  if (L.f.empty()) pl = 0.0;

  vector<St> PS;
  if (O.count("from")) {
    int t, p; string s;
    if (!rd(optS("from", ""), t, p, s)) { fprintf(stderr, "Cannot read from\n"); return 1; }
    PS = parseSeq(s);
    int at = (int)optD("at", 0);
    if (at < (int)PS.size()) PS.resize(at);
    PRE = p;
  }
  setPre(PRE);

  State s0;
  initWorld(s0.w);
  s0.log = -1; s0.last = 0; s0.ticks = 0; s0.maxV = 0; s0.maxStepD = 0;
  for (auto& z : PS) {
    s0.ticks += z.n;
    if (z.n) pauseT(s0.w, z.n);
    s0.w.step(z.a);
    s0.last = z.a;
  }
  if (s0.w.fallen) { fprintf(stderr, "Start state already fallen\n"); return 1; }

  double x0, vx0, y0, vy0;
  comStats(s0.w, x0, vx0, y0, vy0);
  printf("[chunk_beam] start t=%d pre=%d comX=%.2f comVx=%.2f htopX=%.1f | W=%d K=%d CH=%d vw=%.1f pp=%.2f pair=%.2f vcw=%.1f ftlw=%.1f goal=%.0f tb=%.0fs\n",
         s0.w.t, PRE, x0, vx0, s0.w.b[HTOP].c.x, W, K, CH, vw, pp, ppPair, vcw, ftlw, goal, tb);
  fflush(stdout);

  vector<State> cur = {s0};
  vector<LogNode> lg;
  lg.reserve(2500000);

  auto buildSeq = [&](int logIdx, const Chunk* tail, int tailLen) {
    vector<int> chain;
    for (int l = logIdx; l >= 0; l = lg[l].prev) chain.push_back(l);
    string s;
    for (auto& z : PS) put(s, z);
    for (int i = (int)chain.size() - 1; i >= 0; i--) {
      const Chunk& ch = lg[chain[i]].ch;
      for (int k = 0; k < CH; k++) put(s, {ch.a[k], ch.n[k]});
    }
    if (tail) {
      for (int k = 0; k < tailLen; k++) put(s, {tail->a[k], tail->n[k]});
    }
    return s;
  };

  auto T0 = chrono::steady_clock::now();
  auto EL = [&]() { return chrono::duration<double>(chrono::steady_clock::now() - T0).count(); };

  int bestT = 1 << 30;
  string bestSeq;
  long totalSteps = 0;
  const double targetTqs[] = {
    -1.2e6, -4e5, -2e5, -1.2e5, -8e4, -5e4, -2.5e4, -1e4, -3e3, 0, 2e3, 6e3, 1.5e4, 3.5e4, 7e4, 1.5e5, 4e5, 1.2e6
  };
  const int NTQ = (int)(sizeof(targetTqs) / sizeof(targetTqs[0]));
  const double settleTqs[] = { -5e3, -1e3, 1, 1e3, 3e3, 8e3, 2e4, 5e4 };
  const int NSET = (int)(sizeof(settleTqs) / sizeof(settleTqs[0]));

  for (int d = 0; !cur.empty(); d++) {
    int nThreads = omp_get_max_threads();
    vector<vector<Cand>> locals(nThreads);
    vector<int> tBestT(nThreads, 1 << 30);
    vector<string> tBestSeq(nThreads);
    long stepCountIter = 0;

    int KK = (d == 0) ? K * 18 : K;

    #pragma omp parallel reduction(+:stepCountIter)
    {
      int tid = omp_get_thread_num();
      auto& out = locals[tid];
      out.reserve(cur.size() * KK / nThreads + 64);

      #pragma omp for schedule(dynamic, 4)
      for (int i = 0; i < (int)cur.size(); i++) {
        Rng r{((uint64_t)seed * 0x9E3779B97F4A7C15ull) ^ ((uint64_t)(d + 1) * 0xBF58476D1CE4E5B9ull) ^ ((uint64_t)(i + 1) * 0x94D049BB133111EBull)};
        const State& st = cur[i];
        int nn[8];
        if (pl > 0.0) {
          Feat f;
          extractFeat(st.w, 0, f);
          knn<8>(f, (float)gw, nn);
        }

        for (int k = 0; k < KK; k++) {
          Chunk ch{};
          int tt[10] = {0};

          float u = r.u();
          if (k == 0) {
            for (int z = 0; z < CH; z++) ch.a[z] = st.last;
          } else if (u < pl) {
            int e = nn[k <= 4 ? k - 1 : r.i(8)];
            const auto& sq = SQ[L.idx[e].first];
            int j = L.idx[e].second + (r.u() < 0.35f ? r.i(5) - 2 : 0);
            for (int z = 0; z < CH; z++) {
              int y = j + z;
              if (y >= 0 && y < (int)sq.size()) {
                ch.a[z] = sq[y].a;
                if (pp > 0 && sq[y].n) tt[z] = sq[y].n;
              } else ch.a[z] = 0;
            }
            if (r.u() < mut) {
              int s = r.i(CH), len = 1 + r.i(3), act = r.i(9);
              for (int z = s; z < min(CH, s + len); z++) ch.a[z] = (uint8_t)act;
            }
          } else {
            uint8_t act = st.last;
            int left = r.u() < 0.5f ? 1 + r.i(CH) : 0;
            for (int z = 0; z < CH; z++) {
              if (left <= 0) {
                act = (uint8_t)r.i(9);
                left = 1 + (int)(r.u() * r.u() * hold);
              }
              ch.a[z] = act;
              left--;
            }
          }

          // Inject primary pause (plus optional adjacent-tick counter-settle pause!)
          if (r.u() < pp) {
            int z = r.i(CH);
            if (r.u() < 0.50f) {
              tt[z] = (int)targetTqs[r.i(NTQ)];
              if (tt[z] == 0) tt[z] = 1;
              ch.n[z] = 0;
            } else {
              tt[z] = 0;
              ch.n[z] = max(1, (int)exp(r.u() * log(nmax)));
            }
            // Paired counter-settle pause on z+1 (exact pattern that gave 45.43 = 5.45 m/s!)
            if (z + 1 < CH && r.u() < ppPair) {
              tt[z + 1] = (int)settleTqs[r.i(NSET)];
              ch.n[z + 1] = 0;
            }
          }

          World w = st.w;
          long addTicks = 0;
          float maxV = st.maxV, maxSD = st.maxStepD;
          bool ok = true;
          double sumFtl = 0.0, sumVc = 0.0, sumAir = 0.0;
          double prevCx, prevCvx, prevCy, prevCvy;
          comStats(w, prevCx, prevCvx, prevCy, prevCvy);

          for (int z = 0; z < CH; z++) {
            if (tt[z] != 0) {
              double dd = -4.0 * (w.b[HEAD].a + 0.2);
              if (fabs(dd) > 1e-4) {
                double kn = (tt[z] - w.b[HEAD].tq) / dd;
                ch.n[z] = (kn > 0.5 && kn < nmax * 5.0) ? (int)(kn + 0.5) : 0;
              } else ch.n[z] = 0;
            }
            if (ch.n[z] > 0) {
              double dd = -4.0 * (w.b[HEAD].a + 0.2);
              if (fabs(w.b[HEAD].tq + dd * ch.n[z]) > tmaxq) ch.n[z] = 0;
            }
            if (ch.n[z] > 0) {
              pauseT(w, ch.n[z]);
              addTicks += ch.n[z];
            }
            w.step(ch.a[z]);
            stepCountIter++;

            if (w.fallen || !(fabs(w.b[TORSO].c.x) < 1e5) || w.b[TORSO].c.y < yguard) {
              ok = false;
              break;
            }

            double cx, cvx, cy, cvy;
            comStats(w, cx, cvx, cy, cvy);
            double stepD = cx - prevCx;
            if (cvx > maxV) maxV = (float)cvx;
            if (stepD > maxSD) maxSD = (float)stepD;
            if (stepD > 1.82) sumFtl += (stepD - 1.82);
            if (cvx > 44.5) sumVc += (cvx - 44.5) + (cvx > 45.2 ? 3.0 * (cvx - 45.2) : 0.0);
            if (w.nc <= 2 && cvx > 43.0) sumAir += (cvx - 43.0);
            prevCx = cx;

            bool hitGoal = (goal >= 1000.0) ? w.landed : (w.b[TORSO].c.x >= goal);
            if (hitGoal) {
              if (w.t < tBestT[tid]) {
                tBestT[tid] = w.t;
                tBestSeq[tid] = buildSeq(st.log, &ch, z + 1);
              }
              ok = false;
              break;
            }
          }
          if (!ok) continue;

          double cx, cvx, cy, cvy;
          comStats(w, cx, cvx, cy, cvy);
          double an = w.b[TORSO].a, tq = w.b[HEAD].tq;
          double sc = cx + vw * cvx - lam * (st.ticks + addTicks);
          if (vcw > 0.0) sc += vcw * sumVc;
          if (airw > 0.0) sc += airw * sumAir;
          if (flatw > 0.0) sc -= flatw * fabs(an - (-1.95));
          if (ftlw > 0.0 && cx > 480.0) {
            double hdx = w.b[TORSO].c.x - w.b[HTOP].c.x;
            // Reward torso ahead of hurdleTop while hurdle stays right behind torso!
            double sw = (hdx > 0.0 && hdx < 5.0) ? (6.0 - hdx) : 0.0;
            sc += ftlw * (25.0 * sumFtl + 4.0 * sw);
          }

          int fx = (int)floor((w.b[LFOOT].c.x - w.b[RFOOT].c.x) / 3.0);
          int fy = (int)floor((w.b[LFOOT].c.y - w.b[RFOOT].c.y) / 3.0);
          int tqb = (int)floor(fabs(tq) < 400 ? tq / 40.0 : (tq > 0 ? 10.0 + log2(tq / 400.0) * 3.0 : -10.0 - log2(-tq / 400.0) * 3.0));
          uint32_t bin = (uint32_t)(((fx + 32) & 63) | (((fy + 32) & 63) << 6) |
                         ((((int)floor(an * 5.0) + 32) & 63) << 12) |
                         ((((int)floor(cvx / 4.0) + 8) & 31) << 18) |
                         (((tqb + 16) & 31) << 23));

          out.push_back({(float)sc, (float)cvx, i, bin, ch, st.ticks + addTicks, maxV, maxSD});
        }
      }
    }
    totalSteps += stepCountIter;

    for (int tid = 0; tid < nThreads; tid++) {
      if (tBestT[tid] < bestT) {
        bestT = tBestT[tid];
        bestSeq = tBestSeq[tid];
      }
    }
    if (bestT < (1 << 30)) {
      long tt = 0;
      for (auto& z : parseSeq(bestSeq)) tt += z.n;
      printf("GOAL t=%d (%.3fs) paused=%ld (%.1fh) el=%.1fs rate=%.1fM/s out=%s\n",
             bestT, bestT / 30.0, tt, tt / 108000.0, EL(), totalSteps / EL() / 1e6, out.c_str());
      FILE* f = fopen(out.c_str(), "w");
      fprintf(f, "%d %d %s\n", bestT, PRE, bestSeq.c_str());
      fclose(f);
      return 0;
    }

    size_t tot = 0;
    for (auto& v : locals) tot += v.size();
    if (tot == 0) { printf("DEAD at depth %d\n", d); return 1; }
    vector<Cand> all;
    all.reserve(tot);
    for (auto& v : locals) {
      all.insert(all.end(), v.begin(), v.end());
      v.clear();
    }

    int Wmain = (W * 85) / 100;
    size_t m = min(all.size(), (size_t)W * 8);
    partial_sort(all.begin(), all.begin() + m, all.end(),
                 [](const Cand& a, const Cand& b) { return a.sc > b.sc; });

    unordered_map<uint32_t, int> bn;
    bn.reserve(W * 2);
    vector<int> chCnt(cur.size(), 0);
    vector<int> keepIdx;
    keepIdx.reserve(W);
    vector<uint8_t> used(all.size(), 0);
    float lastSc = 1e30f;

    for (size_t i = 0; i < m && (int)keepIdx.size() < Wmain; i++) {
      const Cand& q = all[i];
      if (q.sc == lastSc) continue;
      lastSc = q.sc;
      if (d > 0 && chCnt[q.par] >= cpar) continue;
      if (++bn[q.bin] > per) continue;
      chCnt[q.par]++;
      keepIdx.push_back((int)i);
      used[i] = 1;
    }
    // Elite 15% high-speed preservation (keeps 46+ comVx states alive even if slightly behind in comX!)
    if ((int)keepIdx.size() < W && all.size() > keepIdx.size()) {
      vector<int> byV;
      byV.reserve(m);
      for (size_t i = 0; i < m; i++) if (!used[i]) byV.push_back((int)i);
      int need = W - (int)keepIdx.size();
      size_t topV = min(byV.size(), (size_t)need * 4);
      partial_sort(byV.begin(), byV.begin() + topV, byV.end(),
                   [&](int a, int b) { return all[a].cvx > all[b].cvx; });
      for (size_t j = 0; j < topV && (int)keepIdx.size() < W; j++) {
        int idx = byV[j];
        if (++bn[all[idx].bin] > per + 2) continue;
        keepIdx.push_back(idx);
      }
    }

    int nKeep = (int)keepIdx.size();
    vector<State> nx(nKeep);
    int logBase = (int)lg.size();
    lg.resize(logBase + nKeep);

    #pragma omp parallel for schedule(static)
    for (int i = 0; i < nKeep; i++) {
      const Cand& q = all[keepIdx[i]];
      World w = cur[q.par].w;
      for (int z = 0; z < CH; z++) {
        if (q.ch.n[z] > 0) pauseT(w, q.ch.n[z]);
        w.step(q.ch.a[z]);
      }
      lg[logBase + i] = {cur[q.par].log, q.ch};
      nx[i] = {w, logBase + i, q.ch.a[CH - 1], q.ticks, q.maxV, q.maxStepD};
    }
    cur.swap(nx);

    if (d % 10 == 9 || EL() > tb || cur[0].w.t >= tmax) {
      double bx = -1e9, bvx = 0, bMaxV = 0, bMaxD = 0;
      int bi = 0;
      for (int i = 0; i < (int)cur.size(); i++) {
        double cx, cvx, cy, cvy;
        comStats(cur[i].w, cx, cvx, cy, cvy);
        if (cx > bx) { bx = cx; bvx = cvx; bi = i; }
        if (cur[i].maxV > bMaxV) bMaxV = cur[i].maxV;
        if (cur[i].maxStepD > bMaxD) bMaxD = cur[i].maxStepD;
      }
      const World& w = cur[bi].w;
      bool stop = (EL() > tb || w.t >= tmax);
      printf("%s t=%3d (%.2fs) comX=%6.1f comVx=%5.2f (maxV=%.2f maxD=%.4f) ta=%+.2f y=%+.1f htop-t=%+.1f beam=%zu el=%.1fs %.1fM/s\n",
             stop ? "END" : "   ", w.t, w.t / 30.0, bx, bvx, bMaxV, bMaxD,
             w.b[TORSO].a, w.b[TORSO].c.y, w.b[HTOP].c.x - w.b[TORSO].c.x,
             cur.size(), EL(), totalSteps / max(EL(), 1e-6) / 1e6);
      fflush(stdout);
      if (stop) {
        string seq = buildSeq(cur[bi].log, nullptr, 0);
        FILE* f = fopen(out.c_str(), "w");
        fprintf(f, "-%d %d %s\n", w.t, PRE, seq.c_str());
        fclose(f);
        return 0;
      }
    }
  }
  return 1;
}
