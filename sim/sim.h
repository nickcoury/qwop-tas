// Exact replica of the physics QWOP runs, for searching input sequences offline.
//
// This is an ALTERED, re-implemented derivative of Box2D (contact solver, joints, dynamic tree, island order)
// and is not the original software. Box2D: Copyright (c) 2006-2007 Erin Catto, http://www.gphysics.com
// zlib licence, see licenses/BOX2D.txt. No QWOP source code or assets are included; body sizes, joint limits and the
// starting pose below are values measured from the running game.
#pragma once
#include <cmath>
#include <cstring>
#include <cstdint>
#include <algorithm>
// Variant: 2.1-style contacts, 2.0.1-style force joints, no TOI, head torque that is never cleared.
typedef double R;
struct V {
  R x, y;
};
enum {
  RTHIGH,
  RFOOT,
  RCALF,
  RARM,
  RFORE,
  LFOOT,
  LCALF,
  LARM,
  LTHIGH,
  LFORE,
  HEAD,
  TORSO,
  HTOP,
  HBASE,
  NB,
  STATIC = NB
};
struct Shape {
  R hx, hy, fr;
};
struct BodyC {
  R m, im, I, iI;
};
extern Shape SH[NB + 1];
extern BodyC BC[NB + 1];
struct Body {
  V c, v;
  R a, w;
  R c1x, c1y, oc, os;
  V c0;
  R a0;
  R tq;
  V flo, fhi, tlo, thi;
  bool awake;
  float slp;
};  // cos,sin in c1x,c1y ; fat/tight aabb
struct JointC {
  int a, b;
  V l1, l2;
  R ref, mt;
  bool em;
};
extern JointC JC[12];
struct Joint {
  R lo, hi, sp, fx, fy, fm, fl, lp;
  int st;
  R p11, p12, p22, mm;
};
struct MP {
  V lp;
  R ni, ti;
  int id;
};
struct Contact {
  int8_t a, b;
  int16_t tile;
  bool touching;
  int8_t type, n;
  V ln, lpnt;
  MP p[2];
};  // index NB = track tile
const int MAXC = 44;
struct TN {
  V lo, hi;
  int8_t par, c1, c2;
};
struct World {
  TN tn[35];
  int8_t root, fre;
  Body b[NB];
  Joint j[12];
  Contact c[MAXC];
  int nc;
  int base;
  R inv_dt0;
  int t;
  bool fallen;
  int fallPart;
  bool landed;
  bool jumped;  // left foot has touched down past 98.9 m
  bool early;   // the win came from touching head or arm down after that (needs FINISH_ANY)
  int hips;
  R legx;
  void step(int act);
  void solve();
};
void initWorld(World& w);
// false: only the left foot past 100 m finishes. true: the 98.9 m jump-fall also counts (env QWOP_FINISH=any).
extern bool FINISH_ANY;
void initConst();
void setPre(int n);
void initBatch();
void step8(World** W, const int* act);
