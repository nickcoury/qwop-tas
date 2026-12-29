'use strict';

const fs = require('fs');
const path = require('path');
const vm = require('vm');

let cachedEngine = null;

function loadBox2DFromGame(qwopJsPath) {
  if (cachedEngine) return cachedEngine;
  const fullPath = qwopJsPath || path.resolve(__dirname, process.env.QWOP_JS_PATH || '../../work/game/QWOP.min.js');
  const code = fs.readFileSync(fullPath, 'utf8');
  const inner = code
    .replace(/^\s*!function\(\)\{/, '')
    .replace(/,u\.main\(\)\s*\}\(\);\s*$/, '; return { HX: i, L: l };');
  const factory = vm.runInThisContext('(function(window, document, navigator){' + inner + '})');
  const fakeWin = {
    document: {},
    navigator: { userAgent: '' },
    location: { host: 'localhost' },
    addEventListener: () => {},
  };
  cachedEngine = factory(fakeWin, { addEventListener: () => {} }, { userAgent: '' });
  return cachedEngine;
}

// Action encoding: 0..8
// thigh = action % 3: 0=none, 1=Q, 2=W
// knee  = (action / 3) | 0: 0=none, 1=O, 2=P
const ACTION_KEYS = [
  { Q: false, W: false, O: false, P: false, name: '----' }, // 0
  { Q: true,  W: false, O: false, P: false, name: 'Q---' }, // 1
  { Q: false, W: true,  O: false, P: false, name: '-W--' }, // 2
  { Q: false, W: false, O: true,  P: false, name: '--O-' }, // 3
  { Q: true,  W: false, O: true,  P: false, name: 'Q-O-' }, // 4
  { Q: false, W: true,  O: true,  P: false, name: '-WO-' }, // 5
  { Q: false, W: false, O: false, P: true,  name: '---P' }, // 6
  { Q: true,  W: false, O: false, P: true,  name: 'Q--P' }, // 7
  { Q: false, W: true,  O: false, P: true,  name: '-W-P' }, // 8
];

class QwopEnv {
  constructor(qwopJsPath) {
    const { HX, L } = loadBox2DFromGame(qwopJsPath);
    this.HX = HX;
    this.L = L;
    this.B2Vec2 = HX['box2D.common.math.B2Vec2'];
    this.B2World = HX['box2D.dynamics.B2World'];
    this.B2BodyDef = HX['box2D.dynamics.B2BodyDef'];
    this.B2PolygonShape = HX['box2D.collision.shapes.B2PolygonShape'];
    this.B2FixtureDef = HX['box2D.dynamics.B2FixtureDef'];
    this.B2RevoluteJointDef = HX['box2D.dynamics.joints.B2RevoluteJointDef'];
    this.B2ContactListener = HX['box2D.dynamics.B2ContactListener'];
    this.B2WorldManifold = HX['box2D.collision.B2WorldManifold'];
    const MT = HX['box2D.collision.B2ManifoldType'];
    this._manifoldTypes = [MT.CIRCLES, MT.FACE_A, MT.FACE_B];

    this.world_camera_offset = -14;
    this.reset(true);
  }

  _createBoxBody(opts) {
    const { B2BodyDef, B2PolygonShape, B2FixtureDef, L } = this;
    const ws = L.worldScale; // 20
    const bd = new B2BodyDef();
    bd.type = opts.type !== undefined ? opts.type : 2;
    bd.position.set((opts.px || 0) / ws, (opts.py || 0) / ws);
    const shape = new B2PolygonShape();
    shape.setAsBox(0.5 * opts.w / ws, 0.5 * opts.h / ws);
    const fd = new B2FixtureDef();
    fd.shape = shape;
    fd.density = opts.density !== undefined ? opts.density : 1;
    fd.friction = opts.friction !== undefined ? opts.friction : 0.2;
    fd.restitution = opts.restitution !== undefined ? opts.restitution : 0;
    fd.filter.categoryBits = opts.categoryBits;
    fd.filter.maskBits = opts.maskBits;
    const body = this.m_world.createBody(bd);
    body.createFixture(fd);
    body.setBullet(opts.isBullet || false);
    body.setAwake(opts.isAwake !== undefined ? opts.isAwake : true);
    if (opts.userData !== undefined) body.setUserData(opts.userData);
    return body;
  }

