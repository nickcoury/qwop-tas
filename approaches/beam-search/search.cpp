// Batched beam search. usage: search key=value ... (options are documented in README.md next to this file)
#include "seq.h"
#include <immintrin.h>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <array>
#include <string>
#include <map>
#include <unordered_map>
#include <algorithm>
#include <chrono>
#include <dirent.h>
using namespace std;
struct Rng {
  uint64_t s;
  uint32_t n() {
    s ^= s << 13;
    s ^= s >> 7;
    s ^= s << 17;
    return s >> 32;
  }
  float u() { return n() / 4294967296.0f; }
  int i(int k) { return n() % k; }
};
const int D = 48;
static float TQS = 1;
struct alignas(64) F {
  float v[D];
};
static void feat(const World& w, int mir, F& o) {
  int i = 0;
  float* p = o.v;
  const Body& t = w.b[TORSO];
  p[i++] = t.c.y * .5;
  p[i++] = t.a * 3;
  p[i++] = t.v.x * .12;
  p[i++] = t.v.y * .1;
  p[i++] = t.w * .4;
  p[i++] = TQS * asinhf(w.b[HEAD].tq / 250);
  static const int A[6] = {LTHIGH, LCALF, LFOOT, RTHIGH, RCALF, RFOOT};
  for (int k = 0; k < 6; k++) {
    const Body& b = w.b[A[mir ? (k + 3) % 6 : k]];
    p[i++] = (b.c.x - t.c.x) * .4;
    p[i++] = (b.c.y - t.c.y) * .4;
    p[i++] = (b.v.x - t.v.x) * .05;
    p[i++] = b.v.y * .05;
    p[i++] = b.w * .08;
  }
  p[i++] = (w.b[HEAD].a - t.a) * .8;
  p[i++] = w.b[HEAD].w * .05;
  double la = (w.b[LARM].a - t.a) * .3, ra = (w.b[RARM].a - t.a) * .3;
  p[i++] = mir ? ra : la;
  p[i++] = mir ? la : ra;
  bool cl = 0, cr = 0;
  for (int k = 0; k < w.nc; k++)
    if (w.c[k].touching) {
      if (w.c[k].b == LFOOT) cl = 1;
      if (w.c[k].b == RFOOT) cr = 1;
    }
  p[i++] = (mir ? cr : cl) * .35f;
  p[i++] = (mir ? cl : cr) * .35f;
  p[i++] = 0;
  p[i++] = ((w.j[7].lo > -1.2) != (bool)mir) * .4f;
  // hurdle proximity
  double h = (w.b[HTOP].c.x - t.c.x);
  p[i++] = (h > -15 && h < 45) ? 1.5f * (1 - fabs(h - 15) / 30) : 0;
  while (i < D) p[i++] = 0;
}
struct Lib {
  vector<F> f;
  vector<float> g;
  vector<pair<int, int>> i;
} L, VL;
vector<vector<St>> SQ;
static inline float dist(const F& a, const F& b) {
  __m512 s = _mm512_setzero_ps();
  for (int k = 0; k < D; k += 16) {
    __m512 d = _mm512_sub_ps(_mm512_load_ps(a.v + k), _mm512_load_ps(b.v + k));
    s = _mm512_fmadd_ps(d, d, s);
  }
  return _mm512_reduce_add_ps(s);
}
template <int K>
static void knn(const Lib& l, const F& f, float gw, float* bd, int* bi) {
  for (int k = 0; k < K; k++) {
    bd[k] = 1e9;
    bi[k] = 0;
  }
  int n = l.f.size();
  for (int i = 0; i < n; i++) {
    float d = dist(f, l.f[i]) - gw * l.g[i];
    if (d < bd[K - 1]) {
      int m = K - 1;
      while (m > 0 && bd[m - 1] > d) {
        bd[m] = bd[m - 1];
        bi[m] = bi[m - 1];
        m--;
      }
      bd[m] = d;
      bi[m] = i;
    }
  }
}
static float value(const F& f) {
  float bd[8];
  int bi[8];
  knn<8>(VL, f, 0, bd, bi);
  float a = 0, w = 0;
  for (int k = 0; k < 8; k++) {
    float q = 1 / (bd[k] + .25f);
    a += q * VL.g[bi[k]];
    w += q;
  }
  return a / w - .02f * bd[0];
}
static map<string, string> O;
static double A(const char* k, double d) {
  auto i = O.find(k);
  return i == O.end() ? d : atof(i->second.c_str());
}
static string AS_(const char* k, string d) {
  auto i = O.find(k);
  return i == O.end() ? d : i->second;
}
static void loadLib(const string& dir, double q, int cap, int vcap, int HZ) {
  vector<string> fs;
  if (DIR* d = opendir(dir.c_str())) {
    while (dirent* e = readdir(d))
      if (e->d_name[0] != '.') fs.push_back(dir + "/" + e->d_name);
    closedir(d);
  }
  sort(fs.begin(), fs.end());
  static const int MR[9] = {0, 2, 1, 4, 3, 8, 7, 6, 5};
  struct E {
    float g;
    F f;
    int s, i;
  };
  vector<E> all;
  all.reserve(fs.size() * 2400);
  for (auto& fn : fs) {
    int t, p;
    string s;
    if (!rd(fn, t, p, s)) continue;
    vector<St> a = parseSeq(s), m = a;
    for (auto& z : m) z.a = MR[z.a];
    int si = SQ.size();
    SQ.push_back(a);
    SQ.push_back(m);
    setPre(p);
    static World w;
    initWorld(w);
    vector<float> x;
    vector<F> f0, f1;
    for (size_t i = 0; i < a.size() && !w.fallen; i++) {
      F u, v;
      feat(w, 0, u);
      feat(w, 1, v);
      f0.push_back(u);
      f1.push_back(v);
      if (a[i].n) {
        pauseT(w, a[i].n);
        SQ[si][i].n = SQ[si + 1][i].n = (int)w.b[HEAD].tq;
        if (!SQ[si][i].n) SQ[si][i].n = SQ[si + 1][i].n = 1;
      }
      w.step(a[i].a);
      x.push_back(w.b[TORSO].c.x);
    }
    for (int i = 0; i + HZ < (int)x.size(); i++) {
      float g = (x[i + HZ] - x[i]) / HZ * 3;
      all.push_back({g, f0[i], si, i});
      if (i >= 60) all.push_back({g, f1[i], si + 1, i});
    }
  }
  if (all.empty()) return;
  size_t st = max((size_t)1, all.size() / vcap);
  for (size_t i = st / 2; i < all.size(); i += st) {
    VL.f.push_back(all[i].f);
    VL.g.push_back(all[i].g);
  }
  vector<E*> p, e;
  for (auto& z : all) (z.i < 60 ? e : p).push_back(&z);
  auto by = [](E* a, E* b) { return a->g > b->g; };
  sort(p.begin(), p.end(), by);
  sort(e.begin(), e.end(), by);
  if (e.size() > 800) e.resize(800);
  size_t n = min((size_t)cap, (size_t)(p.size() * q));
  p.resize(n);
  for (auto z : e) p.push_back(z);
  for (auto z : p) {
    L.f.push_back(z->f);
    L.g.push_back(z->g);
    L.i.push_back({z->s, z->i});
  }
}
struct Log {
  int p;
  uint8_t a[12];
  uint8_t o;
  int n;
};
struct Nd {
  World w;
  int log, last;
  long ticks = 0;
};
struct Cand {
  float sc;
  int par;
  uint32_t bin;
  uint8_t a[12];
  uint8_t o;
  int n;
  long ticks;
  F f;
};
static inline void com(const World& w, double& x, double& v) {
  double m = 0;
  x = v = 0;
  for (int i = 0; i <= TORSO; i++) {
    double k = BC[i].m;
    m += k;
    x += k * w.b[i].c.x;
    v += k * w.b[i].v.x;
  }
  x /= m;
  v /= m;
}
int main(int c, char** v) {
  for (int i = 1; i < c; i++) {
    string s = v[i];
    size_t e = s.find('=');
    O[s.substr(0, e)] = s.substr(e + 1);
  }
  int W = A("W", 400), K = A("K", 12), CH = A("CH", 8), per = A("per", 6), cpar = A("cp", 4), HZ = A("hz", 70),
      tmax = A("tmax", 99999), PRE = A("pre", 9), hold = A("hold", 14);
  double vw = A("vw", 2.5), lean = A("lean", .2), a0 = A("a0", -.8), yw = A("yw", 2), tw = A("tw", .05),
         tz = A("tz", 220), pl = A("pl", .8), VB = A("vb", 2.5), tb = A("tb", 400), goal = A("goal", 1000),
         mut = A("mut", .45), gw = A("gw", .6), slack = A("slack", 30), arot = A("arot", 0), bal = A("bal", 0),
         lam = A("lam", 1e-6), tfc = A("tfc", 20), ah = A("ah", 0);
  string out = AS_("out", "/tmp/o.txt");
  Rng r{(uint64_t)A("seed", 1) * 0x9E3779B97F4A7C15ull + 1};
  initConst();
  initBatch();
  if (pl > 0 || VB > 0) loadLib(AS_("lib", "none"), A("q", .15), A("cap", 6000), A("vcap", 6000), HZ);
  if (L.f.empty()) pl = 0;
  if (VL.f.empty()) VB = 0;
  const double dir = goal < 0 ? -1 : 1;
  string ks = AS_("keys", "");  // allowed key states, e.g. 01 = nothing or Q
  auto kmap = [&](array<uint8_t, 12>& z) {
    if (!ks.empty())
      for (auto& a : z)
        if (ks.find(char('0' + a)) == string::npos) a = ks[a % ks.size()] - '0';
  };
  setPre(PRE);
  vector<Log> lg;
  lg.reserve(4000000);
  vector<Nd> cur(1), nx;
  string pre = "0";
  vector<St> PS;
  double pp = A("pp", 0), nmax = A("nmax", 600), tmaxq = A("tqmax", 1e9);
  TQS = A("tqs", 1);
  if (O.count("from")) {
    int t, p;
    string s;
    if (!rd(AS_("from", ""), t, p, s)) return 1;
    PS = parseSeq(s);
    PS.resize(min((int)PS.size(), (int)A("at", 200)));
    PRE = p;
    setPre(p);
  }
  initWorld(cur[0].w);
  if (PS.empty()) PS = parseSeq(pre);
  for (auto z : PS) {
    cur[0].ticks += z.n;
    pauseT(cur[0].w, z.n);
    cur[0].w.step(z.a);
  }
  cur[0].log = -1;
  cur[0].last = PS.back().a;
  if (cur[0].w.fallen) {
    puts("bad start");
    return 1;
  }
  auto T0 = chrono::steady_clock::now();
  auto EL = [&] { return chrono::duration<double>(chrono::steady_clock::now() - T0).count(); };
  auto path = [&](int l) {
    vector<int> z;
    for (; l >= 0; l = lg[l].p) z.push_back(l);
    string s;
    for (auto q : PS) put(s, q);
    for (int i = z.size() - 1; i >= 0; i--)
      for (int k = 0; k < CH; k++) {
        Log& g = lg[z[i]];
        put(s, {g.a[k], k == g.o ? g.n : 0});
      }
    return s;
  };
  vector<vector<Nd>> hist;
  int back = 2, ret = 0;
  vector<Cand> C;
  static World bw[8];
  long steps = 0;
  int fT = 1 << 30;
  string fS;
  double fV = 0;
  struct Job {
    int first;
    array<uint8_t, 12> second;
    uint8_t o;
    int n;
    int tt;
  };
  vector<Job> jobs;
  static const float SCL = 16.7f;
  for (int d = 0;; d++) {
    C.clear();
    jobs.clear();
    for (int i = 0; i < (int)cur.size(); i++) {
      Nd& n = cur[i];
      uint8_t h[130];
      int hn = 0;
      for (int l = n.log; l >= 0 && hn < 100; l = lg[l].p)
        for (int k = CH - 1; k >= 0; k--) h[hn++] = lg[l].a[k];
      int nn[12];
      float nd[12];
      if (pl > 0) {
        F f;
        feat(n.w, 0, f);
        knn<12>(L, f, gw, nd, nn);
      }
      int KK = d == 0 ? K * 30 : K;
      for (int k = 0; k < KK; k++) {
        array<uint8_t, 12> q{};
        float u = r.u();
        int po = 0, pn = 0, ptt = 0;
        if (k == 0)
          for (int z = 0; z < CH; z++) q[z] = n.last;
        else if (u < pl) {
          int e = nn[k <= 5 ? k - 1 : r.i(12)];
          auto& sq = SQ[L.i[e].first];
          int j = L.i[e].second + (r.u() < .35f ? r.i(5) - 2 : 0);
          for (int z = 0; z < CH; z++) {
            int y = j + z;
            q[z] = y >= 0 && y < (int)sq.size() ? sq[y].a : 0;
            if (pp > 0 && y >= 0 && y < (int)sq.size() && sq[y].n) {
              po = z;
              ptt = sq[y].n;
            }
          }
          if (r.u() < mut) {
            int s = r.i(CH), l = 1 + r.i(4), b = r.i(9);
            for (int z = s; z < min(CH, s + l); z++) q[z] = b;
          }
        } else if (u < pl + (1 - pl) * .3f && hn >= 60) {
          int P = CH + r.i(48);
          for (int z = 0; z < CH; z++) q[z] = h[P - 1 - z >= 0 ? P - 1 - z : 0];
        } else {
          int a = n.last, left = r.u() < .5f ? 1 + r.i(CH) : 0;
          for (int z = 0; z < CH; z++) {
            if (left <= 0) {
              a = r.i(9);
              left = 1 + (int)(r.u() * r.u() * hold);
            }
            q[z] = a;
            left--;
          }
        }
        if (r.u() < pp) {
          po = r.i(CH);
          ptt = 0;
          pn = (int)exp(r.u() * log(nmax));
        }
        kmap(q);
        jobs.push_back({i, q, (uint8_t)po, pn, ptt});
      }
    }
    for (size_t j = 0; j < jobs.size(); j += 8) {
      int m = min((size_t)8, jobs.size() - j);
      World* P[8];
      int ac[8];
      for (int l = 0; l < 8; l++) {
        P[l] = 0;
        if (l < m) {
          bw[l] = cur[jobs[j + l].first].w;
          P[l] = &bw[l];
        }
      }
      for (int z = 0; z < CH; z++) {
        bool any = 0;
        for (int l = 0; l < m; l++)
          if (P[l]) {
            auto& J = jobs[j + l];
            ac[l] = J.second[z];
            any = 1;
            if (z == J.o && (J.n || J.tt)) {
              double dd = -4 * (bw[l].b[HEAD].a + .2);
              if (J.tt) {
                double k = (J.tt - bw[l].b[HEAD].tq) / dd;
                J.n = k > .5 && k < nmax * 3 ? (int)(k + .5) : 0;
              }
              if (fabs(bw[l].b[HEAD].tq + dd * J.n) > tmaxq) J.n = 0;
              if (J.n) pauseT(bw[l], J.n);
            }
          }
        if (!any) break;
        step8(P, ac);
        for (int l = 0; l < m; l++)
          if (P[l]) {
            steps++;
            World& w = bw[l];
            if (w.fallen || (dir < 0 && w.landed) || !(fabs(w.b[TORSO].c.x) < 1e5)) {  // going back: winning at 100 m ends the trip
              P[l] = 0;
              continue;
            }
            if (goal == 1000 ? w.landed : dir > 0 ? w.b[TORSO].c.x >= goal : w.b[TORSO].c.x <= goal) {
              if (w.t < fT) {
                fT = w.t;
                fV = w.b[TORSO].v.x / 10;
                fS = path(cur[jobs[j + l].first].log);
                for (int y = 0; y <= z; y++) put(fS, {jobs[j + l].second[y], y == jobs[j + l].o ? jobs[j + l].n : 0});
              }
              P[l] = 0;
            }
          }
      }
      for (int l = 0; l < m; l++)
        if (P[l]) {
          World& w = bw[l];
          C.emplace_back();
          Cand& q = C.back();
          q.par = jobs[j + l].first;
          memcpy(q.a, jobs[j + l].second.data(), 12);
          q.o = jobs[j + l].o;
          q.n = jobs[j + l].n;
          long tk = cur[q.par].ticks + q.n;
          q.ticks = tk;
          double x, vx;
          com(w, x, vx);
          double an = w.b[TORSO].a, ta = w.b[HEAD].tq, y = w.b[TORSO].c.y;
          q.sc = dir * (x + vw * vx) - lean * 10 * max(0.0, fabs(an - a0) - .35) - yw * max(0.0, y) -
                 tw * max(0.0, fabs(ta - tz) - slack) - lam * tk + arot * an + ah * max(0.0, -y);
          if (bal > 0) {
            double my = 0, mvy = 0, mm = 0;
            for (int i = 0; i <= TORSO; i++) {
              mm += BC[i].m;
              my += BC[i].m * w.b[i].c.y;
              mvy += BC[i].m * w.b[i].v.y;
            }
            my /= mm;
            mvy /= mm;
            double h = max(0.0, 2 - my), up = -mvy, tf = (up + sqrt(up * up + 20 * h)) / 10;
            q.sc += bal * dir * vx * min(tf, tfc);
          }
          int f = (int)floor((w.b[LFOOT].c.x - w.b[RFOOT].c.x) / 3.0),
              fy = (int)floor((w.b[LFOOT].c.y - w.b[RFOOT].c.y) / 3.0);
          q.bin = ((f + 32) & 63) | ((fy + 32) & 63) << 6 | (((int)floor(an * 5) + 32) & 63) << 12 |
                  (((int)floor(vx / 6) + 8) & 31) << 18 |
                  (((int)floor(
                        (fabs(ta) < 400 ? ta / 40 : (ta > 0 ? 10 + log2(ta / 400) * 3 : -10 - log2(-ta / 400) * 3))) +
                    16) &
                   31) << 23;
          if (VB > 0) feat(w, 0, q.f);
        }
    }
    if (fT < (1 << 30)) {
      long tt = 0;
      for (auto z : parseSeq(fS)) tt += z.n;
      printf("GOAL t=%d (%.2fs) ticks%ld v%.2f el%.0f %.0fk/s %s\n", fT, fT / 30.0, tt, fV, EL(), steps / EL() / 1000,
             out.c_str());
      FILE* f = fopen(out.c_str(), "w");
      fprintf(f, "%d %d %s\n", fT, PRE, fS.c_str());
      fclose(f);
      return 0;
    }
    if (C.empty()) {
      ret++;
      if (hist.empty() || ret > 60) {
        puts("dead");
        return 1;
      }
      int b = min(back, (int)hist.size() - 1);
      back += 2;
      for (int i = 0; i < b; i++) hist.pop_back();
      cur = hist.back();
      continue;
    }
    auto gt = [](const Cand* a, const Cand* b) { return a->sc > b->sc; };
    vector<Cand*> I;
    for (auto& q : C) I.push_back(&q);
    if (VB > 0) {
      if (I.size() > (size_t)W * 3) {
        nth_element(I.begin(), I.begin() + W * 3, I.end(), gt);
        I.resize(W * 3);
      }
      for (auto q : I) q->sc += VB * SCL * value(q->f);
    }
    size_t m = min(I.size(), (size_t)W * 6);
    partial_sort(I.begin(), I.begin() + m, I.end(), gt);
    unordered_map<uint32_t, int> bn;
    vector<uint8_t> ch(cur.size());
    nx.clear();
    float ls = 1e9;
    vector<Cand*> keep;
    for (size_t i = 0; i < m && (int)keep.size() < W; i++) {
      Cand& q = *I[i];
      if (q.sc == ls) continue;
      ls = q.sc;
      if (d > 0 && ch[q.par] >= cpar) continue;
      if (++bn[q.bin] > per) continue;
      ch[q.par]++;
      keep.push_back(&q);
    }
    nx.resize(keep.size());
    for (size_t j = 0; j < keep.size(); j += 8) {
      int m2 = min((size_t)8, keep.size() - j);
      World* P[8] = {0};
      int ac[8];
      for (int l = 0; l < m2; l++) {
        nx[j + l].w = cur[keep[j + l]->par].w;
        P[l] = &nx[j + l].w;
      }
      for (int z = 0; z < CH; z++) {
        for (int l = 0; l < m2; l++) {
          ac[l] = keep[j + l]->a[z];
          if (z == keep[j + l]->o && keep[j + l]->n) pauseT(nx[j + l].w, keep[j + l]->n);
        }
        step8(P, ac);
      }
      for (int l = 0; l < m2; l++) {
        Log g;
        g.p = cur[keep[j + l]->par].log;
        memcpy(g.a, keep[j + l]->a, 12);
        g.o = keep[j + l]->o;
        g.n = keep[j + l]->n;
        nx[j + l].log = lg.size();
        lg.push_back(g);
        nx[j + l].ticks = keep[j + l]->ticks;
        nx[j + l].last = keep[j + l]->a[CH - 1];
      }
    }
    swap(cur, nx);
    hist.push_back(cur);
    if (hist.size() > 10) hist.erase(hist.begin());
    if (d % 50 == 49 || EL() > tb || cur[0].w.t >= tmax) {
      World& w = cur[0].w;
      double x, vx;
      com(w, x, vx);
      double cy = 0, cv = 0, cm = 0;
      for (int i = 0; i <= TORSO; i++) {
        cm += BC[i].m;
        cy += BC[i].m * w.b[i].c.y;
        cv += BC[i].m * w.b[i].v.y;
      }
      bool e = EL() > tb || w.t >= tmax;
      if (e || A("vbs", 0))
        printf("%s t%d x%.2f v%.2f y%.1f vy%.1f a%.2f tq%.0f n%zu ret%d el%.0f %.0fk/s %s\n", e ? "END" : " ", w.t,
               x / 10, vx / 10, cy / cm, cv / cm, w.b[TORSO].a, w.b[HEAD].tq, cur.size(), ret, EL(),
               steps / EL() / 1000, out.c_str());
      if (e) {
        FILE* f = fopen(out.c_str(), "w");
        fprintf(f, "-%d %d %s\n", w.t, PRE, path(cur[0].log).c_str());
        fclose(f);
        return 0;
      }
    }
  }
}
