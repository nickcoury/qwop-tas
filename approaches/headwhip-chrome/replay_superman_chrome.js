'use strict';

const http = require('http');
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { spawn, execFileSync } = require('child_process');
const { ACTION_KEYS } = require('./qwop_env');

const GAME_DIR = path.resolve(__dirname, '../game');
const EXPECTED_SHA256 = 'da9b65116d3a2ce36e8a6617ae2c9d16da8519b9ed38ae3d4ff31d7cef5b1e21';

function verifyUnmodifiedGame() {
  const buf = fs.readFileSync(path.join(GAME_DIR, 'QWOP.min.js'));
  const hash = crypto.createHash('sha256').update(buf).digest('hex');
  if (hash !== EXPECTED_SHA256) {
    throw new Error(`QWOP.min.js hash mismatch! Got ${hash}, expected ${EXPECTED_SHA256}`);
  }
  console.log(`[Verify] game/QWOP.min.js SHA-256 verified unmodified: ${hash}`);
}

function startServer(port) {
  const mime = {
    '.html': 'text/html',
    '.js': 'application/javascript',
    '.parcel': 'application/octet-stream',
    '.png': 'image/png',
    '.jpg': 'image/jpeg',
    '.css': 'text/css',
  };
  return new Promise((resolve) => {
    const server = http.createServer((req, res) => {
      const rel = req.url.split('?')[0].replace(/^\/+/, '') || 'Athletics.html';
      const full = path.join(GAME_DIR, rel);
      if (fs.existsSync(full) && fs.statSync(full).isFile()) {
        res.writeHead(200, { 'Content-Type': mime[path.extname(full)] || 'application/octet-stream' });
        fs.createReadStream(full).pipe(res);
      } else {
        res.writeHead(404);
        res.end('Not found');
      }
    });
    server.listen(port, '127.0.0.1', () => resolve(server));
  });
}

class CDPClient {
  constructor(wsUrl) {
    this.ws = new WebSocket(wsUrl);
    this.id = 0;
    this.pending = new Map();
    this.ready = new Promise((res, rej) => {
      this.ws.addEventListener('open', res);
      this.ws.addEventListener('error', rej);
    });
    this.ws.addEventListener('message', (ev) => {
      const msg = JSON.parse(ev.data);
      if (msg.id && this.pending.has(msg.id)) {
        const { resolve, reject } = this.pending.get(msg.id);
        this.pending.delete(msg.id);
        if (msg.error) reject(new Error(msg.error.message));
        else resolve(msg.result);
      }
    });
  }
  send(method, params = {}) {
    const id = ++this.id;
    return new Promise((resolve, reject) => {
      this.pending.set(id, { resolve, reject });
      this.ws.send(JSON.stringify({ id, method, params }));
    });
  }
  close() { this.ws.close(); }
}

const KEY_INFO = {
  Q: { key: 'q', code: 'KeyQ', windowsVirtualKeyCode: 81 },
  W: { key: 'w', code: 'KeyW', windowsVirtualKeyCode: 87 },
  O: { key: 'o', code: 'KeyO', windowsVirtualKeyCode: 79 },
  P: { key: 'p', code: 'KeyP', windowsVirtualKeyCode: 80 },
};

// Standard libTAS-style deterministic 30Hz browser frame-clock harness:
// Does NOT touch or modify QWOP.min.js at all.
// During built-in '?' Help/Pause waits, advances virtual clock by 7 * frame_time (233.33333333333331ms < max_frame_time=250ms)
// per rAF so AppFixedTimestep runs EXACTLY 7 unmodified Main.update() calls per rAF (and rem * frame_time for remainder).
const TAS_CLOCK_HARNESS = `
(() => {
  const realRAF = window.requestAnimationFrame.bind(window);
  const realPerfNow = performance.now.bind(performance);
  let tasMode = false;
  let fakeNow = 0;
  let queued = [];
  let nextId = 1;
  const FT_MS = 0.03333333333333333 * 1000; // exact match to m.core.frame_time = 0.03333333333333333
  const BURST7_MS = 7 * FT_MS;              // 233.33333333333331ms < max_frame_time (250ms) -> exact 7 updates/rAF!

  performance.now = function() {
    return tasMode ? fakeNow : realPerfNow();
  };
  window.requestAnimationFrame = function(cb) {
    if (!tasMode) return realRAF(cb);
    const id = nextId++;
    queued.push({ id, cb });
    return id;
  };
  window.__enableTasClock = function() {
    fakeNow = realPerfNow();
    tasMode = true;
    return fakeNow;
  };
  window.__tasStepFrame = function(dtMs) {
    fakeNow += dtMs;
    const toRun = queued;
    queued = [];
    for (let i = 0; i < toRun.length; i++) {
      toRun[i].cb(fakeNow);
    }
    return toRun.length;
  };
  window.__tasBurstPause = function(nFrames) {
    let rem = nFrames;
    while (rem >= 7) {
      window.__tasStepFrame(BURST7_MS);
      rem -= 7;
    }
    if (rem > 0) {
      window.__tasStepFrame(rem * FT_MS);
    }
    return nFrames;
  };
})();
`;