  _beginContact(contact) {
    const bodyB = contact.getFixtureB().getBody();
    const bodyA = contact.getFixtureA().getBody();
    const udB = bodyB.getUserData();
    const udA = bodyA.getUserData();
    const wm = new this.B2WorldManifold();
    let maxX = -1e5;
    contact.getWorldManifold(wm);
    const pts = wm.m_points;
    for (let u = 0; u < pts.length; u++) {
      if (pts[u].x > maxX) maxX = pts[u].x;
    }
    const ws = this.L.worldScale;
    const sandPitAt = this.L.sandPitAt;

    if (udB === 'leftFoot' || udA === 'rightFoot') {
      if (udA === 'track' && !this.gameOver && !this.fallen) {
        if (!this.jumped && maxX * ws > sandPitAt - 220) {
          this.jumped = true;
        }
        if (this.jumped && !this.jumpLanded) {
          if (maxX * ws > sandPitAt) {
            this.jumpLanded = true;
          }
          this.score = Math.round(maxX) / 10;
        }
      }
    } else if (
      (udB === 'rightForearm' || udB === 'leftForearm' || udB === 'rightArm' || udB === 'leftArm' || udB === 'head') &&
      udA === 'track' && !this.fallen
    ) {
      this.fallen = true;
      if (this.jumped && !this.jumpLanded) {
        this.jumpLanded = true;
      }
      this.score = Math.round(maxX) / 10;
    }
  }

  // Matches pressing R (reset) in QWOP, OR fresh start after firstClick.
  // If afterReset=true: reproduces Main.reset() (which does 1 update(1/30) at the end with no keys held).
  // If afterReset=false: reproduces fresh start immediately upon firstClick with 0 prior head torque.
  reset(afterReset = false) {
    const { B2Vec2, B2World, B2RevoluteJointDef, B2ContactListener, L } = this;
    const ws = L.worldScale;

    this.gameOver = false;
    this.gameEnded = false;
    this.jumped = false;
    this.jumpLanded = false;
    this.fallen = false;
    this.pause = false;
    this.score = 0;
    this.scoreTime = 0;
    this.ticks = 0;

    this.m_world = new B2World(new B2Vec2(0, L.gravity), true);
    const self = this;
    const listener = new B2ContactListener();
    listener.beginContact = function (c) { self._beginContact(c); };
    listener.endContact = function () {};
    this.m_world.setContactListener(listener);

    // Camera initial pos
    this.camX = afterReset ? this.world_camera_offset * ws : -10 * ws;
    this.camY = -200;

    // Floor segments (seg0, seg1, seg2): underground.png height=64, screenWidth=640
    this.floorBodies = [];
    for (let c = 0; c < 3; c++) {
      const b = this._createBoxBody({
        w: L.screenWidth, h: 64,
        type: 0, friction: 0.2, density: 30, restitution: 0,
        categoryBits: 1, maskBits: 65535, userData: 'track',
      });
      b.setPosition(new B2Vec2(c * L.screenWidth / ws, 10.74275));
      b.setAngle(0);
      this.floorBodies.push(b);
    }

    // Starting block: UISprites frame[0] Block_gfx0000 w=251, h=299
    this.blockBody = this._createBoxBody({
      w: 251, h: 299,
      type: 0, friction: 0.2, density: L.densityFactor, restitution: 0,
      categoryBits: 1, maskBits: 65535,
    });
    this.blockBody.setPosition(new B2Vec2(-39.996249999999996, 2.10625));
    this.blockBody.setAngle(0);

    this._createHurdleAndPlayer();

    if (afterReset) {
      // Exact parity with Main.prototype.reset() on 'R' press:
      // destroys all 12 joints + 14 dynamic bodies inside the SAME m_world (preserving floor & block in B2DynamicTree!)
      // and recreates them in exact create_player() order, then calls update(1/30) once!
      for (const j of [
        this.neck, this.leftShoulder, this.leftElbow, this.leftHip, this.leftKnee, this.leftAnkle,
        this.rightShoulder, this.rightElbow, this.rightHip, this.rightKnee, this.rightAnkle, this.hurdleJoint,
      ]) {
        this.m_world.destroyJoint(j);
      }
      for (const b of [
        this.hurdleBase, this.hurdleTop, this.torso, this.head, this.leftArm, this.leftForearm,
        this.leftThigh, this.leftCalf, this.leftFoot, this.rightArm, this.rightForearm,
        this.rightThigh, this.rightCalf, this.rightFoot,
      ]) {
        this.m_world.destroyBody(b);
      }
      this._createHurdleAndPlayer();
      this.camX = this.world_camera_offset * ws;
      this.step(0);
    }
  }

