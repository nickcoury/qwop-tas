// The 8-lane stepper must be bit-identical to the scalar one.
#include "sim.h"
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <glob.h>
#include <vector>
#include <string>
int main() {
  initConst();
  initBatch();
  glob_t g;
  glob("approaches/beam-search/seeds/running/*.txt", 0, 0, &g);
  long cmp = 0, bad = 0;
  static char b[8][20000];
  for (size_t f = 0; f + 8 <= g.gl_pathc; f += 8) {
    static World A[8], B[8];
    World* P[8];
    for (int l = 0; l < 8; l++) {
      int t, p;
      FILE* q = fopen(g.gl_pathv[f + l], "r");
      if (fscanf(q, "%d %d %19999s", &t, &p, b[l]) != 3) return 1;
      fclose(q);
      setPre(p);
      initWorld(A[l]);
      initWorld(B[l]);
    }
    for (int i = 0; i < 1150; i++) {
      int ac[8];
      for (int l = 0; l < 8; l++) {
        ac[l] = (b[l][i] ? b[l][i] - '0' : 0);
        if (f >= 24 && (i * 7 + l * 13) % 97 < 4) ac[l] = (i + l) % 9;
        P[l] = &B[l];
        if (!A[l].fallen || i % 3)
          A[l].step(ac[l]);
        else
          P[l] = 0;
      }
      step8(P, ac);
      for (int l = 0; l < 8; l++) {
        cmp++;
        for (int k = 0; k < NB; k++)
          if (A[l].b[k].c.x != B[l].b[k].c.x || A[l].b[k].a != B[l].b[k].a || A[l].b[k].v.y != B[l].b[k].v.y ||
              A[l].fallen != B[l].fallen || A[l].landed != B[l].landed || A[l].nc != B[l].nc) {
            if (bad < 5)
              printf("diff file %zu lane %d step %d body %d fell%d x%.2f\n", f, l, i, k, A[l].fallen,
                     A[l].b[TORSO].c.x);
            bad++;
            break;
          }
      }
    }
  }
  printf("compared %ld bad %ld\n", cmp, bad);
  setPre(9);
  static World s, w[8];
  World* P[8];
  initWorld(s);
  for (int i = 0; b[0][i] && i < 700; i++)
    if (i < 300) s.step(b[0][i] - '0');
  long n = 0;
  auto t0 = std::chrono::steady_clock::now();
  for (int r = 0; r < 6000; r++) {
    int ac[8];
    for (int l = 0; l < 8; l++) {
      w[l] = s;
      P[l] = &w[l];
    }
    for (int i = 0; i < 8; i++) {
      for (int l = 0; l < 8; l++) ac[l] = (r + l + i / 4) % 9;
      step8(P, ac);
      n += 8;
    }
  }
  double d = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  printf("batch %.0f/s\n", n / d);
  n = 0;
  t0 = std::chrono::steady_clock::now();
  for (int r = 0; r < 3000; r++) {
    for (int l = 0; l < 8; l++) {
      w[0] = s;
      for (int i = 0; i < 8; i++) {
        w[0].step((r + l + i / 4) % 9);
        n++;
      }
    }
  }
  d = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  printf("scalar %.0f/s\n", n / d);
  return bad ? 1 : 0;
}
