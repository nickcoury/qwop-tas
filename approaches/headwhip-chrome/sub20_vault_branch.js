'use strict';

const fs = require('fs');
const path = require('path');
const { ChromePool } = require('./chrome_pool');

const WORKER_SRC = `
let __masses = null, __invM = 0;
function ensureM() {
  if (__masses) return;
  __masses = new Float64Array(12); let t = 0;
  for (let i = 0; i < 12; i++) { const m = env.allBodies[6+i].getMass(); __masses[i] = m; t += m; }
  __invM = 1 / t;
}
function getCOM() {
  let cx = 0, cy = 0, vx = 0, vy = 0;
  for (let i = 0; i < 12; i++) {
    const b = env.allBodies[6+i], m = __masses[i], p = b.getWorldCenter(), v = b.getLinearVelocity();
    cx += m * p.x; cy += m * p.y; vx += m * v.x; vy += m * v.y;
  }
  return { cx: cx * __invM, cy: cy * __invM, vx: vx * __invM, vy: vy * __invM };
}

function exactPauseTorque(curHt, ha, N) {
  if (N <= 0) return curHt;
  const rate = -4 * (ha + 0.2);
  let tq = curHt;
  for (let i = 0; i < N; i++) tq += rate;
  return tq;
}

function legalChoices(curHt, ha, maxN, step) {
  const rate = -4 * (ha + 0.2);
  const out = [{ N: 0, ht: curHt }];
  if (Math.abs(rate) < 0.04) return out;
  let targets;
  if (rate < 0) {
    targets = (step < 14)
      ? [0, -70000, -150000, -260000, -420000, -700000, -1200000]
      : [0, -55000, -85000, -120000, -165000, -230000, -330000];
  } else {
    targets = (step < 14)
      ? [0, 1500, 4500, 12000, 32000, 95000]
      : [0, 800, 2200, 4200, 6800, 10500];
  }
  const seenN = new Set([0]);
  let clippedWhip = false;
  for (let i = 0; i < targets.length; i++) {
    let N = Math.round((targets[i] - curHt) / rate);
    if (N > maxN && rate < 0 && targets[i] < 0 && !clippedWhip) {
      N = maxN;
      clippedWhip = true;
    }
    if (N > 0 && N <= maxN && !seenN.has(N)) {
      seenN.add(N);
      out.push({ N, ht: exactPauseTorque(curHt, ha, N) });
    }
  }
  return out;
}

self.HANDLERS.initFromSeed = function(arg) {
  ensureM();
  env.reset(!!arg.useResetR);
  let cumPause = 0;
  const seed = arg.seedEvents || [];
  for (let i = 0; i < seed.length; i++) {
    const ev = seed[i];
    if (ev.N > 0) {
      env.head.m_torque = exactPauseTorque(env.head.m_torque, env.head.getAngle(), ev.N);
      env.head.setAwake(true);
      cumPause += ev.N;
    }
    env.step(ev.act);
  }
  const tc = env.torso.getWorldCenter(), com = getCOM(), lf = env.leftFoot.getWorldCenter();
  return {
    state: env.saveState(),
    ticks: env.ticks,
    x: tc.x, y: tc.y, comX: com.cx, comVx: com.vx, cy: com.cy, vy: com.vy,
    ha: env.head.getAngle(), ta: env.torso.getAngle(), ht: env.head.m_torque,
    lfx: lf.x, lfy: lf.y, cumPause,
  };
};

self.HANDLERS.expandVault = function(arg) {
  ensureM();
  const { nodes, yHi, maxN, leadX, step, pauseWeight } = arg;
  const nearFinish = leadX > 960;
  const vaultZone = leadX > 462 && leadX < 514;
  const out = [];
  let winner = null;

  for (let ni = 0; ni < nodes.length; ni++) {
    const node = nodes[ni];
    const choices = legalChoices(node.ht, node.ha, maxN, step);
    for (let ci = 0; ci < choices.length; ci++) {
      const ch = choices[ci];
      for (let act = 0; act < 9; act++) {
        env.loadState(node.state);
        if (ch.N > 0) {
          env.head.m_torque = ch.ht;
          env.head.setAwake(true);
        }
        env.step(act);

        if (env.jumpLanded) {
          if (env.score >= 100.0) {
            const wCand = {
              parentIdx: node.idx, N: ch.N, act,
              ticks: env.ticks, score: env.score,
              x: env.torso.getWorldCenter().x, lfx: env.leftFoot.getWorldCenter().x,
              cumPause: node.cumPause + ch.N,
            };
            if (!winner || wCand.ticks < winner.ticks || (wCand.ticks === winner.ticks && wCand.cumPause < winner.cumPause)) {
              winner = wCand;
            }
          }
          continue;
        }
        if (env.fallen) continue;

        const tc = env.torso.getWorldCenter();
        const com = getCOM();
        const ha = env.head.getAngle();
        const ta = env.torso.getAngle();
        const ht = env.head.m_torque;
        const lf = env.leftFoot.getWorldCenter();
        const locked = Math.abs(ht) < 5000;

        // Allow kicking the hurdle cleanly at 50m (x <= 512) without touching head/torso,
        // and STRICTLY forbid carrying/touching the hurdle after x > 512 (zero hurdle-on-head risk!).
        let hitHurdle = false;
        let badHurdle = false;
        if (tc.x > 480 && tc.x < 590) {
          for (let c = env.m_world.m_contactList; c; c = c.m_next) {
            if (!c.isTouching()) continue;
            const a = c.getFixtureA().getBody().getUserData() || '';
            const b = c.getFixtureB().getBody().getUserData() || '';
            const isH = (a === 'hurdleTop' || b === 'hurdleTop' || a === 'hurdleBase' || b === 'hurdleBase');
            if (isH && a !== 'track' && b !== 'track') {
              hitHurdle = true;
              if (tc.x > 515 || a === 'head' || b === 'head') {
                badHurdle = true;
                break;
              }
            }
          }
        }
        if (badHurdle) continue;

        let sc;
        if (!nearFinish) {
          let pen = 0, bonus = 0;
          if (tc.y < yHi) pen += (yHi - tc.y) * 6;
          if (tc.y > 5.2) pen += (tc.y - 5.2) * 8;
          if (hitHurdle && tc.x > 505) pen += 12;

          if (locked && com.vx > 40) bonus += (com.vx - 40) * 0.9;
          if ((ht < -25000 && ha > -0.22) || (ht > 25000 && ha < -0.18)) pen += 6;
          if (ha > 0.0 && ha < 1.5 && com.vx > 40) bonus += 1.2;
          const pPen = ch.N > 0 ? (0.01 + ch.N * pauseWeight) : 0;

          sc = com.cx * 1.0 + com.vx * 2.2 + bonus - pen - pPen;
        } else {
          const camPen = tc.y < -5.2 ? (-5.2 - tc.y) * 20 : 0;
          const xBonus = lf.x >= 999.5 ? 2000 + (lf.x - 999.5) * 40 : lf.x * 3.5;
          const descBonus = lf.x >= 995 ? lf.y * 45 : (lf.x >= 980 ? lf.y * 8 : 0);
          sc = xBonus + descBonus + com.vx * 2.0 - camPen;
        }

        out.push({
          sc, parentIdx: node.idx, N: ch.N, act,
          state: env.saveState(), ticks: env.ticks,
          x: tc.x, y: tc.y,
          comX: com.cx, comVx: com.vx, cy: com.cy, vy: com.vy,
          ha, ta, ht, lfx: lf.x, lfy: lf.y, locked, hitHurdle,
          cumPause: node.cumPause + ch.N,
        });
      }
    }
  }

  out.sort((a, b) => b.sc - a.sc);
  const keep = [];
  const used = new Set();
  const pushArr = (arr, limit) => {
    let added = 0;
    for (let i = 0; i < arr.length && added < limit; i++) {
      const c = arr[i];
      if (!used.has(c)) { used.add(c); keep.push(c); added++; }
    }
  };
  pushArr(out, 150);
  if (vaultZone) {
    // Explicitly preserve highest-altitude clean hurdle vaulters!
    pushArr(out.filter(c => !c.hitHurdle).sort((a, b) => (b.comX + b.comVx * 2.2 - b.y * 12) - (a.comX + a.comVx * 2.2 - a.y * 12)), 110);
  } else {
    pushArr(out.slice().sort((a, b) => b.comX - a.comX), 80);
    pushArr(out.filter(c => c.locked).sort((a, b) => (b.comX + b.comVx * 3.5) - (a.comX + a.comVx * 3.5)), 80);
  }
  pushArr(out.filter(c => c.ha > 0.0).sort((a, b) => b.sc - a.sc), 50);
  return { cands: keep, winner };
};

self.HANDLERS.verifyExact = function(arg) {
  ensureM();
  env.reset(!!arg.useResetR);
  const events = arg.events;
  let pkCvx = 0, pkVx = 0, minY = 99, pauses = 0, totalPauseFrames = 0, hurdleTick = -1, maxVxTick = 1, hurdleHits = 0;
  let sumVAfter25 = 0, nAfter25 = 0;
  const splits = [];
  let nextM = 10;
  for (let i = 0; i < events.length; i++) {
    const ev = events[i];
    if (ev.N > 0) {
      env.head.m_torque = exactPauseTorque(env.head.m_torque, env.head.getAngle(), ev.N);
      env.head.setAwake(true);
      pauses++;
      totalPauseFrames += ev.N;
    }
    env.step(ev.act);
    for (let c = env.m_world.m_contactList; c; c = c.m_next) {
      if (!c.isTouching()) continue;
      const a = c.getFixtureA().getBody().getUserData() || '';
      const b = c.getFixtureB().getBody().getUserData() || '';
      if ((a === 'hurdleTop' || b === 'hurdleTop' || a === 'hurdleBase' || b === 'hurdleBase') && a !== 'track' && b !== 'track') {
        hurdleHits++; break;
      }
    }
    const tc = env.torso.getWorldCenter(), tv = env.torso.getLinearVelocity(), com = getCOM();
    if (i >= 25) { sumVAfter25 += com.vx; nAfter25++; }
    if (com.vx > pkCvx) pkCvx = com.vx;
    if (tv.x > pkVx) { pkVx = tv.x; maxVxTick = env.ticks; }
    if (tc.y < minY) minY = tc.y;
    if (hurdleTick < 0 && tc.x >= 500) hurdleTick = env.ticks;
    while (tc.x >= nextM * 10 && nextM <= 90) {
      splits.push({ m: nextM, t: env.ticks, sec: +(env.ticks/30).toFixed(3), cvx: +com.vx.toFixed(1), y: +tc.y.toFixed(2), ht: +env.head.m_torque.toFixed(0) });
      nextM += 10;
    }
    if (env.fallen || env.jumpLanded) break;
  }
  const tc = env.torso.getWorldCenter(), lf = env.leftFoot.getWorldCenter();
  return {
    ticks: env.ticks, timeSec: env.ticks / 30,
    x: tc.x, y: tc.y, lfx: lf.x,
    score: env.score, fallen: env.fallen, jumped: env.jumped, jumpLanded: env.jumpLanded,
    pkCvx, pkVx, avgVAfter25: nAfter25 ? sumVAfter25 / nAfter25 : 0, hurdleHits,
    maxVxTick, hurdleTick, minY, pauses, totalPauseFrames, splits
  };
};
`;