  _createHurdleAndPlayer() {
    const { B2Vec2, B2RevoluteJointDef, L } = this;
    const ws = L.worldScale;

    // Create hurdle (matches create_hurdle called at start of create_player)
    this.hurdleBase = this._createBoxBody({
      px: L.hurdleAt, py: 175.5, w: 67, h: 12,
      type: 2, friction: 0.2, density: L.densityFactor, restitution: 0,
      categoryBits: 4, maskBits: 65529, isAwake: false, userData: 'hurdleBase',
    });
    this.hurdleTop = this._createBoxBody({
      px: L.hurdleAt + 17.3, py: 101.15, w: 21.5, h: 146,
      type: 2, friction: 0.2, density: L.densityFactor, restitution: 0,
      categoryBits: 4, maskBits: 65531, isAwake: false, userData: 'hurdleTop',
    });
    const hjd = new B2RevoluteJointDef();
    hjd.bodyA = this.hurdleTop;
    hjd.bodyB = this.hurdleBase;
    hjd.localAnchorA.set(3.6 / ws, 74.6 / ws);
    hjd.localAnchorB.set(20.9 / ws, 0.25 / ws);
    hjd.enableLimit = true;
    this.hurdleJoint = this.m_world.createJoint(hjd);

    // Player bodies in exact creation order with exact playercolor.json dimensions
    const mkPart = (w, h, x, y, a, userData, friction = 0.2, density = L.densityFactor) => {
      const b = this._createBoxBody({
        w, h, type: 2, friction, density, restitution: 0,
        categoryBits: 2, maskBits: 65533, userData,
      });
      b.setPosition(new B2Vec2(x, y));
      b.setAngle(a);
      return b;
    };

    this.torso        = mkPart(131, 57,  2.5111726226000157,  -1.8709517533957938, -1.2514497119301329, 'torso');
    this.head         = mkPart( 43, 53,  3.888130278719558,   -5.621802929095265,   0.06448415835225099, 'head');
    this.leftForearm  = mkPart( 70, 22,  5.830008603424893,   -2.8733539631159584, -1.2049772618421237, 'leftForearm');
    this.leftThigh    = mkPart(101, 40,  2.5648987628203876,   1.648090668682522,  -2.0177234426823394, 'leftThigh');
    this.leftArm      = mkPart( 74, 25,  4.417861014480877,   -2.806563606410589,   0.9040095895272826, 'leftArm');
    this.leftCalf     = mkPart(100, 30,  3.12585731974087,     5.525511655361298,  -1.5903971528225265, 'leftCalf');
    this.leftFoot     = mkPart( 54, 27,  3.926921842806667,    8.08884032049622,    0.12027524643408766, 'leftFoot', 1.5, 3 * L.densityFactor);
    this.rightForearm = mkPart( 89, 27,  0.4078206420797428,  -1.0599953233084172, -1.7553358283857299, 'rightForearm');
    this.rightArm     = mkPart( 78, 30,  1.1812303663272852,  -3.5000256518601014, -0.5222217404634386, 'rightArm');
    this.rightCalf    = mkPart(100, 30, -0.07253905736790486,  5.347881871063159,  -0.7588859967104447, 'rightCalf');
    this.rightFoot    = mkPart( 54, 29, -1.1254742643908706,   7.567193169625567,   0.5897605418219602, 'rightFoot', 1.5, 3 * L.densityFactor);
    this.rightThigh   = mkPart(106, 40,  1.6120186135678773,   2.0615320561881516,  1.4849422964528027, 'rightThigh');

    const mkJoint = (bodyA, bodyB, ax, ay, bx, by, lower, upper, enableMotor, maxTorque, refAngle) => {
      const jd = new B2RevoluteJointDef();
      jd.bodyA = bodyA;
      jd.bodyB = bodyB;
      jd.localAnchorA = bodyA.getLocalPoint(new B2Vec2(ax, ay));
      jd.localAnchorB = bodyB.getLocalPoint(new B2Vec2(bx, by));
      jd.enableLimit = true;
      jd.lowerAngle = lower;
      jd.upperAngle = upper;
      jd.enableMotor = enableMotor;
      jd.maxMotorTorque = maxTorque;
      jd.referenceAngle = refAngle;
      return this.m_world.createJoint(jd);
    };

    const tf = L.torqueFactor;
    this.neck          = mkJoint(this.head, this.torso, 3.5885141908253755, -4.526224223627244, 3.588733341630704, -4.526434658500262, -0.5, 0, false, 0, -1.308996406363529);
    this.rightShoulder = mkJoint(this.rightArm, this.torso, 2.228476821818547, -4.086468732185028, 2.228929993886102, -4.08707555939957, -0.5, 1.5, true, 1e3 * tf, -0.7853907065463961);
    this.leftShoulder  = mkJoint(this.leftArm, this.torso, 3.6241979856895377, -3.5334881618011442, 3.6241778782207157, -3.533950434531982, -2, 0, true, 1e3 * tf, -2.09438311816829);
    this.leftHip       = mkJoint(this.leftThigh, this.torso, 2.0030339754142847, 0.23737160622781284, 2.003367181376716, 0.23802590387419476, -1.5, 0.5, true, 6e3 * tf, 0.7258477508944043);
    this.rightHip      = mkJoint(this.rightThigh, this.torso, 1.2475900729227194, -0.011046642863645761, 1.2470052823973599, -0.011635347168778898, -1.3, 0.7, true, 6e3 * tf, -2.719359381718199);
    this.leftElbow     = mkJoint(this.leftForearm, this.leftArm, 5.525375332758792, -1.63856204930891, 5.52537532948459, -1.6385620366077662, -0.1, 0.5, false, 0, 2.09438311816829);
    this.rightElbow    = mkJoint(this.rightForearm, this.rightArm, -0.006090859076100963, -2.8004758838752157, -0.0060908611708438976, -2.8004758929205846, -0.1, 0.5, false, 0, 1.2968199012274688);
    this.leftKnee      = mkJoint(this.leftCalf, this.leftThigh, 3.384323411985692, 3.5168931240916876, 3.3844684376952108, 3.5174122997898016, -1.6, 0, true, 3e3 * tf, -0.3953113764119829);
    this.rightKnee     = mkJoint(this.rightCalf, this.rightThigh, 1.4982369235492752, 4.175600306005656, 1.4982043532615996, 4.17493520671361, -1.3, 0.3, true, 3e3 * tf, 2.2893406247158676);
    this.leftAnkle     = mkJoint(this.leftFoot, this.leftCalf, 3.312322507818897, 7.947704853895541, 3.3123224825088817, 7.947704836256229, -0.5, 0.5, false, 2e3 * tf, -1.7244327585010226);
    this.rightAnkle    = mkJoint(this.rightFoot, this.rightCalf, -1.6562855402197227, 6.961551452557676, -1.655726670462596, 6.961493826969391, -0.5, 0.5, false, 2e3 * tf, -1.5708045825942758);

    this.rightHip.setMotorSpeed(0); this.rightHip.enableLimit(true); this.rightHip.enableMotor(true);
    this.leftHip.setMotorSpeed(0); this.leftHip.enableLimit(true); this.leftHip.enableMotor(true);
    this.rightKnee.setMotorSpeed(0); this.rightKnee.enableLimit(true); this.rightKnee.enableMotor(true);
    this.leftKnee.setMotorSpeed(0); this.leftKnee.enableLimit(true); this.leftKnee.enableMotor(true);
    this.rightShoulder.setMotorSpeed(0); this.rightShoulder.enableLimit(true); this.rightShoulder.enableMotor(true);
    this.leftShoulder.setMotorSpeed(0); this.leftShoulder.enableLimit(true); this.leftShoulder.enableMotor(true);

    this.allBodies = [
      ...this.floorBodies, this.blockBody, this.hurdleBase, this.hurdleTop,
      this.torso, this.head, this.leftForearm, this.leftThigh, this.leftArm,
      this.leftCalf, this.leftFoot, this.rightForearm, this.rightArm,
      this.rightCalf, this.rightFoot, this.rightThigh,
    ];
    this.allJoints = [
      this.hurdleJoint, this.neck, this.rightShoulder, this.leftShoulder,
      this.leftHip, this.rightHip, this.leftElbow, this.rightElbow,
      this.leftKnee, this.rightKnee, this.leftAnkle, this.rightAnkle,
    ];
  }