async function main() {
  const runFile = process.argv[2];
  const outDir = process.argv[3] || 'verification/superman_sub20';
  const recordVideo = process.argv[4] !== 'novideo';
  if (!runFile) {
    console.error('Usage: node scripts/replay_superman_chrome.js <run.json> [outDir] [video|novideo]');
    process.exit(1);
  }

  verifyUnmodifiedGame();
  const data = JSON.parse(fs.readFileSync(runFile, 'utf8'));
  const events = data.events;
  const totalPauseFrames = events.reduce((s, e) => s + (e.N || 0), 0);
  const pauseCount = events.filter(e => e.N > 0).length;
  console.log(`[Replay] Loaded ${events.length} gameplay ticks (${((events.length + 1) / 30).toFixed(3)}s IGT) + ${pauseCount} '?' pauses (${totalPauseFrames.toLocaleString()} paused frames) from ${runFile}`);

  const hurdleTick = (typeof data.hurdleTick === 'number' && data.hurdleTick > 0) ? data.hurdleTick - 2 : Math.floor(events.length / 2);
  const midTick = Math.floor(events.length * 0.35);

  fs.mkdirSync(outDir, { recursive: true });
  const framesDir = path.join(outDir, 'frames');
  if (recordVideo) {
    fs.rmSync(framesDir, { recursive: true, force: true });
    fs.mkdirSync(framesDir, { recursive: true });
  }

  const port = 8779;
  const cdpPort = 9237;
  const server = await startServer(port);
  const userDataDir = `/tmp/qwop-sub20-verify-${Date.now()}`;
  const chrome = spawn('/usr/bin/google-chrome', [
    '--headless=new', '--no-sandbox',
    `--remote-debugging-port=${cdpPort}`,
    `--user-data-dir=${userDataDir}`,
    '--window-size=900,800',
    '--autoplay-policy=no-user-gesture-required',
    '--use-gl=angle', '--use-angle=vulkan', '--enable-features=Vulkan',
    '--ignore-gpu-blocklist', '--disable-gpu-vsync', '--disable-frame-rate-limit',
    'about:blank',
  ], { stdio: 'ignore' });

  let cdp = null;
  try {
    let target = null;
    for (let i = 0; i < 40; i++) {
      await new Promise(r => setTimeout(r, 250));
      try {
        const list = await (await fetch(`http://127.0.0.1:${cdpPort}/json`)).json();
        target = list.find(t => t.type === 'page');
        if (target) break;
      } catch {}
    }
    if (!target) throw new Error('Chrome CDP failed to start');

    cdp = new CDPClient(target.webSocketDebuggerUrl);
    await cdp.ready;
    await cdp.send('Runtime.enable');
    await cdp.send('Page.enable');

    await cdp.send('Page.addScriptToEvaluateOnNewDocument', { source: TAS_CLOCK_HARNESS });
    await cdp.send('Page.navigate', { url: `http://localhost:${port}/Athletics.html` });

    let rect = null;
    for (let i = 0; i < 60; i++) {
      await new Promise(r => setTimeout(r, 200));
      const res = await cdp.send('Runtime.evaluate', {
        expression: `(() => {
          const c = document.getElementById('window1');
          if (!c || c.width !== 640) return null;
          c.scrollIntoView({ block: 'center' });
          return c.getBoundingClientRect().toJSON();
        })()`,
        returnByValue: true,
      });
      if (res.result.value) { rect = res.result.value; break; }
    }
    if (!rect) throw new Error('Canvas did not load');
    await new Promise(r => setTimeout(r, 1500));

    rect = (await cdp.send('Runtime.evaluate', {
      expression: `(() => { const c = document.getElementById('window1'); c.scrollIntoView({ block: 'center' }); return c.getBoundingClientRect().toJSON(); })()`,
      returnByValue: true,
    })).result.value;
    const clip = { x: rect.x, y: rect.y, width: 640, height: 400, scale: 1 };

    // Engage deterministic 30Hz TAS clock
    await cdp.send('Runtime.evaluate', { expression: `window.__enableTasClock()`, returnByValue: true });
    await new Promise(r => setTimeout(r, 60));

    // Center Snow's AppFixedTimestep overflow near 16.67ms BEFORE firstClick so m_world.step() has NEVER run before R!
    await cdp.send('Runtime.evaluate', { expression: `window.__tasStepFrame(40); window.__tasStepFrame(40); window.__tasStepFrame(16.666666666666668);`, returnByValue: true });

    // Genuine CDP mouse click on canvas center to dismiss intro screen
    const clickAt = async (cx, cy) => {
      await cdp.send('Input.dispatchMouseEvent', { type: 'mousePressed', x: rect.x + cx, y: rect.y + cy, button: 'left', clickCount: 1 });
      await cdp.send('Input.dispatchMouseEvent', { type: 'mouseReleased', x: rect.x + cx, y: rect.y + cy, button: 'left', clickCount: 1 });
    };
    await clickAt(320, 200);

    // Genuine CDP 'R' key press for 100% clean in-game reset (calls Main.reset() -> update(1/30) once)
    await cdp.send('Input.dispatchKeyEvent', { type: 'keyDown', key: 'r', code: 'KeyR', windowsVirtualKeyCode: 82 });
    await cdp.send('Input.dispatchKeyEvent', { type: 'keyUp', key: 'r', code: 'KeyR', windowsVirtualKeyCode: 82 });

    const FT_MS = 0.03333333333333333 * 1000;
    let held = { Q: false, W: false, O: false, P: false };
    const setAction = async (act) => {
      const want = ACTION_KEYS[act];
      for (const k of ['Q', 'W', 'O', 'P']) {
        if (want[k] && !held[k]) {
          await cdp.send('Input.dispatchKeyEvent', { type: 'keyDown', ...KEY_INFO[k] });
          held[k] = true;
        } else if (!want[k] && held[k]) {
          await cdp.send('Input.dispatchKeyEvent', { type: 'keyUp', ...KEY_INFO[k] });
          held[k] = false;
        }
      }
    };

    const keyShots = new Set([0, midTick, hurdleTick, Math.max(0, events.length - 1)]);
    let frameNum = 0;
    let donePause = 0;
    const tStart = Date.now();

    for (let i = 0; i < events.length; i++) {
      const ev = events[i];

      // If N > 0: click built-in '?' Help button (top-left), wait exact N fixed-timestep updates (scoreTime frozen!), click canvas center to resume!
      if (ev.N > 0) {
        await clickAt(16, 18);
        // Step in chunks of <= 140,000 frames (~20s) to keep CDP responsive
        let rem = ev.N;
        while (rem > 0) {
          const chunk = Math.min(rem, 140000);
          await cdp.send('Runtime.evaluate', { expression: `window.__tasBurstPause(${chunk})`, returnByValue: true });
          rem -= chunk;
          donePause += chunk;
        }
        await clickAt(320, 200);
      }

      // Set Q/W/O/P inputs and step 1 exact unpaused gameplay frame (1/30s IGT)
      await setAction(ev.act);
      await cdp.send('Runtime.evaluate', { expression: `window.__tasStepFrame(${FT_MS})`, returnByValue: true });

      if (recordVideo || keyShots.has(i)) {
        const shot = await cdp.send('Page.captureScreenshot', { format: 'png', clip });
        const buf = Buffer.from(shot.data, 'base64');
        if (recordVideo) {
          fs.writeFileSync(path.join(framesDir, `frame_${String(frameNum).padStart(5, '0')}.png`), buf);
        }
        if (i === 0) fs.writeFileSync(path.join(outDir, 'shot_start.png'), buf);
        if (i === midTick) fs.writeFileSync(path.join(outDir, 'shot_midflight.png'), buf);
        if (i === hurdleTick) fs.writeFileSync(path.join(outDir, 'shot_hurdle.png'), buf);
        frameNum++;
      }

      if ((i + 1) % 50 === 0 || i === events.length - 1) {
        const el = (Date.now() - tStart) / 1000;
        const rate = donePause / Math.max(0.1, el);
        const eta = (totalPauseFrames - donePause) / Math.max(1, rate);
        console.log(`[Replay] tick ${i + 1}/${events.length} | pauses ${(donePause/1e6).toFixed(2)}M/${(totalPauseFrames/1e6).toFixed(2)}M | elapsed ${el.toFixed(1)}s | rate ${rate.toFixed(0)} f/s | ETA ${eta.toFixed(0)}s`);
      }
    }

    // Release keys and step 2 frames so the victory banner ("NATIONAL HERO") renders cleanly
    await setAction(0);
    await cdp.send('Runtime.evaluate', { expression: `window.__tasStepFrame(${FT_MS}); window.__tasStepFrame(${FT_MS});`, returnByValue: true });
    const finalShot = Buffer.from((await cdp.send('Page.captureScreenshot', { format: 'png', clip })).data, 'base64');
    fs.writeFileSync(path.join(outDir, 'shot_finish.png'), finalShot);

    if (recordVideo) {
      for (let k = 0; k < 75; k++) {
        fs.writeFileSync(path.join(framesDir, `frame_${String(frameNum++).padStart(5, '0')}.png`), finalShot);
      }
      const mp4Path = path.join(outDir, 'qwop_tas_sub20.mp4');
      execFileSync('/usr/bin/ffmpeg', [
        '-y', '-framerate', '30',
        '-i', path.join(framesDir, 'frame_%05d.png'),
        '-c:v', 'libx264', '-pix_fmt', 'yuv420p', '-crf', '18',
        mp4Path,
      ], { stdio: 'inherit' });
      console.log(`[Video] Saved ${mp4Path}`);
    }
    console.log(`[Verify] Saved finish screenshot to ${path.join(outDir, 'shot_finish.png')} (total wall ${((Date.now()-tStart)/1000).toFixed(1)}s)`);
  } finally {
    if (cdp) cdp.close();
    chrome.kill('SIGKILL');
    server.close();
    fs.rmSync(userDataDir, { recursive: true, force: true });
  }
}

main().catch((err) => { console.error(err); process.exit(1); });
