'use strict';

const fs = require('fs');
const path = require('path');
const { ChromePool } = require('./chrome_pool');

const BEAM_V2_WORKER_SRC = `
let __cachedState = null;
let __invMass = 0;
let __masses = null;

function ensureMasses() {
  if (__masses) return;
  __masses = new Float64Array(12);
  let tot = 0;
  for (let i = 0; i < 12; i++) {
    const m = env.allBodies[6 + i].getMass();
    __masses[i] = m;
    tot += m;
  }
  __invMass = 1 / tot;
}

function getCOM() {
  let cx = 0, cy = 0, vx = 0, vy = 0;
  const bodies = env.allBodies;
  for (let i = 0; i < 12; i++) {
    const b = bodies[6 + i];
    const m = __masses[i];
    const p = b.getWorldCenter();
    const v = b.getLinearVelocity();
    cx += m * p.x; cy += m * p.y;
    vx += m * v.x; vy += m * v.y;
  }
  return { cx: cx * __invMass, cy: cy * __invMass, vx: vx * __invMass, vy: vy * __invMass };
}

self.HANDLERS.initRun = function(arg) {
  env.reset(true);
  ensureMasses();
  const actions = arg.prefixActions || [];
  for (let i = 0; i < actions.length; i++) {
    env.step(actions[i]);
    if (env.fallen || env.jumpLanded) break;
  }
  __cachedState = env.saveState();
  const tc = env.torso.getWorldCenter();
  const tv = env.torso.getLinearVelocity();
  const com = getCOM();
  return {
    state: __cachedState,
    ticks: env.ticks,
    x: tc.x, y: tc.y, vx: tv.x, vy: tv.y,
    comX: com.cx, comVx: com.vx,
    ta: env.torso.getAngle(), ha: env.head.getAngle(), ht: env.head.m_torque,
    lfx: env.leftFoot.getWorldCenter().x, rfx: env.rightFoot.getWorldCenter().x,
    fallen: env.fallen, jumped: env.jumped, jumpLanded: env.jumpLanded, score: env.score
  };
};

self.HANDLERS.setState = function(arg) {
  ensureMasses();
  __cachedState = arg.state;
  return true;
};

self.HANDLERS.stepCommit = function(arg) {
  ensureMasses();
  if (arg.state) __cachedState = arg.state;
  env.loadState(__cachedState);
  const acts = arg.actions;
  let peakVx = 0, peakComVx = 0;
  for (let i = 0; i < acts.length; i++) {
    env.step(acts[i]);
    const tv = env.torso.getLinearVelocity();
    if (tv.x > peakVx) peakVx = tv.x;
    const com = getCOM();
    if (com.vx > peakComVx) peakComVx = com.vx;
    if (env.fallen || env.jumpLanded) break;
  }
  __cachedState = env.saveState();
  const tc = env.torso.getWorldCenter();
  const tv = env.torso.getLinearVelocity();
  const com = getCOM();
  return {
    state: __cachedState,
    ticks: env.ticks,
    x: tc.x, y: tc.y, vx: tv.x, vy: tv.y,
    comX: com.cx, comVx: com.vx,
    ta: env.torso.getAngle(), ha: env.head.getAngle(), ht: env.head.m_torque,
    lfx: env.leftFoot.getWorldCenter().x, rfx: env.rightFoot.getWorldCenter().x,
    peakVx, peakComVx,
    fallen: env.fallen, jumped: env.jumped, jumpLanded: env.jumpLanded, score: env.score
  };
};

self.HANDLERS.checkSurvival = function(arg) {
  ensureMasses();
  env.reset(true);
  const actions = arg.actions;
  for (let i = 0; i < actions.length; i++) {
    env.step(actions[i]);
    if (env.fallen || env.jumpLanded) break;
  }
  if (env.fallen) return { alive: false, ticks: env.ticks, x: env.torso.getWorldCenter().x };
  if (env.jumpLanded) return { alive: true, won100: env.score >= 100, ticks: env.ticks, x: env.torso.getWorldCenter().x, score: env.score };

  const st = env.saveState();
  const ticks0 = env.ticks;
  const score0 = env.score;
  const tc0 = env.torso.getWorldCenter(), tv0 = env.torso.getLinearVelocity(), com0 = getCOM();
  const x0 = tc0.x, y0 = tc0.y, vx0 = tv0.x, comX0 = com0.cx, comVx0 = com0.vx;
  const ta0 = env.torso.getAngle(), ha0 = env.head.getAngle(), ht0 = env.head.m_torque;
  const lfx0 = env.leftFoot.getWorldCenter().x, rfx0 = env.rightFoot.getWorldCenter().x;
  const warm = arg.warmElites || [];
  let bestSurv = 0;
  // First test warm elites if provided!
  for (let w = 0; w < warm.length && bestSurv < 36; w++) {
    env.loadState(st);
    const plan = warm[w];
    let surv = 0;
    for (let t = 0; t < 36 && t < plan.length; t++) {
      env.step(plan[t]);
      if (env.fallen) break;
      surv++;
      if (env.jumpLanded) { surv = 36; break; }
    }
    if (surv > bestSurv) bestSurv = surv;
  }
  if (bestSurv < 36) {
    const testPats = [[4,12,7,6,8,12,2,8],[8,12,4,12],[4,8,8,8],[7,8,5,8],[0,36]];
    for (let k = 0; k < testPats.length && bestSurv < 36; k++) {
      env.loadState(st);
      const pat = testPats[k];
      const tot = pat.reduce((s, v, j) => j % 2 === 1 ? s + v : s, 0);
      let surv = 0;
      for (let t = 0; t < 36; t++) {
        let a = 0, rem = t % tot;
        for (let j = 0; j < pat.length; j += 2) {
          if (rem < pat[j + 1]) { a = pat[j]; break; }
          rem -= pat[j + 1];
        }
        env.step(a);
        if (env.fallen) break;
        surv++;
        if (env.jumpLanded) { surv = 36; break; }
      }
      if (surv > bestSurv) bestSurv = surv;
    }
  }
  return {
    alive: bestSurv >= 28,
    bestSurv,
    ticks: ticks0,
    x: x0, y: y0, vx: vx0, comX: comX0, comVx: comVx0,
    ta: ta0, ha: ha0, ht: ht0,
    lfx: lfx0, rfx: rfx0,
    fallen: false, jumpLanded: false, score: score0
  };
};

self.HANDLERS.evalGen = function(arg) {
  ensureMasses();
  const { elites, count, H, gen, totalGens, seed, profile, includeElites } = arg;
  const st = __cachedState;
  const E = elites.length;

  let s = seed >>> 0;
  const rand = () => {
    s = (s + 0x6D2B79F5) >>> 0;
    let t = Math.imul(s ^ (s >>> 15), 1 | s);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };

  const frac = gen / Math.max(1, totalGens - 1);
  const baseStrength = 1.45 * (1 - 0.85 * frac);
  const opBias = (profile && profile.opBias) ? 0.22 : 0.14;

  function mutate(base, other, strength) {
    const p = new Uint8Array(base);
    const r = rand();

    if (frac >= 0.75 && r < 0.52) {
      // Razor-sharp micro-polish: single-tick edits & +/-1 transition boundary nudges
      if (rand() < 0.55) {
        const edits = 1 + ((rand() * 2) | 0);
        for (let k = 0; k < edits; k++) {
          const u = rand();
          const pos = Math.min(H - 1, (u * u * H) | 0);
          p[pos] = (rand() * 9) | 0;
        }
      } else {
        const start = (rand() * Math.max(1, H - 6)) | 0;
        let b = -1;
        for (let i = start; i < H - 1; i++) {
          if (p[i] !== p[i + 1]) { b = i; break; }
        }
        if (b >= 0) {
          if (rand() < 0.5 && b > 0) p[b] = p[b + 1];
          else if (b + 1 < H) p[b + 1] = p[b];
        } else {
          p[(rand() * H) | 0] = (rand() * 9) | 0;
        }
      }
      return p;
    }

    if (r < 0.24) {
      const nb = 1 + ((rand() * 2.5 * strength) | 0);
      for (let b = 0; b < nb; b++) {
        const len = 1 + ((rand() * 12 * strength) | 0);
        const u = rand();
        const stIdx = Math.min(H - 1, (u * u * Math.max(1, H - len + 1)) | 0);
        const act = (rand() * 9) | 0;
        for (let i = stIdx; i < Math.min(H, stIdx + len); i++) p[i] = act;
      }
    } else if (r < 0.42) {
      const u = rand();
      const pos = Math.min(H - 4, (u * u * Math.max(1, H - 4)) | 0);
      const d = 1 + ((rand() * Math.max(1, 3.5 * strength)) | 0);
      if (rand() < 0.5) {
        const v = p[pos];
        for (let i = H - 1; i >= pos + d; i--) p[i] = p[i - d];
        for (let i = pos; i < Math.min(H, pos + d); i++) p[i] = v;
      } else {
        for (let i = pos; i < H - d; i++) p[i] = p[i + d];
      }
    } else if (r < 0.56) {
      const len = 1 + ((rand() * 14 * strength) | 0);
      const u = rand();
      const stIdx = Math.min(H - 1, (u * u * Math.max(1, H - len + 1)) | 0);
      const changeKnee = rand() < 0.5;
      const val = (rand() * 3) | 0;
      for (let i = stIdx; i < Math.min(H, stIdx + len); i++) {
        const th = p[i] % 3, kn = (p[i] / 3) | 0;
        p[i] = changeKnee ? (val * 3 + th) : (kn * 3 + val);
      }
    } else if (r < 0.56 + opBias) {
      // Synchronized O <-> P hip-limit catapult snap
      const u = rand();
      const stIdx = Math.min(H - 2, (u * u * Math.max(1, H - 4)) | 0);
      if (rand() < 0.65) {
        const len = 1 + ((rand() * 4) | 0);
        const targetKnee = rand() < 0.5 ? 1 : 2;
        for (let i = stIdx; i < Math.min(H, stIdx + len); i++) {
          p[i] = targetKnee * 3 + (p[i] % 3);
        }
      } else {
        const len = 4 + ((rand() * 10) | 0);
        const period = 1 + ((rand() * 2) | 0);
        for (let i = 0; i < len && stIdx + i < H; i++) {
          const kn = (((i / period) | 0) % 2) === 0 ? 1 : 2;
          p[stIdx + i] = kn * 3 + (p[stIdx + i] % 3);
        }
      }
    } else if (r < 0.86 && other) {
      const c1 = 1 + ((rand() * (H - 2)) | 0);
      const c2 = rand() < 0.5 ? H : Math.min(H, c1 + 4 + ((rand() * (H - c1)) | 0));
      for (let i = c1; i < c2; i++) p[i] = other[i];
    } else if (r < 0.95) {
      const k = 1 + ((rand() * 4 * strength) | 0);
      for (let j = 0; j < k; j++) p[(rand() * H) | 0] = (rand() * 9) | 0;
    } else {
      const pats = [[4,12,7,6,8,12,2,8],[4,10,8,10],[8,14,4,14],[7,8,5,8],[4,8,7,4,8,8,5,4]];
      const pat = pats[(rand() * pats.length) | 0];
      let idx = (rand() * (H >> 1)) | 0;
      const end = Math.min(H, idx + 16 + ((rand() * (H - idx)) | 0));
      while (idx < end) {
        for (let k = 0; k < pat.length && idx < end; k += 2) {
          for (let j = 0; j < pat[k + 1] && idx < end; j++) p[idx++] = pat[k];
        }
      }
    }
    return p;
  }

  const mode = (profile && profile.mode) || 'ridge_turbo';
  const wComVx = (profile && profile.wComVx) || 2.7;
  const wAvgVx = (profile && profile.wAvgVx) || 2.4;
  const htGainW = (profile && profile.htGainW) || 0.0;
  const htMax = (profile && profile.htMax) || 1650;
  const taLo = (profile && profile.taLo) || -2.55;
  const taHi = (profile && profile.taHi) || -1.80;
  const yMax = (profile && profile.yMax) || 2.2;

  function evalPlan(plan) {
    env.loadState(st);
    let maxX = -1e9, sumComVx = 0, sumTa = 0, cnt = 0;
    const avgStart = H - 20;
    for (let i = 0; i < H; i++) {
      env.step(plan[i]);
      const tc = env.torso.getWorldCenter();
      if (tc.x > maxX) maxX = tc.x;
      if (i >= avgStart) {
        sumComVx += getCOM().vx;
        sumTa += env.torso.getAngle();
        cnt++;
      }
      if (env.jumpLanded) {
        const bonus = env.score >= 100 ? 1e9 : 2e8;
        return { sc: bonus - env.ticks * 1000 + env.score, won100: env.score >= 100 };
      }
      if (env.fallen) {
        return { sc: -1e6 + maxX + i * 3, won100: false };
      }
    }

    const tc = env.torso.getWorldCenter();
    const com = getCOM();
    const ht = env.head.m_torque;
    const ha = env.head.getAngle();
    const avgComVx = cnt ? sumComVx / cnt : com.vx;
    const avgTa = cnt ? sumTa / cnt : env.torso.getAngle();
    const nearFinish = tc.x > 942;

    let pen = 0, bonus = 0;
    if (!nearFinish) {
      const maxDY = Math.max(
        env.head.getWorldCenter().y,
        env.leftArm.getWorldCenter().y, env.rightArm.getWorldCenter().y,
        env.leftForearm.getWorldCenter().y, env.rightForearm.getWorldCenter().y
      );
      const clr = 9.14 - maxDY;
      if (clr < 1.30) pen += (1.30 - clr) * 18;
      if (tc.y > 3.0 && ha > 0.30) pen += (tc.y - 3.0) * 15 + (ha - 0.30) * 20;

      const nearHurdle = tc.x > 465 && tc.x < 535;
      if (mode === 'start_explosive') {
        if (tc.x < 55) {
          if (ht < -80) pen += (-80 - ht) * 0.25;
          if (avgTa < -2.60) pen += (-2.60 - avgTa) * 30;
          if (avgTa > -1.15) pen += (avgTa + 1.15) * 10;
          if (tc.y > 2.0) pen += (tc.y - 2.0) * 12;
          if (avgTa < -1.80 && avgTa > -2.50) bonus += 6;
          if (ht > 0) bonus += Math.min(350, ht) * htGainW;
        } else {
          if (ht < 140) pen += (140 - ht) * 0.16;
          if (ht > htMax) pen += (ht - htMax) * 0.18;
          if (avgTa < taHi && avgTa > taLo) bonus += Math.min(0.55, taHi - avgTa) * 13;
          else if (avgTa >= taHi) pen += (avgTa - taHi) * 14;
          else if (avgTa <= taLo) pen += (taLo - avgTa) * 28;
          if (tc.y > yMax) pen += (tc.y - yMax) * 10;
          if (ht > 0) bonus += Math.min(1550, ht) * htGainW;
        }
      } else if (mode === 'hurdle_vault') {
        if (ht < 180) pen += (180 - ht) * 0.14;
        if (ht > htMax) pen += (ht - htMax) * 0.15;
        if (avgTa < -2.75) pen += (-2.75 - avgTa) * 24;
        if (avgTa > -1.55) pen += (avgTa + 1.55) * 12;
        if (tc.x > 486 && tc.x < 516 && tc.y < 0.0) bonus += 9;
        if (avgComVx > 20) bonus += (avgComVx - 20) * 4.2;
      } else {
        // Pure non-braking Turbo Ridge! Adaptive ta window locks ht right into [1250..1620]!
        const effTaLo = ht > 1300 ? -2.30 : taLo;
        const effTaHi = ht > 1300 ? -1.75 : taHi;
        if (ht < 160) pen += (160 - ht) * 0.18;
        if (ht > htMax) pen += (ht - htMax) * 0.20;
        if (ht > 0 && htGainW > 0) bonus += Math.min(1550, ht) * htGainW;
        if (!nearHurdle) {
          if (avgTa < effTaHi && avgTa > effTaLo) {
            bonus += Math.min(0.55, effTaHi - avgTa) * 13;
          } else if (avgTa >= effTaHi) {
            pen += (avgTa - effTaHi) * 14;
          } else if (avgTa <= effTaLo) {
            pen += (effTaLo - avgTa) * 28;
          }
          if (tc.y > yMax) pen += (tc.y - yMax) * 10;
        }
        if (avgComVx > 20) bonus += (avgComVx - 20) * 4.0;
      }
    } else {
      const lfx = env.leftFoot.getWorldCenter().x;
      bonus += (lfx - tc.x) * 4.5 + Math.max(0, lfx - 989) * 3.8;
    }

    const sc = com.cx + com.vx * wComVx + avgComVx * wAvgVx + bonus - pen;
    return { sc, won100: false };
  }

  const top = [];
  const pushCand = (plan, res) => {
    if (top.length < 4) {
      top.push({ p: Array.from(plan), sc: res.sc, won100: res.won100 });
      top.sort((a, b) => b.sc - a.sc);
    } else if (res.sc > top[top.length - 1].sc) {
      top[top.length - 1] = { p: Array.from(plan), sc: res.sc, won100: res.won100 };
      top.sort((a, b) => b.sc - a.sc);
    }
  };

  if (includeElites) {
    for (let e = 0; e < E; e++) {
      const p = new Uint8Array(elites[e]);
      pushCand(p, evalPlan(p));
    }
  }
  for (let i = 0; i < count; i++) {
    const base = elites[i % E];
    const other = E > 1 ? elites[(i + 1 + ((rand() * (E - 1)) | 0)) % E] : null;
    const str = baseStrength * (i % 3 === 0 ? 0.65 : (i % 3 === 1 ? 1.0 : 1.45));
    const p = mutate(base, other, str);
    pushCand(p, evalPlan(p));
  }
  return top;
};
`;