  step(action) {
    const dt = 0.03333333333333333;
    const keys = ACTION_KEYS[action];
    const L = this.L;

    if (!this.pause && !this.gameEnded) {
      this.scoreTime += dt;
    }

    // Update floor positions based on current world_camera x
    for (let i = 0; i < 3; i++) {
      const b = this.floorBodies[i];
      const r = (Math.floor(this.camX / L.screenWidth) + i) * L.screenWidth / L.worldScale;
      if (r !== b.getPosition().x) {
        b.setPosition(new this.B2Vec2(r, b.getPosition().y));
      }
    }

    // Head torque
    if (!this.fallen) {
      this.head.applyTorque(-4 * (this.head.getAngle() + 0.2));
    }

    // Motors & hip limits
    if (keys.Q) {
      this.rightHip.setMotorSpeed(2.5);
      this.leftHip.setMotorSpeed(-2.5);
      this.rightShoulder.setMotorSpeed(-2);
      this.rightElbow.setMotorSpeed(-10);
      this.leftShoulder.setMotorSpeed(2);
      this.leftElbow.setMotorSpeed(-10);
    } else if (keys.W) {
      this.rightHip.setMotorSpeed(-2.5);
      this.leftHip.setMotorSpeed(2.5);
      this.rightShoulder.setMotorSpeed(2);
      this.rightElbow.setMotorSpeed(10);
      this.leftShoulder.setMotorSpeed(-2);
      this.leftElbow.setMotorSpeed(10);
    } else {
      this.rightHip.setMotorSpeed(0);
      this.leftHip.setMotorSpeed(0);
      this.leftShoulder.setMotorSpeed(0);
      this.rightShoulder.setMotorSpeed(0);
    }

    if (keys.O) {
      this.rightKnee.setMotorSpeed(2.5);
      this.leftKnee.setMotorSpeed(-2.5);
      this.leftHip.setLimits(-1, 1);
      this.rightHip.setLimits(-1.3, 0.7);
    } else if (keys.P) {
      this.rightKnee.setMotorSpeed(-2.5);
      this.leftKnee.setMotorSpeed(2.5);
      this.leftHip.setLimits(-1.5, 0.5);
      this.rightHip.setLimits(-0.8, 1.2);
    } else {
      this.rightKnee.setMotorSpeed(0);
      this.leftKnee.setMotorSpeed(0);
    }

    // Physics step
    if (!this.pause) {
      this.m_world.step(0.04, 5, 5);
    }

    // Camera & score update
    const tc = this.torso.getWorldCenter();
    if (tc.y < -5) {
      this.camY = tc.y * L.worldScale - 210;
    } else if (!this.fallen) {
      this.camX = (tc.x + this.world_camera_offset) * L.worldScale;
    }
    if (!this.jumpLanded) {
      this.score = Math.round(tc.x) / 10;
    }

    // End game check
    if (this.jumpLanded && !this.gameEnded) {
      this.pause = true;
      this._endGame();
    } else if (!this.jumpLanded && !this.gameEnded && this.fallen) {
      this._endGame();
    }

    this.ticks++;
  }

