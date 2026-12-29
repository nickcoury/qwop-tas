'use strict';

const http = require('http');
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const net = require('net');
const { spawn } = require('child_process');

const EXPECTED_QWOP_SHA256 = 'da9b65116d3a2ce36e8a6617ae2c9d16da8519b9ed38ae3d4ff31d7cef5b1e21';

function getFreePort() {
  return new Promise((resolve, reject) => {
    const srv = net.createServer();
    srv.listen(0, '127.0.0.1', () => {
      const port = srv.address().port;
      srv.close(() => resolve(port));
    });
    srv.on('error', reject);
  });
}

class ChromePool {
  constructor(opts = {}) {
    this.numWorkers = opts.workers || 12;
    this.quiet = !!opts.quiet;
    this.qwopJsPath = opts.qwopJsPath || path.resolve(__dirname, process.env.QWOP_JS_PATH || '../../work/game/QWOP.min.js');
    this.envJsPath = opts.envJsPath || path.resolve(__dirname, './qwop_env.js');
    this.server = null;
    this.chrome = null;
    this.ws = null;
    this.udd = null;
    this._cdpId = 0;
    this._pending = new Map();
    this._httpPort = 0;
    this._cdpPort = 0;
  }

  _buildAssets() {
    const qwopBuf = fs.readFileSync(this.qwopJsPath);
    const sha = crypto.createHash('sha256').update(qwopBuf).digest('hex');
    if (sha !== EXPECTED_QWOP_SHA256) {
      throw new Error(`QWOP.min.js SHA-256 mismatch! Got ${sha}, expected ${EXPECTED_QWOP_SHA256}`);
    }
    const qwopSrc = qwopBuf.toString('utf8');
    const inner = qwopSrc
      .replace(/^\s*!function\(\)\{/, '')
      .replace(/,u\.main\(\)\s*\}\(\);\s*$/, '; return { HX: i, L: l };');

    const engineJs = `
      let __cachedEngine = null;
      self.__loadEngine = function() {
        if (__cachedEngine) return __cachedEngine;
        const fakeWin = { document: {}, navigator: { userAgent: '' }, location: { host: 'localhost' }, addEventListener: function(){} };
        __cachedEngine = (function(window, document, navigator){ ${inner} })(fakeWin, { addEventListener: function(){} }, { userAgent: '' });
        return __cachedEngine;
      };
    `;

    const envRaw = fs.readFileSync(this.envJsPath, 'utf8');
    const envJs = envRaw
      .replace(/^'use strict';/, '')
      .replace(
        /const fs = require\('fs'\);[\s\S]*?function loadBox2DFromGame[\s\S]*?return cachedEngine;\n\}/,
        'function loadBox2DFromGame() { return self.__loadEngine(); }'
      )
      .replace(
        /module\.exports = .*;/,
        'self.QwopEnv = QwopEnv; self.ACTION_KEYS = ACTION_KEYS;'
      );