const PAGE_RUN_SEGMENT_V2 = `async function(pool, cfg) {
  const { prefixActions, warmElites, targetX, maxSegTicks, H, commit, gens, perWorker, seedBase, profile, isFinish } = cfg;
  let initInfo = await pool.callWorker(0, { type: 'run', handler: 'initRun', arg: { prefixActions } });
  let curState = initInfo.state;
  let cur = initInfo;
  const actions = prefixActions.slice();
  const startTicks = cur.ticks;

  // WARM-START ELITE CARRYOVER (zero cold-start stutter across gates!)
  let elites = [];
  if (warmElites && warmElites.length > 0) {
    for (let e = 0; e < warmElites.length && elites.length < 6; e++) {
      const wp = warmElites[e].slice(0, H);
      const last = wp.length > 0 ? wp[wp.length - 1] : 4;
      while (wp.length < H) wp.push(last);
      elites.push(wp);
    }
  }
  const initPats = [
    [4,12,7,6,8,12,2,8],
    [4,10,8,10],
    [8,14,4,14],
    [7,8,5,8],
    [4,8,7,4,8,8,5,4],
    [8,10,2,4,4,10,1,4],
  ];
  for (let e = 0; elites.length < 8; e++) {
    const pat = initPats[e % initPats.length];
    const p = new Array(H);
    let idx = 0;
    while (idx < H) {
      for (let k = 0; k < pat.length && idx < H; k += 2) {
        for (let j = 0; j < pat[k + 1] && idx < H; j++) p[idx++] = pat[k];
      }
    }
    elites.push(p);
  }

  let stepCount = 0, peakVx = 0, peakComVx = 0;
  while ((cur.ticks - startTicks) < maxSegTicks && !cur.fallen && !cur.jumpLanded) {
    if (!isFinish && cur.x >= targetX) break;

    await Promise.all(pool.workers.map((_, w) =>
      pool.callWorker(w, { type: 'run', handler: 'setState', arg: { state: curState } })
    ));

    let curElites = elites;
    let bestCand = null;
    for (let g = 0; g < gens; g++) {
      const batches = await Promise.all(pool.workers.map((_, w) =>
        pool.callWorker(w, {
          type: 'run',
          handler: 'evalGen',
          arg: {
            elites: curElites,
            count: perWorker,
            H,
            gen: g,
            totalGens: gens,
            seed: (seedBase + stepCount * 9973 + g * 1009 + w * 131) >>> 0,
            profile,
            includeElites: w === 0,
          }
        })
      ));
      const all = [];
      for (let w = 0; w < batches.length; w++) {
        for (let k = 0; k < batches[w].length; k++) all.push(batches[w][k]);
      }
      all.sort((a, b) => b.sc - a.sc);
      bestCand = all[0];

      const nextE = [all[0].p];
      const maxE = g < gens - 1 ? 8 : 6;
      for (let i = 1; i < all.length && nextE.length < maxE; i++) {
        const cand = all[i].p;
        let dist = true;
        for (let j = 0; j < nextE.length; j++) {
          let d = 0;
          for (let t = 0; t < 24 && t < H; t++) if (cand[t] !== nextE[j][t]) d++;
          if (d < 3) { dist = false; break; }
        }
        if (dist) nextE.push(cand);
      }
      while (nextE.length < 4 && all.length > nextE.length) nextE.push(all[nextE.length].p);
      curElites = nextE;
    }

    const stepLen = (isFinish && cur.x > 962) ? 1 : commit;
    const toCommit = bestCand.p.slice(0, stepLen);
    cur = await pool.callWorker(0, { type: 'run', handler: 'stepCommit', arg: { actions: toCommit } });
    curState = cur.state;
    for (let i = 0; i < toCommit.length; i++) actions.push(toCommit[i]);
    if (cur.peakVx > peakVx) peakVx = cur.peakVx;
    if (cur.peakComVx > peakComVx) peakComVx = cur.peakComVx;

    elites = curElites.map(ep => {
      const sh = ep.slice(stepLen);
      const last = ep[ep.length - 1];
      while (sh.length < H) sh.push(last);
      return sh;
    });
    stepCount++;
  }

  return {
    ticks: cur.ticks,
    timeSec: cur.ticks / 30,
    segTicks: cur.ticks - startTicks,
    x: cur.x, y: cur.y, vx: cur.vx, comX: cur.comX, comVx: cur.comVx,
    ta: cur.ta, ha: cur.ha, ht: cur.ht,
    lfx: cur.lfx, rfx: cur.rfx,
    peakVx, peakComVx,
    fallen: cur.fallen, jumped: cur.jumped, jumpLanded: cur.jumpLanded, score: cur.score,
    warmElites: elites.slice(0, 6),
    actions,
  };
}`;

