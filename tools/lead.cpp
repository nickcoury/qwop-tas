// Prints distance+speed every 20 steps for many runs, to compare who is ahead. usage: lead run.txt...
#include "seq.h"
int main(int c, char** v) {
  initConst();
  for (int a = 1; a < c; a++) {
    int t, p;
    std::string s;
    if (!rd(v[a], t, p, s)) continue;
    setPre(p);
    World w;
    initWorld(w);
    auto q = parseSeq(s);
    int L = q.size();
    long tk = 0;
    for (int i = 0; i < L && !w.fallen; i++) {
      tk += q[i].n;
      pauseT(w, q[i].n);
      w.step(q[i].a);
      if ((i + 1) % 20 == 0 && i + 1 <= L - 15) {
        double x = 0, vx = 0, m = 0;
        for (int k = 0; k < 12; k++) {
          m += BC[k].m;
          x += BC[k].m * w.b[k].c.x;
          vx += BC[k].m * w.b[k].v.x;
        }
        printf("%d %.2f %ld %s\n", i + 1, (x + .5 * vx) / m / 10, tk, v[a]);
      }
    }
  }
}