  _endGame() {
    this.rightHip.setMotorSpeed(0); this.rightHip.enableMotor(false);
    this.leftHip.setMotorSpeed(0); this.leftHip.enableMotor(false);
    this.rightKnee.enableLimit(false); this.rightKnee.enableMotor(false);
    this.leftKnee.enableLimit(false); this.leftKnee.enableMotor(false);
    this.rightShoulder.enableLimit(false); this.rightShoulder.enableMotor(false);
    this.leftShoulder.enableLimit(false); this.leftShoulder.enableMotor(false);
    this.gameEnded = true;
  }

  getObs() {
    const t = this.torso;
    const tc = t.getWorldCenter();
    const tv = t.getLinearVelocity();
    return {
      x: tc.x,
      y: tc.y,
      vx: tv.x,
      vy: tv.y,
      angle: t.getAngle(),
      omega: t.m_angularVelocity,
      headY: this.head.getWorldCenter().y,
      leftFootX: this.leftFoot.getWorldCenter().x,
      leftFootY: this.leftFoot.getWorldCenter().y,
      rightFootX: this.rightFoot.getWorldCenter().x,
      rightFootY: this.rightFoot.getWorldCenter().y,
      score: this.score,
      ticks: this.ticks,
      fallen: this.fallen,
      jumped: this.jumped,
      jumpLanded: this.jumpLanded,
      gameEnded: this.gameEnded,
    };
  }