function selectFrontier(candidates, K, isFinish) {
  if (isFinish) {
    const won = candidates.filter(c => c.jumpLanded && c.score >= 100.0);
    won.sort((a, b) => a.ticks - b.ticks || b.score - a.score);
    return won.slice(0, K);
  }
  const valid = candidates.filter(c => !c.fallen && c.alive !== false && c.reached);
  if (valid.length === 0) return [];

  for (const c of valid) {
    const htEff = Math.min(1550, Math.max(0, c.ht));
    c.effTicks = c.ticks - 0.55 * c.comVx - 0.006 * htEff;
  }

  const chosen = [];
  const usedKey = new Set();
  const addIfNew = (c) => {
    const key = `${c.ticks}_${Math.round(c.x * 10)}_${Math.round(c.ht / 10)}`;
    if (usedKey.has(key)) return false;
    usedKey.add(key);
    chosen.push(c);
    return true;
  };

  const byTicks = valid.slice().sort((a, b) => a.ticks - b.ticks || b.comVx - a.comVx);
  addIfNew(byTicks[0]);

  const byEff = valid.slice().sort((a, b) => a.effTicks - b.effTicks);
  for (const c of byEff) {
    if (chosen.length >= Math.min(2, K)) break;
    addIfNew(c);
  }

  const bestTick = byTicks[0].ticks;
  const highCvx = valid.filter(c => c.ticks <= bestTick + 8).sort((a, b) => b.comVx - a.comVx);
  if (highCvx.length > 0 && chosen.length < K) addIfNew(highCvx[0]);

  const highHt = valid.filter(c => c.ticks <= bestTick + 10).sort((a, b) => b.ht - a.ht);
  if (highHt.length > 0 && chosen.length < K) addIfNew(highHt[0]);

  for (const c of byEff) {
    if (chosen.length >= K) break;
    const phaseSign = (c.lfx - c.rfx) >= 0 ? 1 : -1;
    const tooClose = chosen.some(ex =>
      Math.abs(ex.ticks - c.ticks) <= 1 &&
      Math.abs(ex.ht - c.ht) < 60 &&
      Math.abs(ex.comVx - c.comVx) < 1.0 &&
      ((ex.lfx - ex.rfx) >= 0 ? 1 : -1) === phaseSign
    );
    if (!tooClose) addIfNew(c);
  }
  for (const c of byEff) {
    if (chosen.length >= K) break;
    addIfNew(c);
  }
  return chosen;
}