    const workerJs = `
      importScripts('/qwop_engine.js', '/qwop_env.js');
      const env = new self.QwopEnv();
      self.env = env;
      self.HANDLERS = Object.create(null);

      // Built-in benchmark & replay handlers
      self.HANDLERS.__bench = function(arg) {
        const steps = arg.steps || 50000;
        env.reset(true);
        const t0 = performance.now();
        for (let i = 0; i < steps; i++) {
          env.step((i >> 3) % 9);
          if (env.fallen || env.jumpLanded) env.reset(true);
        }
        const dt = (performance.now() - t0) / 1000;
        return { steps, dt, sps: steps / dt };
      };

      self.HANDLERS.__replay = function(arg) {
        const actions = arg.actions;
        env.reset(true);
        const trace = [];
        const every = arg.traceEvery || 0;
        let maxVx = 0, maxX = 0, hurdleTick = -1;
        for (let i = 0; i < actions.length; i++) {
          env.step(actions[i]);
          const tc = env.torso.getWorldCenter();
          const tv = env.torso.getLinearVelocity();
          if (tv.x > maxVx) maxVx = tv.x;
          if (tc.x > maxX) maxX = tc.x;
          if (hurdleTick < 0 && tc.x >= 500) hurdleTick = env.ticks;
          if (every > 0 && (env.ticks % every === 0 || env.fallen || env.jumpLanded)) {
            trace.push({
              t: env.ticks, x: tc.x, y: tc.y, vx: tv.x, vy: tv.y,
              ta: env.torso.getAngle(), ha: env.head.getAngle(), ht: env.head.m_torque,
              lfx: env.leftFoot.getWorldCenter().x, rfx: env.rightFoot.getWorldCenter().x,
              fallen: env.fallen, jumped: env.jumped, jumpLanded: env.jumpLanded, score: env.score
            });
          }
          if (env.fallen || env.jumpLanded) break;
        }
        const tc = env.torso.getWorldCenter();
        const tv = env.torso.getLinearVelocity();
        return {
          ticks: env.ticks,
          timeSec: env.ticks / 30,
          x: tc.x, y: tc.y, vx: tv.x, vy: tv.y,
          ta: env.torso.getAngle(), ha: env.head.getAngle(), ht: env.head.m_torque,
          lfx: env.leftFoot.getWorldCenter().x, rfx: env.rightFoot.getWorldCenter().x,
          maxX, maxVx, hurdleTick,
          fallen: env.fallen, jumped: env.jumped, jumpLanded: env.jumpLanded, score: env.score,
          trace
        };
      };

      self.HANDLERS.__verifySavestate = function(arg) {
        const actions = arg.actions;
        const every = arg.every || 10;
        // Reference full replay
        env.reset(true);
        const refX = new Float64Array(actions.length);
        const refHt = new Float64Array(actions.length);
        let refTicks = 0;
        for (let i = 0; i < actions.length; i++) {
          env.step(actions[i]);
          refX[i] = env.torso.getWorldCenter().x;
          refHt[i] = env.head.m_torque;
          refTicks = i + 1;
          if (env.fallen || env.jumpLanded) break;
        }
        // Save/scramble/load every N ticks
        env.reset(true);
        let maxDx = 0, maxDht = 0, cycles = 0;
        for (let i = 0; i < refTicks; i++) {
          if (i > 0 && i % every === 0) {
            const st = env.saveState();
            for (let s = 0; s < 15; s++) env.step((i + s) % 9);
            env.loadState(st);
            cycles++;
          }
          env.step(actions[i]);
          const dx = Math.abs(env.torso.getWorldCenter().x - refX[i]);
          const dht = Math.abs(env.head.m_torque - refHt[i]);
          if (dx > maxDx) maxDx = dx;
          if (dht > maxDht) maxDht = dht;
        }
        return { refTicks, cycles, maxDx, maxDht };
      };

      self.onmessage = function(ev) {
        const msg = ev.data;
        if (msg.type === 'loadModule') {
          try {
            const fn = new Function('self', 'env', msg.source);
            fn(self, env);
            self.postMessage({ id: msg.id, ok: true });
          } catch (err) {
            self.postMessage({ id: msg.id, ok: false, error: String(err && err.stack || err) });
          }
          return;
        }
        if (msg.type === 'run') {
          try {
            const handler = self.HANDLERS[msg.handler];
            if (!handler) throw new Error('Unknown worker handler: ' + msg.handler);
            const res = handler(msg.arg, env, self);
            self.postMessage({ id: msg.id, ok: true, result: res });
          } catch (err) {
            self.postMessage({ id: msg.id, ok: false, error: String(err && err.stack || err) });
          }
        }
      };
      self.postMessage({ type: 'ready' });
    `;

    const indexHtml = `<!doctype html><html><head><meta charset="utf-8"></head><body>
    <script>
      window.__pool = {
        workers: [],
        ready: false,
        nextMsgId: 1,
        callbacks: new Map(),

        async init(n) {
          const promises = [];
          for (let i = 0; i < n; i++) {
            const w = new Worker('/worker.js');
            this.workers.push(w);
            promises.push(new Promise((resolve, reject) => {
              w.onerror = (e) => reject(new Error('Worker ' + i + ' error: ' + e.message));
              const onFirst = (ev) => {
                if (ev.data && ev.data.type === 'ready') {
                  w.removeEventListener('message', onFirst);
                  w.addEventListener('message', (mev) => this._onWorkerMsg(mev.data));
                  resolve();
                }
              };
              w.addEventListener('message', onFirst);
            }));
          }
          await Promise.all(promises);
          this.ready = true;
          return { workers: n, ua: navigator.userAgent };
        },

        _onWorkerMsg(data) {
          const cb = this.callbacks.get(data.id);
          if (!cb) return;
          this.callbacks.delete(data.id);
          if (data.ok) cb.resolve(data.result);
          else cb.reject(new Error(data.error));
        },

        callWorker(wIdx, msg) {
          const id = this.nextMsgId++;
          msg.id = id;
          return new Promise((resolve, reject) => {
            this.callbacks.set(id, { resolve, reject });
            this.workers[wIdx].postMessage(msg);
          });
        },

        async broadcastModule(source) {
          await Promise.all(this.workers.map((_, i) => this.callWorker(i, { type: 'loadModule', source })));
          return true;
        },

        async mapTasks(handler, tasks) {
          const results = new Array(tasks.length);
          let nextIdx = 0;
          const runLoop = async (wIdx) => {
            while (true) {
              const myIdx = nextIdx++;
              if (myIdx >= tasks.length) break;
              results[myIdx] = await this.callWorker(wIdx, {
                type: 'run',
                handler,
                arg: tasks[myIdx]
              });
            }
          };
          const runners = [];
          const active = Math.min(this.workers.length, tasks.length);
          for (let i = 0; i < active; i++) runners.push(runLoop(i));
          await Promise.all(runners);
          return results;
        }
      };
    </script>
    </body></html>`;

