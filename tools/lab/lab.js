/* Test bench for the unmodified game: LAB() loads it in a frame with a clock you advance by hand.
   For measurements only. Contains no QWOP code. Paste into the console on https://foddy.net/legacy/Athletics.html */
window.LAB = async () => {
  const f = document.createElement('iframe'); f.style.cssText = 'width:640px;height:400px;border:0'; const hud = document.createElement('div'); f.className='qwoplab'; document.body.append(f);
  const d = f.contentDocument, w = f.contentWindow; d.open(); d.write('<!DOCTYPE html><html><head><base href="/legacy/"></head><body style="margin:0;overflow:hidden"><div id="gameContent" style="width:640px;height:400px"></div></body></html>'); d.close();
  const T = { frame: 0, now: 0, game: null }; { // steady clock + read-only view of the game object
    let q = [], id = 1, timers = [], RD = w.Date, s = 1; w.performance.now = () => T.now;
    w.Date = class extends RD { constructor(...a) { a.length ? super(...a) : super(17e11 + T.now); } static now() { return 17e11 + T.now; } };
    w.requestAnimationFrame = g => { q.push(g); return id++; }; w.cancelAnimationFrame = () => {};
    w.setTimeout = (g, ms = 0, ...a) => { timers.push({ id, at: T.now + (+ms || 0), g, a }); return id++; }; w.setInterval = (g, ms = 0, ...a) => { timers.push({ id, at: T.now + (+ms || 0), g, a, ev: Math.max(+ms || 0, 1) }); return id++; };
    w.clearTimeout = w.clearInterval = i => { timers = timers.filter(t => t.id !== i); };
    w.Math.random = () => { s = s + 0x6D2B79F5 | 0; let t = Math.imul(s ^ s >>> 15, 1 | s); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; };
    T.adv = n => { while (n--) { T.now = ++T.frame * 1000 / 60; const due = timers.filter(t => t.at <= T.now); timers = timers.filter(t => t.at > T.now || t.ev); for (const t of due) { if (t.ev) t.at += t.ev; typeof t.g === 'function' && t.g(...t.a); } const c = q; q = []; for (const g of c) g(T.now); } };
    w.Object.defineProperty(w.Object.prototype, 'scoreTime', { configurable: true, get() {}, set(v) { w.Object.defineProperty(this, 'scoreTime', { value: v, writable: true, enumerable: true, configurable: true }); T.game = this; } }); }
  const load = u => new Promise((r, j) => { const s = d.createElement('script'); s.src = u; s.onload = r; s.onerror = () => j(Error('could not load ' + u)); d.body.append(s); });
  await load('lib/howler.js'); await load('QWOP.min.js');
  const sleep = ms => new Promise(r => setTimeout(r, ms)); while (!(T.game && T.game.doneLoading)) { T.adv(1); await sleep(10); }
  const G = T.game;
  const c = d.querySelector('canvas');
  { const g = G.app.app.audio.module.handles.h.__keys__; for (const k in g) Object.getPrototypeOf(g[k]).volume = function () { return this; }; } // sound only: with audio blocked, the sound library queues a volume change every tick and grinds to a halt
  const held = {}, C = { q: 81, w: 87, o: 79, p: 80 }, press = a => { for (const k of 'qwop') { const on = a.includes(k); if (!!held[k] !== on) { held[k] = on; d.dispatchEvent(new w.KeyboardEvent(on ? 'keydown' : 'keyup', { key: k, code: 'Key' + k.toUpperCase(), keyCode: C[k], which: C[k], bubbles: true, cancelable: true })); } } };
  const x = () => G.torso._components.get('physicsBody').getPosition().x / 10, click = (X, Y) => { for (const t of ['mousedown', 'mouseup']) c.dispatchEvent(new w.MouseEvent(t, { clientX: X, clientY: Y, button: 0, bubbles: true, cancelable: true })); };

  const PART = ['rightThigh', 'rightFoot', 'rightCalf', 'rightArm', 'rightForearm', 'leftFoot', 'leftCalf', 'leftArm', 'leftThigh', 'leftForearm', 'head', 'torso', 'hurdleTop', 'hurdleBase'];
  const b = n => G[n]._components.get('physicsBody').body;
  const R = () => { for (const t of ['keydown', 'keyup']) d.dispatchEvent(new w.KeyboardEvent(t, { key: 'r', code: 'KeyR', keyCode: 82, which: 82, bubbles: true, cancelable: true })); };
  // one update of the game (two 60 Hz frames)
  const tick = () => { const n = T.n || 0; T.adv(2); T.n = n + 1; };
  const name = q => PART.find(p => b(p) === q) || (q.m_userData || 'block') + '@' + q.m_xf.position.x;
  return Object.assign(T, { G, w, d, f, press, click, x, b, R, tick, PART, name, close: () => f.remove() });
};