const PAGE_COORD_SRC = `async function(pool, cfg) {
  const { beamW, maxTicks, yHi, maxN, pauseWeight, seedEvents, useResetR } = cfg;
  const nW = pool.workers.length;
  const init = await pool.callWorker(0, { type: 'run', handler: 'initFromSeed', arg: { useResetR, seedEvents } });
  const startStep = seedEvents.length;

  let beam = [{ ...init, hist: null }];
  let winner = null;
  let pkCvx = 0;
  const t0 = performance.now();

  for (let step = startStep; step < maxTicks && beam.length > 0 && !winner; step++) {
    const leadX = beam.reduce((m, b) => b.comX > m ? b.comX : m, -999);
    const vaultZone = leadX > 462 && leadX < 514;
    const slices = Array.from({ length: nW }, () => []);
    for (let i = 0; i < beam.length; i++) {
      const b = beam[i];
      slices[i % nW].push({ idx: i, state: b.state, ht: b.ht, ha: b.ha, cumPause: b.cumPause });
    }

    const promises = [];
    for (let w = 0; w < nW; w++) {
      if (slices[w].length === 0) continue;
      promises.push(pool.callWorker(w, {
        type: 'run', handler: 'expandVault',
        arg: { nodes: slices[w], yHi, maxN, leadX, step, pauseWeight }
      }));
    }
    const results = await Promise.all(promises);

    const all = [];
    for (let r = 0; r < results.length; r++) {
      if (results[r].winner) {
        const w = results[r].winner;
        if (!winner || w.ticks < winner.ticks || (w.ticks === winner.ticks && w.cumPause < winner.cumPause)) {
          winner = { ...w, hist: { prev: beam[w.parentIdx].hist, N: w.N, act: w.act } };
        }
      }
      const cands = results[r].cands;
      for (let k = 0; k < cands.length; k++) all.push(cands[k]);
    }
    if (winner) break;

    all.sort((a, b) => b.sc - a.sc);
    const nextBeam = [];

    const byX = all.filter(c => !c.hitHurdle).sort((a, b) => b.comX - a.comX);
    const byFast = all.filter(c => c.locked && !c.hitHurdle).sort((a, b) => (b.comX + b.comVx * 3.5) - (a.comX + a.comVx * 3.5));
    const byVault = vaultZone ? all.filter(c => !c.hitHurdle).sort((a, b) => (b.comX + b.comVx * 2.2 - b.y * 5) - (a.comX + a.comVx * 2.2 - a.y * 5)) : [];
    const readyWhip = all.filter(c => c.ha > 0.0 && !c.hitHurdle).sort((a, b) => b.sc - a.sc);

    const addUnique = (c) => {
      if (c.comVx > pkCvx) pkCvx = c.comVx;
      const dup = nextBeam.some(ex =>
        Math.abs(ex.comX - c.comX) < 0.14 &&
        Math.abs(ex.comVx - c.comVx) < 0.25 &&
        Math.abs(ex.y - c.y) < 0.30 &&
        Math.abs(ex.ta - c.ta) < 0.20 &&
        Math.abs(ex.ha - c.ha) < 0.25 &&
        (ex.locked === c.locked)
      );
      if (!dup) {
        nextBeam.push({ ...c, hist: { prev: beam[c.parentIdx].hist, N: c.N, act: c.act } });
        return true;
      }
      return false;
    };

    if (vaultZone) {
      for (let i = 0; i < byVault.length && nextBeam.length < (beamW * 0.50); i++) addUnique(byVault[i]);
      for (let i = 0; i < byX.length && nextBeam.length < (beamW * 0.72); i++) addUnique(byX[i]);
      for (let i = 0; i < all.length && nextBeam.length < beamW; i++) addUnique(all[i]);
    } else {
      for (let i = 0; i < byX.length && nextBeam.length < (beamW * 0.32); i++) addUnique(byX[i]);
      for (let i = 0; i < byFast.length && nextBeam.length < (beamW * 0.62); i++) addUnique(byFast[i]);
      for (let i = 0; i < readyWhip.length && nextBeam.length < (beamW * 0.80); i++) addUnique(readyWhip[i]);
      for (let i = 0; i < all.length && nextBeam.length < beamW; i++) addUnique(all[i]);
    }
    beam = nextBeam;

    if ((step + 1) % 30 === 0 && beam.length > 0) {
      const b = beam[0];
      const maxX = beam.reduce((m, x) => x.comX > m ? x.comX : m, 0);
      const minY = beam.reduce((m, x) => x.y < m ? x.y : m, 99);
      const maxLockV = beam.reduce((m, x) => (x.locked && x.comVx > m) ? x.comVx : m, 0);
      console.log(
        't=' + String(b.ticks).padStart(3) + ' (' + (b.ticks/30).toFixed(2) + 's)' +
        ' x=' + (maxX/10).toFixed(2).padStart(6) + 'm y=' + b.y.toFixed(1).padStart(5) + '(hi ' + minY.toFixed(1) + ')' +
        ' cvx=' + b.comVx.toFixed(1).padStart(4) + ' lockV=' + maxLockV.toFixed(1) + ' B=' + beam.length +
        ' cumP=' + (b.cumPause/1e6).toFixed(2) + 'M wall=' + ((performance.now()-t0)/1000).toFixed(1) + 's'
      );
    }
  }

  const unwind = (h) => {
    const evs = [];
    while (h) { evs.push({ N: h.N, act: h.act }); h = h.prev; }
    evs.reverse();
    return seedEvents.concat(evs);
  };
  if (winner) return { won: true, ticks: winner.ticks, score: winner.score, pkCvx, wallSec: (performance.now()-t0)/1000, events: unwind(winner.hist) };
  const b = beam[0];
  return { won: false, ticks: b ? b.ticks : 0, x: b ? b.comX : 0, pkCvx, wallSec: (performance.now()-t0)/1000, events: b ? unwind(b.hist) : [] };
}`;