  // Fast savestate capturing all bodies, joints, world scalars, and active contact warm-start impulses
  saveState() {
    const bodies = this.allBodies;
    const bData = new Float64Array(bodies.length * 19);
    const bFlags = new Int32Array(bodies.length);
    const bAabb = new Float64Array(bodies.length * 4);
    for (let i = 0; i < bodies.length; i++) {
      const b = bodies[i];
      const o = i * 19;
      bData[o]     = b.m_xf.position.x;
      bData[o + 1] = b.m_xf.position.y;
      bData[o + 2] = b.m_xf.R.col1.x;
      bData[o + 3] = b.m_xf.R.col1.y;
      bData[o + 4] = b.m_xf.R.col2.x;
      bData[o + 5] = b.m_xf.R.col2.y;
      bData[o + 6] = b.m_sweep.c0.x;
      bData[o + 7] = b.m_sweep.c0.y;
      bData[o + 8] = b.m_sweep.c.x;
      bData[o + 9] = b.m_sweep.c.y;
      bData[o + 10] = b.m_sweep.a0;
      bData[o + 11] = b.m_sweep.a;
      bData[o + 12] = b.m_linearVelocity.x;
      bData[o + 13] = b.m_linearVelocity.y;
      bData[o + 14] = b.m_angularVelocity;
      bData[o + 15] = b.m_sleepTime;
      bData[o + 16] = b.m_force.x;
      bData[o + 17] = b.m_force.y;
      bData[o + 18] = b.m_torque;
      bFlags[i] = b.m_flags;
      const proxy = b.m_fixtureList && b.m_fixtureList.m_proxy;
      if (proxy && proxy.aabb) {
        const ao = i * 4;
        bAabb[ao]     = proxy.aabb.lowerBound.x;
        bAabb[ao + 1] = proxy.aabb.lowerBound.y;
        bAabb[ao + 2] = proxy.aabb.upperBound.x;
        bAabb[ao + 3] = proxy.aabb.upperBound.y;
      }
    }

    const joints = this.allJoints;
    const jData = new Float64Array(joints.length * 9);
    const jInt = new Int32Array(joints.length * 3);
    for (let i = 0; i < joints.length; i++) {
      const j = joints[i];
      const o = i * 9;
      jData[o]     = j.m_pivotForce.x;
      jData[o + 1] = j.m_pivotForce.y;
      jData[o + 2] = j.m_motorForce;
      jData[o + 3] = j.m_limitForce;
      jData[o + 4] = j.m_limitPositionImpulse;
      jData[o + 5] = j.m_lowerAngle;
      jData[o + 6] = j.m_upperAngle;
      jData[o + 7] = j.m_motorSpeed;
      jData[o + 8] = j.m_maxMotorTorque;
      const io = i * 3;
      jInt[io]     = j.m_limitState;
      jInt[io + 1] = j.m_enableLimit ? 1 : 0;
      jInt[io + 2] = j.m_enableMotor ? 1 : 0;
    }

    // Save contact warm-start impulses in exact linked-list order
    const contacts = [];
    for (let c = this.m_world.m_contactList; c != null; c = c.m_next) {
      const m = c.m_manifold;
      const pts = [];
      for (let k = 0; k < m.m_pointCount; k++) {
        const mp = m.m_points[k];
        const f = mp.m_id.features;
        pts.push(
          mp.m_normalImpulse, mp.m_tangentImpulse,
          mp.m_id._key, f._referenceEdge, f._incidentEdge, f._incidentVertex, f._flip,
          mp.m_localPoint.x, mp.m_localPoint.y
        );
      }
      contacts.push({
        a: this.allBodies.indexOf(c.m_fixtureA.m_body),
        b: this.allBodies.indexOf(c.m_fixtureB.m_body),
        flags: c.m_flags,
        type: m.m_type ? m.m_type[1] : -1,
        pc: m.m_pointCount,
        lpx: m.m_localPoint.x,
        lpy: m.m_localPoint.y,
        lpnx: m.m_localPlaneNormal.x,
        lpny: m.m_localPlaneNormal.y,
        pts,
      });
    }

    // Save exact broadphase B2DynamicTree topology + moveBuffer (37 nodes max => 100% bit-exact query order!)
    const bp = this.m_world.m_contactManager.m_broadPhase;
    const tree = bp.m_tree;
    const treeNodes = [];
    const serializeNode = (node) => {
      if (!node) return -1;
      const idx = treeNodes.length;
      const bodyIdx = (node.userData && node.userData.m_body) ? this.allBodies.indexOf(node.userData.m_body) : -1;
      const rec = {
        b: bodyIdx,
        id: node.id,
        lx: node.aabb.lowerBound.x, ly: node.aabb.lowerBound.y,
        ux: node.aabb.upperBound.x, uy: node.aabb.upperBound.y,
        c1: -1, c2: -1,
      };
      treeNodes.push(rec);
      rec.c1 = serializeNode(node.child1);
      rec.c2 = serializeNode(node.child2);
      return idx;
    };
    serializeNode(tree.m_root);

    const mb = bp.m_moveBuffer;
    const moveBuf = [];
    for (let i = 0; i < mb.length; i++) {
      const fix = mb[i].userData;
      if (fix && fix.m_body) moveBuf.push(this.allBodies.indexOf(fix.m_body));
    }

    return {
      bData, bFlags, bAabb, jData, jInt, contacts, moveBuf,
      treeNodes, treePath: tree.m_path, treeIns: tree.m_insertionCount,
      camX: this.camX, camY: this.camY,
      score: this.score, scoreTime: this.scoreTime, ticks: this.ticks,
      gameOver: this.gameOver, gameEnded: this.gameEnded,
      jumped: this.jumped, jumpLanded: this.jumpLanded,
      fallen: this.fallen, pause: this.pause,
    };
  }

