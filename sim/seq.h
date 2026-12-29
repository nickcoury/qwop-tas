#pragma once
#include "sim.h"
#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>
// sequence text: digits are key states for one 1/30 s step; (n) = open help for n ticks before the next step
struct St {
  uint8_t a;
  int n;
};
static inline std::vector<St> parseSeq(const std::string& s) {
  std::vector<St> r;
  int n = 0;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '(') {
      n += atoi(s.c_str() + i + 1);
      while (s[i] != ')') i++;
    } else {
      r.push_back({(uint8_t)(s[i] - '0'), n});
      n = 0;
    }
  }
  return r;
}
static inline void pauseT(World& w, long n) {
  double d = -4 * (w.b[HEAD].a + .2), t = w.b[HEAD].tq;
  if (d == 0) return;  // exact repeated addition, jumping within a binade where the rounded increment is constant
  while (n > 0) {
    double t1 = t + d, inc = t1 - t;
    n--;
    if (n < 8 || inc == 0) {
      t = t1;
      if (inc == 0) break;
      continue;
    }
    int e;
    frexp(t1, &e);
    double hi = ldexp(1.0, e), lo = ldexp(1.0, e - 1);
    double at = fabs(t1);
    bool grow = (t1 > 0) == (inc > 0);
    double t2 = t1 + d;
    double u = ldexp(1.0, e - 53);
    double r = fabs(d) / u;
    bool tie = fabs(r - floor(r) - .5) < 1e-9;
    if (!tie && (t2 - t1) == inc) {
      double room = grow ? (hi - at) : (at - lo);
      long k = (long)(room / fabs(inc)) - 2;
      if (k > n) k = n;
      if (k > 4) {
        t = t1 + (double)k * inc;
        n -= k;
        continue;
      }
    }
    t = t1;
  }
  w.b[HEAD].tq = t;
}
static inline void put(std::string& s, St z) {
  if (z.n) s += "(" + std::to_string(z.n) + ")";
  s += char('0' + z.a);
}
static bool rd(const std::string& fn, int& t, int& p, std::string& s) {
  static char b[200000];
  FILE* f = fopen(fn.c_str(), "r");
  if (!f) return false;
  int r = fscanf(f, "%d %d %199999s", &t, &p, b);
  fclose(f);
  if (r != 3) return false;
  s = b;
  return true;
}
