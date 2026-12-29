// Prints every body pose per step (input of tools/render.py). usage: pose run.txt
#include "seq.h"
int main(int c, char** v) {
  initConst();
  int t, p;
  std::string s;
  if (!rd(v[1], t, p, s)) return 1;
  setPre(p);
  World w;
  initWorld(w);
  for (auto q : parseSeq(s)) {
    pauseT(w, q.n);
    w.step(q.a);
    printf("%d", q.a);
    for (int k = 0; k < NB; k++) printf(" %.4f %.4f %.5f", w.b[k].c.x, w.b[k].c.y, w.b[k].a);
    printf(" %d\n", q.n);
  }
}