  loadState(st) {
    const bodies = this.allBodies;
    const bData = st.bData;
    const bFlags = st.bFlags;
    for (let i = 0; i < bodies.length; i++) {
      const b = bodies[i];
      const o = i * 19;
      b.m_xf.position.x = bData[o];
      b.m_xf.position.y = bData[o + 1];
      b.m_xf.R.col1.x   = bData[o + 2];
      b.m_xf.R.col1.y   = bData[o + 3];
      b.m_xf.R.col2.x   = bData[o + 4];
      b.m_xf.R.col2.y   = bData[o + 5];
      b.m_sweep.c0.x    = bData[o + 6];
      b.m_sweep.c0.y    = bData[o + 7];
      b.m_sweep.c.x     = bData[o + 8];
      b.m_sweep.c.y     = bData[o + 9];
      b.m_sweep.a0      = bData[o + 10];
      b.m_sweep.a       = bData[o + 11];
      b.m_linearVelocity.x = bData[o + 12];
      b.m_linearVelocity.y = bData[o + 13];
      b.m_angularVelocity  = bData[o + 14];
      b.m_sleepTime     = bData[o + 15];
      b.m_force.x       = bData[o + 16];
      b.m_force.y       = bData[o + 17];
      b.m_torque        = bData[o + 18];
      b.m_flags         = bFlags[i];
      const f = b.m_fixtureList;
      if (f) f.m_shape.computeAABB(f.m_aabb, b.m_xf);
    }

    const joints = this.allJoints;
    const jData = st.jData;
    const jInt = st.jInt;
    for (let i = 0; i < joints.length; i++) {
      const j = joints[i];
      const o = i * 9;
      j.m_pivotForce.x         = jData[o];
      j.m_pivotForce.y         = jData[o + 1];
      j.m_motorForce           = jData[o + 2];
      j.m_limitForce           = jData[o + 3];
      j.m_limitPositionImpulse = jData[o + 4];
      j.m_lowerAngle           = jData[o + 5];
      j.m_upperAngle           = jData[o + 6];
      j.m_motorSpeed           = jData[o + 7];
      j.m_maxMotorTorque       = jData[o + 8];
      const io = i * 3;
      j.m_limitState  = jInt[io];
      j.m_enableLimit = jInt[io + 1] === 1;
      j.m_enableMotor = jInt[io + 2] === 1;
    }

    // Destroy existing contacts before restoring exact body flags + exact broadphase tree
    const cm = this.m_world.m_contactManager;
    let c = this.m_world.m_contactList;
    while (c != null) {
      const next = c.m_next;
      cm.destroy(c);
      c = next;
    }

    // Re-apply exact saved body flags AFTER cm.destroy (destroy wakes sleeping bodies!)
    for (let i = 0; i < bodies.length; i++) bodies[i].m_flags = bFlags[i];

    // Restore exact B2DynamicTree topology & AABBs
    const bp = cm.m_broadPhase;
    const tree = bp.m_tree;
    if (st.treeNodes && st.treeNodes.length > 0) {
      tree.m_freeList = null;
      const nodes = new Array(st.treeNodes.length);
      for (let i = 0; i < st.treeNodes.length; i++) {
        const rec = st.treeNodes[i];
        let node;
        if (rec.b >= 0) {
          node = bodies[rec.b].m_fixtureList.m_proxy;
        } else {
          node = tree.allocateNode();
          node.userData = null;
        }
        node.id = rec.id;
        node.aabb.lowerBound.x = rec.lx;
        node.aabb.lowerBound.y = rec.ly;
        node.aabb.upperBound.x = rec.ux;
        node.aabb.upperBound.y = rec.uy;
        node.parent = null;
        node.child1 = null;
        node.child2 = null;
        nodes[i] = node;
      }
      for (let i = 0; i < st.treeNodes.length; i++) {
        const rec = st.treeNodes[i];
        const node = nodes[i];
        if (rec.c1 >= 0) { node.child1 = nodes[rec.c1]; nodes[rec.c1].parent = node; }
        if (rec.c2 >= 0) { node.child2 = nodes[rec.c2]; nodes[rec.c2].parent = node; }
      }
      tree.m_root = nodes[0];
      tree.m_path = st.treePath;
      tree.m_insertionCount = st.treeIns;
    }

    // Restore exact broadphase moveBuffer
    const mb = bp.m_moveBuffer;
    mb.length = 0;
    if (st.moveBuf) {
      for (let i = 0; i < st.moveBuf.length; i++) {
        const f = bodies[st.moveBuf[i]].m_fixtureList;
        if (f && f.m_proxy) mb.push(f.m_proxy);
      }
    }
    for (let idx = st.contacts.length - 1; idx >= 0; idx--) {
      const sc = st.contacts[idx];
      const fixA = bodies[sc.a].m_fixtureList;
      const fixB = bodies[sc.b].m_fixtureList;
      cm.addPair(fixA, fixB);
      const nc = this.m_world.m_contactList;
      if (nc) {
        nc.m_flags = sc.flags;
        const m = nc.m_manifold;
        m.m_type = sc.type >= 0 ? this._manifoldTypes[sc.type] : null;
        m.m_pointCount = sc.pc;
        m.m_localPoint.x = sc.lpx;
        m.m_localPoint.y = sc.lpy;
        m.m_localPlaneNormal.x = sc.lpnx;
        m.m_localPlaneNormal.y = sc.lpny;
        for (let k = 0; k < sc.pc; k++) {
          const mp = m.m_points[k];
          const off = k * 9;
          mp.m_normalImpulse = sc.pts[off];
          mp.m_tangentImpulse = sc.pts[off + 1];
          mp.m_id._key = sc.pts[off + 2];
          mp.m_id.features._referenceEdge = sc.pts[off + 3];
          mp.m_id.features._incidentEdge = sc.pts[off + 4];
          mp.m_id.features._incidentVertex = sc.pts[off + 5];
          mp.m_id.features._flip = sc.pts[off + 6];
          mp.m_localPoint.x = sc.pts[off + 7];
          mp.m_localPoint.y = sc.pts[off + 8];
        }
      }
    }

    this.camX = st.camX; this.camY = st.camY;
    this.score = st.score; this.scoreTime = st.scoreTime; this.ticks = st.ticks;
    this.gameOver = st.gameOver; this.gameEnded = st.gameEnded;
    this.jumped = st.jumped; this.jumpLanded = st.jumpLanded;
    this.fallen = st.fallen; this.pause = st.pause;
  }
}

module.exports = { QwopEnv, ACTION_KEYS, loadBox2DFromGame };