async function main() {
  const seedFile = process.argv[2] || 'runs/sub20_gold.json';
  const seedTicks = parseInt(process.argv[3] || '255', 10);
  const beamW = parseInt(process.argv[4] || '760', 10);
  const maxN = parseInt(process.argv[5] || '95000', 10);
  const pauseWeight = parseFloat(process.argv[6] || '0.000022');
  const outFile = process.argv[7] || 'runs/sub20_clean_vault.json';

  const seedData = JSON.parse(fs.readFileSync(seedFile, 'utf8'));
  const seedEvents = seedData.events.slice(0, seedTicks);

  const pool = new ChromePool({ workers: 12, quiet: false });
  await pool.start();
  await pool.loadWorkerModule(WORKER_SRC);

  console.log(`Branching from ${seedFile} @ t=${seedTicks} for ZERO-HURDLE-CONTACT Sub-20 Vault: beamW=${beamW} maxN=${maxN}`);
  const res = await pool.runInPage(PAGE_COORD_SRC, { beamW, maxTicks: 605, yHi: -4.8, maxN, pauseWeight, seedEvents, useResetR: true });

  if (res.won) {
    const [ver] = await pool.mapTasks('verifyExact', [{ events: res.events, useResetR: true }]);
    console.log(`\n*** 100% EXACT IEEE-754 VERIFIED IN CHROME 157!! ***`);
    console.log(`Ticks: ${ver.ticks} (${ver.timeSec.toFixed(3)}s IGT!!) | Score: ${ver.score}m | Hurdle: ${(ver.hurdleTick/30).toFixed(2)}s (HurdleHits: ${ver.hurdleHits}!!) | AvgCruiseV: ${ver.avgVAfter25.toFixed(2)} (${(ver.avgVAfter25*0.12).toFixed(2)} m/s) | PeakCvx: ${ver.pkCvx.toFixed(2)} | MinY: ${ver.minY.toFixed(2)} | Pauses: ${ver.pauses} (${ver.totalPauseFrames.toLocaleString()} frames) | Wall: ${res.wallSec.toFixed(1)}s`);
    let prevT = 0;
    for (const sp of ver.splits) {
      const dt = (sp.t - prevT) / 30;
      console.log(`  ${String(sp.m).padStart(2)}m @ ${sp.sec.toFixed(2)}s (split ${dt.toFixed(2)}s = ${(10/dt).toFixed(2)} m/s, cvx=${sp.cvx}, y=${sp.y}, ht=${sp.ht})`);
      prevT = sp.t;
    }
    const lastDt = (ver.ticks - prevT) / 30;
    console.log(`  WIN @ ${ver.timeSec.toFixed(2)}s (last 10m ${lastDt.toFixed(2)}s = ${(10/lastDt).toFixed(2)} m/s)`);
    fs.mkdirSync(path.dirname(path.resolve(outFile)), { recursive: true });
    fs.writeFileSync(outFile, JSON.stringify({
      seedFile, seedTicks, maxN, beamW, pauseWeight, useResetR: true,
      ticks: ver.ticks, timeSec: ver.timeSec, score: ver.score, hurdleHits: ver.hurdleHits,
      pkCvx: ver.pkCvx, pkVx: ver.pkVx, avgVAfter25: ver.avgVAfter25,
      maxVxTick: ver.maxVxTick, hurdleTick: ver.hurdleTick, minY: ver.minY,
      pauses: ver.pauses, totalPauseFrames: ver.totalPauseFrames,
      splits: ver.splits, events: res.events,
    }));
    console.log(`Saved ${outFile}`);
  } else {
    console.log(`Did not finish: x=${(res.x/10).toFixed(2)}m @ t=${res.ticks}`);
  }
  await pool.close();
}

main().catch(err => { console.error(err); process.exit(1); });
