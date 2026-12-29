// Replays a run file in the simulator. usage: check run.txt [print every N steps]. Exit code 0 only if it finishes.
#include "seq.h"
int main(int c, char** v) {
  initConst();
  int t, p;
  std::string s;
  if (!rd(v[1], t, p, s)) return 1;
  setPre(p);
  World w;
  initWorld(w);
  auto q = parseSeq(s);
  int ev = c > 2 ? atoi(v[2]) : 50;
  for (size_t i = 0; i < q.size(); i++) {
    pauseT(w, q[i].n);
    w.step(q[i].a);
    if ((i + 1) % ev == 0 || i + 1 == q.size() || w.fallen || w.landed)
      printf("%zu %.17g %.17g tq%.17g nc%d%s%s\n", i + 1, w.b[TORSO].c.x, w.b[TORSO].a, w.b[HEAD].tq, w.nc,
             w.fallen ? " FELL" : "", w.landed ? (w.early ? " LANDED (98.9 m jump-fall)" : " LANDED") : "");
    if (w.fallen || w.landed) break;
  }
  return w.landed && !w.fallen ? 0 : 2;
}