    return { engineJs, envJs, workerJs, indexHtml };
  }

  async start() {
    const assets = this._buildAssets();
    this._httpPort = await getFreePort();
    this._cdpPort = await getFreePort();

    this.server = http.createServer((req, res) => {
      if (req.url === '/qwop_engine.js') {
        res.writeHead(200, { 'Content-Type': 'application/javascript' });
        res.end(assets.engineJs);
      } else if (req.url === '/qwop_env.js') {
        res.writeHead(200, { 'Content-Type': 'application/javascript' });
        res.end(assets.envJs);
      } else if (req.url === '/worker.js') {
        res.writeHead(200, { 'Content-Type': 'application/javascript' });
        res.end(assets.workerJs);
      } else {
        res.writeHead(200, { 'Content-Type': 'text/html' });
        res.end(assets.indexHtml);
      }
    });
    await new Promise(r => this.server.listen(this._httpPort, '127.0.0.1', r));

    this.udd = `/tmp/qwop-pool-${Date.now()}-${Math.floor(Math.random() * 1e6)}`;
    this.chrome = spawn('/usr/bin/google-chrome', [
      '--headless=new',
      '--no-sandbox',
      '--disable-gpu-sandbox',
      '--disable-background-timer-throttling',
      '--disable-renderer-backgrounding',
      '--disable-backgrounding-occluded-windows',
      '--js-flags=--max-old-space-size=4096',
      `--remote-debugging-port=${this._cdpPort}`,
      `--user-data-dir=${this.udd}`,
      `http://127.0.0.1:${this._httpPort}/`,
    ], { stdio: 'ignore' });

    let target = null;
    for (let i = 0; i < 60; i++) {
      await new Promise(r => setTimeout(r, 150));
      try {
        const list = await (await fetch(`http://127.0.0.1:${this._cdpPort}/json`)).json();
        target = list.find(t => t.type === 'page' && t.url.includes(`127.0.0.1:${this._httpPort}`));
        if (target) break;
      } catch {}
    }
    if (!target) {
      await this.close();
      throw new Error('Headless Chrome failed to launch for ChromePool');
    }

    this.ws = new WebSocket(target.webSocketDebuggerUrl);
    await new Promise((res, rej) => {
      this.ws.addEventListener('open', res);
      this.ws.addEventListener('error', rej);
    });
    this.ws.addEventListener('message', (ev) => {
      const m = JSON.parse(ev.data);
      if (m.id && this._pending.has(m.id)) {
        const p = this._pending.get(m.id);
        this._pending.delete(m.id);
        if (m.error) p.rej(new Error(m.error.message || JSON.stringify(m.error)));
        else p.res(m.result);
      } else if (m.method === 'Runtime.consoleAPICalled' && !this.quiet) {
        const txt = (m.params.args || []).map(a => a.value !== undefined ? a.value : (a.description || '')).join(' ');
        console.log('[ChromePool]', txt);
      }
    });

    await this._send('Runtime.enable');
    for (let i = 0; i < 60; i++) {
      const ready = await this.evalAsync(`typeof window.__pool !== 'undefined'`);
      if (ready) break;
      await new Promise(r => setTimeout(r, 100));
    }
    const info = await this.evalAsync(`window.__pool.init(${this.numWorkers})`);
    return info;
  }

  _send(method, params = {}) {
    const id = ++this._cdpId;
    return new Promise((res, rej) => {
      this._pending.set(id, { res, rej });
      this.ws.send(JSON.stringify({ id, method, params }));
    });
  }

  async evalAsync(expression) {
    const out = await this._send('Runtime.evaluate', {
      expression,
      awaitPromise: true,
      returnByValue: true,
    });
    if (out.exceptionDetails) {
      const desc = out.exceptionDetails.exception?.description || out.exceptionDetails.text || 'Chrome eval exception';
      throw new Error(desc);
    }
    return out.result ? out.result.value : undefined;
  }

  async loadWorkerModule(jsSource) {
    const expr = `window.__pool.broadcastModule(${JSON.stringify(jsSource)})`;
    return this.evalAsync(expr);
  }

  async mapTasks(handler, tasks) {
    const expr = `window.__pool.mapTasks(${JSON.stringify(handler)}, ${JSON.stringify(tasks)})`;
    return this.evalAsync(expr);
  }

  async runInPage(asyncFnSource, arg = {}) {
    const expr = `(${asyncFnSource})(window.__pool, ${JSON.stringify(arg)})`;
    return this.evalAsync(expr);
  }

  async replay(actions, traceEvery = 0) {
    const [res] = await this.mapTasks('__replay', [{ actions, traceEvery }]);
    return res;
  }

  async close() {
    try { if (this.ws) this.ws.close(); } catch {}
    try { if (this.chrome) this.chrome.kill('SIGKILL'); } catch {}
    try { if (this.server) this.server.close(); } catch {}
    if (this.udd) {
      try { fs.rmSync(this.udd, { recursive: true, force: true }); } catch {}
    }
  }
}

module.exports = { ChromePool, EXPECTED_QWOP_SHA256 };
