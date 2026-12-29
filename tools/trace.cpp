// Prints position and contacts for steps a..b. usage: trace run.txt a b
#include "seq.h"
int main(int c, char** v) {
  const char* N[] = {"rT", "rF", "rC", "rA", "rf", "lF", "lC", "lA", "lT", "lf", "head", "torso", "HT", "HB", "t"};
  initConst();
  int t, p;
  std::string s;
  if (!rd(v[1], t, p, s)) return 1;
  setPre(p);
  World w;
  initWorld(w);
  auto q = parseSeq(s);
  int a = atoi(v[2]), b = atoi(v[3]);
  for (int i = 0; i < (int)q.size() && i < b; i++) {
    pauseT(w, q[i].n);
    w.step(q[i].a);
    if (i + 1 >= a) {
      printf("%d | %.17g | %.6f | %.6f | ", i + 1, w.b[TORSO].c.x, w.b[LFOOT].c.x, w.b[RFOOT].c.x);
      for (int k = 0; k < w.nc; k++) {
        Contact& d = w.c[k];
        if (d.a == NB)
          printf("t%d", d.tile);
        else
          printf("%s", N[d.a]);
        printf("%s%d ", N[d.b], d.n);
      }
      puts("");
    }
  }
}