async function main() {
  const outDir = path.resolve(process.argv[2] || 'runs/beam_v2');
  const startGateM = parseInt(process.argv[3] || '0', 10);
  const endGateM = parseInt(process.argv[4] || '100', 10);
  const K = parseInt(process.argv[5] || '4', 10);
  const stepM = parseInt(process.argv[6] || '5', 10); // 5 or 10
  const seedSpec = process.argv[7] || ''; // comma-separated baseline runs to inject at startGateM

  fs.mkdirSync(outDir, { recursive: true });
  const pool = new ChromePool({ workers: 12, quiet: true });
  await pool.start();
  await pool.loadWorkerModule(BEAM_V2_WORKER_SRC);

  const allGates = [];
  if (stepM === 10) {
    allGates.push(10, 20, 30, 40, 55, 65, 75, 85, 95, 100);
  } else {
    for (let m = 5; m <= 95; m += 5) {
      if (m === 50) continue; // leap 45 -> 55 across hurdle!
      allGates.push(m);
    }
    allGates.push(100);
  }
  const gates = allGates.filter(m => m > startGateM && m <= endGateM);

  let frontier = [];
  const startCpFile = path.join(outDir, `cp_${String(startGateM).padStart(3, '0')}m.json`);
  if (startGateM === 0) {
    frontier = [{ id: 'origin', ticks: 0, timeSec: 0, x: 25, comVx: 0, ht: 0, ta: -1.25, actions: [], warmElites: [] }];
  } else if (fs.existsSync(startCpFile)) {
    frontier = JSON.parse(fs.readFileSync(startCpFile, 'utf8')).frontier;
    console.log(`Loaded ${frontier.length} parents from ${startCpFile}`);
  }

  // Inject any extra baseline run(s) at startGateM (including their true future tail as warmElites!)
  if (seedSpec && startGateM > 0) {
    for (const fp of seedSpec.split(',').filter(Boolean)) {
      if (!fs.existsSync(fp)) continue;
      const data = JSON.parse(fs.readFileSync(fp, 'utf8'));
      const acts = data.actions || (data.frontier && data.frontier[0] && data.frontier[0].actions);
      if (!acts) continue;
      const rep = await pool.replay(acts, 1);
      const hit = rep.trace.find(tr => tr.x >= startGateM * 10);
      if (!hit) continue;
      const sliced = acts.slice(0, hit.t - 1); // env.ticks = 1 + actions.length (reset tick!)
      const tail = acts.slice(hit.t - 1, hit.t - 1 + 90);
      const surv = (await pool.mapTasks('checkSurvival', [{ actions: sliced, warmElites: tail.length ? [tail] : [] }]))[0];
      frontier.push({
        ...surv,
        id: 'seed_' + path.basename(fp, '.json').slice(0, 12),
        reached: true,
        actions: sliced,
        warmElites: tail.length ? [tail] : [],
      });
      console.log(`Injected ${fp} @ ${startGateM}m: t=${surv.ticks} (${(surv.ticks/30).toFixed(2)}s) comVx=${surv.comVx.toFixed(1)} ht=${surv.ht.toFixed(0)}`);
    }
    frontier = selectFrontier(frontier.map(f => ({ ...f, reached: true })), K, false);
  }

  let prevGateM = startGateM;
  const tStartAll = Date.now();

  for (const gateM of gates) {
    const tGate0 = Date.now();
    const isStart = gateM <= 15;
    const isHurdle = (prevGateM < 50 && gateM > 50);
    const isFinish = (gateM === 100);

    let profiles;
    if (gateM === 5 || (startGateM === 0 && gateM === 10)) {
      profiles = [
        { tag: 's_pureA',  mode: 'start_explosive', wComVx: 2.8, wAvgVx: 2.4, htGainW: 0.008, taLo: -2.55, taHi: -1.75, yMax: 2.0, H: 84, commit: 2, gens: 5, perWorker: 44 },
        { tag: 's_pureB',  mode: 'start_explosive', wComVx: 3.1, wAvgVx: 2.6, htGainW: 0.015, taLo: -2.60, taHi: -1.80, yMax: 2.1, H: 84, commit: 2, gens: 5, perWorker: 44, opBias: true },
        { tag: 's_fastC',  mode: 'start_explosive', wComVx: 2.5, wAvgVx: 2.2, htGainW: 0.000, taLo: -2.50, taHi: -1.65, yMax: 1.9, H: 78, commit: 2, gens: 5, perWorker: 44, opBias: true },
        { tag: 's_deepD',  mode: 'start_explosive', wComVx: 2.8, wAvgVx: 2.5, htGainW: 0.022, taLo: -2.62, taHi: -1.85, yMax: 2.2, H: 90, commit: 2, gens: 5, perWorker: 44 },
        { tag: 's_kickE',  mode: 'start_explosive', wComVx: 3.3, wAvgVx: 2.8, htGainW: 0.010, taLo: -2.55, taHi: -1.75, yMax: 2.0, H: 84, commit: 2, gens: 5, perWorker: 44, opBias: true },
        { tag: 's_longF',  mode: 'start_explosive', wComVx: 2.7, wAvgVx: 2.5, htGainW: 0.018, taLo: -2.58, taHi: -1.82, yMax: 2.1, H: 90, commit: 2, gens: 5, perWorker: 44 },
      ];
    } else if (isStart) {
      profiles = [
        { tag: 'st_spd', mode: 'start_explosive', wComVx: 2.8, wAvgVx: 2.5, htGainW: 0.005, taLo: -2.55, taHi: -1.80, yMax: 2.1, H: 84, commit: 2, gens: 5, perWorker: 44 },
        { tag: 'st_trb', mode: 'start_explosive', wComVx: 2.8, wAvgVx: 2.5, htGainW: 0.016, taLo: -2.62, taHi: -1.88, yMax: 2.2, H: 84, commit: 2, gens: 5, perWorker: 44, opBias: true },
      ];
    } else if (isHurdle) {
      profiles = [
        { tag: 'h_vlt', mode: 'hurdle_vault', wComVx: 2.8, wAvgVx: 2.6, htGainW: 0.005, htMax: 1650, H: 90, commit: 2, gens: 5, perWorker: 48 },
        { tag: 'h_spd', mode: 'ridge_turbo',  wComVx: 2.8, wAvgVx: 2.5, htGainW: 0.005, htMax: 1650, taLo: -2.55, taHi: -1.80, yMax: 2.3, H: 84, commit: 2, gens: 5, perWorker: 48, opBias: true },
      ];
    } else if (isFinish) {
      profiles = [
        { tag: 'fin_A', mode: 'ridge_turbo', wComVx: 2.8, wAvgVx: 2.4, htGainW: 0.0, htMax: 1750, taLo: -2.65, taHi: -1.75, yMax: 2.5, H: 72, commit: 1, gens: 5, perWorker: 56, opBias: true },
        { tag: 'fin_B', mode: 'ridge_turbo', wComVx: 2.6, wAvgVx: 2.2, htGainW: 0.0, htMax: 1750, taLo: -2.65, taHi: -1.75, yMax: 2.5, H: 78, commit: 1, gens: 5, perWorker: 56 },
      ];
    } else {
      // Main high-speed cruise: pure non-braking speed (H=84) vs deep H=90 natural turbo-climber (taHi=-2.08 -> climbs ht toward 1,450!)
      profiles = [
        { tag: 'v3_spd', mode: 'ridge_turbo', wComVx: 2.8, wAvgVx: 2.6, htGainW: 0.000, htMax: 1680, taLo: -2.55, taHi: -1.85, yMax: 2.2, H: 84, commit: 2, gens: 5, perWorker: 44 },
        { tag: 'v3_hyp', mode: 'ridge_turbo', wComVx: 2.8, wAvgVx: 2.6, htGainW: 0.010, htMax: 1680, taLo: -2.68, taHi: -2.08, yMax: 2.2, H: 90, commit: 2, gens: 5, perWorker: 44, opBias: true },
      ];
    }

    const jobs = [];
    for (let pIdx = 0; pIdx < frontier.length; pIdx++) {
      const parent = frontier[pIdx];
      for (let prIdx = 0; prIdx < profiles.length; prIdx++) {
        const pr = { ...profiles[prIdx] };
        if (parent.ht > 1250 && pr.htGainW > 0.004) pr.htGainW = 0.003;
        jobs.push({
          parentIdx: pIdx,
          tag: `p${pIdx}_${pr.tag}`,
          prefixActions: parent.actions,
          warmElites: parent.warmElites || [],
          targetX: gateM * 10,
          maxSegTicks: isStart ? 260 : (isHurdle ? 260 : (isFinish ? 140 : Math.max(150, (gateM - prevGateM) * 20))),
          H: pr.H,
          commit: pr.commit,
          gens: pr.gens,
          perWorker: pr.perWorker,
          seedBase: (gateM * 100003 + pIdx * 7919 + prIdx * 1031 + 77777) >>> 0,
          profile: pr,
          isFinish,
        });
      }
    }

    console.log(`\n=== [V2] GATE ${prevGateM}m -> ${gateM}m (${jobs.length} warm-started branches from ${frontier.length} parents) ===`);
    const results = [];
    for (let j = 0; j < jobs.length; j++) {
      const job = jobs[j];
      const tJ0 = Date.now();
      const res = await pool.runInPage(PAGE_RUN_SEGMENT_V2, job);
      const reached = isFinish ? (res.jumpLanded && res.score >= 100.0) : (!res.fallen && res.x >= gateM * 10);
      let surv = { alive: reached };
      if (reached && !isFinish) {
        surv = (await pool.mapTasks('checkSurvival', [{ actions: res.actions, warmElites: res.warmElites }]))[0];
      }
      const cand = { ...res, id: job.tag, reached, alive: surv.alive };
      results.push(cand);

      const segSpd = res.segTicks > 0 ? ((gateM - prevGateM) / (res.segTicks / 30)).toFixed(2) : '0.00';
      const status = isFinish
        ? (reached ? `WIN ${res.score}m` : (res.fallen ? 'FALL' : `x=${(res.x/10).toFixed(1)}m`))
        : (reached ? (surv.alive ? 'OK' : 'DOOM') : (res.fallen ? 'FALL' : 'SLOW'));
      console.log(
        `  [${j + 1}/${jobs.length}] ${job.tag.padEnd(11)} | ${status.padEnd(9)} | ` +
        `t=${String(res.ticks).padStart(4)} (${res.timeSec.toFixed(2)}s) | seg=${(res.segTicks/30).toFixed(2)}s (${segSpd} m/s) | ` +
        `comVx=${res.comVx.toFixed(1).padStart(4)} ht=${res.ht.toFixed(0).padStart(4)} ta=${res.ta.toFixed(2)} | ` +
        `wall=${((Date.now() - tJ0)/1000).toFixed(1)}s`
      );
    }

    const nextFrontier = selectFrontier(results, K, isFinish);
    if (nextFrontier.length === 0) {
      console.error(`FATAL: No surviving branches reached gate ${gateM}m!`);
      process.exit(1);
    }
    frontier = nextFrontier;
    const cpFile = path.join(outDir, `cp_${String(gateM).padStart(3, '0')}m.json`);
    fs.writeFileSync(cpFile, JSON.stringify({
      gateM, prevGateM,
      elapsedWallSec: (Date.now() - tStartAll) / 1000,
      frontier: frontier.map(f => ({
        id: f.id, ticks: f.ticks, timeSec: f.ticks / 30, x: f.x, y: f.y,
        vx: f.vx, comVx: f.comVx, ht: f.ht, ta: f.ta, lfx: f.lfx, rfx: f.rfx,
        effTicks: f.effTicks, score: f.score, jumpLanded: f.jumpLanded,
        warmElites: f.warmElites,
        actions: f.actions,
      })),
    }));

    console.log(
      `>>> [V2] GATE ${gateM}m FRONTIER (${frontier.length} kept in ${((Date.now() - tGate0)/1000).toFixed(1)}s): ` +
      frontier.map(f => `${f.id}:${(f.ticks/30).toFixed(2)}s(cvx=${f.comVx.toFixed(1)},ht=${f.ht.toFixed(0)})`).join(' | ')
    );

    if (isFinish) {
      const winner = frontier[0];
      const rep = await pool.replay(winner.actions, 0);
      const winFile = path.join(outDir, `best_v2_${rep.timeSec.toFixed(3)}s.json`);
      fs.writeFileSync(winFile, JSON.stringify({
        ticks: rep.ticks, timeSec: rep.timeSec, x: rep.x, score: rep.score,
        maxVx: rep.maxVx, hurdleTick: rep.hurdleTick,
        fallen: rep.fallen, jumpLanded: rep.jumpLanded,
        actions: winner.actions,
      }));
      console.log(`\n*** BEAM V2 COMPLETE & TICK-0 VERIFIED IN CHROME 157 ***`);
      console.log(`Winner: ${winFile} | Ticks: ${rep.ticks} (${rep.timeSec.toFixed(3)}s) | Score: ${rep.score}m | Hurdle: ${(rep.hurdleTick/30).toFixed(2)}s | MaxVx: ${rep.maxVx.toFixed(2)}`);
    }

    prevGateM = gateM;
  }

  await pool.close();
}

main().catch(err => { console.error(err); process.exit(1); });
