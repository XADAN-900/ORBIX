/* ORBIX — yerleşik uygulamalar */
'use strict';
const Apps = {};
const fmtSize = n => n < 1024 ? n + ' B' : n < 1048576 ? (n / 1024).toFixed(1) + ' KB' : n < 1073741824 ? (n / 1048576).toFixed(1) + ' MB' : (n / 1073741824).toFixed(1) + ' GB';
const extOf = n => (n.includes('.') ? n.split('.').pop().toLowerCase() : '');
const IMG_EXT = ['png', 'jpg', 'jpeg', 'gif', 'webp', 'svg', 'bmp'];
const TXT_EXT = ['txt', 'md', 'json', 'js', 'css', 'html', 'py', 'sh', 'log', 'conf', 'ini', 'yml', 'yaml', 'csv', 'xml', 'c', 'h', 'rs', 'go', 'toml', ''];

/* ================= Dosyalar ================= */
Apps.files = {
  name: T("Files"), w: 860, h: 540,
  create(c) {
    const home = API.real ? API.info.home : DemoFS.home;
    let path = c.opts.path || home, hist = [path], hi = 0, view = 'grid', sel = null;
    const dirs = (API.real && API.info.dirs) || { desk: home + '/Desktop', doc: home + '/Documents', down: home + '/Downloads', img: home + '/Pictures' };
    const places = [['home', T("Home"), home], ['desk', T("Desktop"), dirs.desk], ['doc', T("Documents"), dirs.doc], ['down', T("Downloads"), dirs.down], ['img', T("Pictures"), dirs.img]].filter(p => p[2]);
    c.el.innerHTML = `<div class="row"><div class="app-side"><h4>${T("Places")}</h4>${places.map(p => `<div class="si2" data-p="${esc(p[2])}">${Ico.glyph(p[0])}<span>${p[1]}</span></div>`).join('')}<div class="si2" data-p="/">${Ico.glyph('files')}<span>${T("Computer")}</span></div><h4>${T("Devices")}</h4><div class="devs"></div></div>
    <div class="col"><div class="toolbar"><button class="btn ic" data-a="back">${Ico.glyph('back')}</button><button class="btn ic" data-a="fwd">${Ico.glyph('fwd')}</button><button class="btn ic" data-a="up">${Ico.glyph('up')}</button><input class="field path"><button class="btn ic" data-a="new" title="${T("New folder")}">${Ico.glyph('plus')}</button><button class="btn ic" data-a="view">${Ico.glyph('list')}</button></div><div class="files"></div><div class="statusbar"></div></div></div>`;
    const grid = $('.files', c.el), pathIn = $('.path', c.el), st = $('.statusbar', c.el);
    const join = (a, b) => (a === '/' ? '' : a) + '/' + b;
    async function list(p) { return API.real ? (await API.call('/api/fs/list?path=' + encodeURIComponent(p))).items : DemoFS.list(p); }
    async function go(p, push = true) {
      try {
        const items = await list(p); path = p; pathIn.value = p;
        if (push) { hist = hist.slice(0, hi + 1); hist.push(p); hi = hist.length - 1; }
        items.sort((a, b) => (b.dir - a.dir) || a.name.localeCompare(b.name, LOCALE));
        grid.classList.remove('swap'); grid.innerHTML = ''; sel = null;
        items.forEach((it, i) => {
          const d = el('div', 'fi'); if (i < 24) d.style.animation = `laIn .3s ${i * 10}ms var(--ease) both`;
          d.innerHTML = (it.dir ? Ico.folder : IMG_EXT.includes(extOf(it.name)) && API.real ? `<img src="${API.rawUrl(join(p, it.name))}" style="width:50px;height:50px;object-fit:cover;border-radius:6px">` : Ico.file(extOf(it.name))) + `<span></span>`;
          $('span', d).textContent = it.name; d.dataset.n = it.name; d.dataset.dir = it.dir ? 1 : '';
          d.onclick = () => { $$('.fi.sel', grid).forEach(x => x.classList.remove('sel')); d.classList.add('sel'); sel = it; };
          d.ondblclick = () => open(it);
          d.oncontextmenu = ev => { ev.preventDefault(); ev.stopPropagation(); d.click(); Menu.show(ev.clientX, ev.clientY, [{ label: T("Open"), fn: () => open(it) }, '-', { label: T("Rename"), fn: () => rename(it) }, { label: T("Move to trash"), fn: () => del(it) }]); };
          grid.appendChild(d);
        });
        st.textContent = `${items.length}${T(" items")}`;
        $$('.si2', c.el).forEach(s => s.classList.toggle('on', s.dataset.p === p));
        $('[data-a=back]', c.el).disabled = hi <= 0; $('[data-a=fwd]', c.el).disabled = hi >= hist.length - 1;
        c.setTitle(T("Files") + " — " + (p.split('/').pop() || T("Computer")));
      } catch (e) { st.textContent = T("Could not open") + ": " + (e.message || e).toString().slice(0, 80); if (push) pathIn.value = path; }
    }
    function open(it) {
      const p = join(path, it.name);
      if (it.dir) return go(p);
      const x = extOf(it.name);
      if (IMG_EXT.includes(x) && API.real) { const v = el('div', 'imgview', `<img src="${API.rawUrl(p)}">`); v.onclick = () => v.remove(); c.el.appendChild(v); return; }
      if (TXT_EXT.includes(x)) return WM.open('notes', { file: p });
      if (API.real) API.call('/api/open', { path: p }); else notify(T("Demo mode"), T("On a real system this file opens in its default app."));
    }
    async function rename(it) { const nn = prompt(T("New name"), it.name); if (!nn || nn === it.name) return; if (API.real) await API.call('/api/fs/rename', { path: join(path, it.name), to: join(path, nn) }); else { const t = DemoFS.tree[path]; t[t.indexOf(it.name)] = nn; } go(path, false); }
    async function del(it) { if (API.real) await API.call('/api/fs/trash', { path: join(path, it.name) }); else { const t = DemoFS.tree[path]; t.splice(t.indexOf(it.name), 1); } go(path, false); notify(T("Moved to trash"), it.name, Ico.app('trash')); }
    async function mk() { const n = prompt(T("Folder name"), T("New folder")); if (!n) return; if (API.real) await API.call('/api/fs/mkdir', { path: join(path, n) }); else { DemoFS.tree[path].push(n); DemoFS.tree[join(path, n)] = []; } go(path, false); }
    async function devs() {
      let list = []; try { list = await API.net('disks'); } catch (e) {}
      const box = $('.devs', c.el); if (!box) return; box.innerHTML = '';
      if (!list.length) box.innerHTML = '<div class="muted" style="padding:4px 10px;font-size:12px">' + T("No devices") + '</div>';
      list.forEach(d => {
        const r = el('div', 'dev' + (d.mount && d.mount === path ? ' on' : ''), Ico.glyph('disk') + '<span></span>' + (d.removable ? `<i class="ej" title="${T("Eject safely")}">${Ico.glyph('eject')}</i>` : ''));
        $('span', r).textContent = d.name; r.title = d.path + ' · ' + fmtSize(d.size) + ' · ' + d.fstype;
        r.onclick = async e => {
          if (e.target.closest('.ej')) { try { await API.net('disks/unmount', { path: d.path, eject: true }); notify(T("Safely ejected"), d.name, Ico.app('files')); } catch (err) { notify(T("Could not eject"), err.message); } return devs(); }
          try { const m = d.mount || (await API.net('disks/mount', { path: d.path })).mount; if (m) { go(m); devs(); } } catch (err) { notify(T("Could not mount"), err.message); }
        };
        box.appendChild(r);
      });
    }
    c.onDisks = () => devs(); document.addEventListener('orbix:disks', c.onDisks); devs();
    c.el.addEventListener('click', e => {
      const s = e.target.closest('.si2'); if (s) return go(s.dataset.p);
      const b = e.target.closest('[data-a]'); if (!b) return;
      ({ back: () => { if (hi > 0) go(hist[--hi], false); }, fwd: () => { if (hi < hist.length - 1) go(hist[++hi], false); }, up: () => go(path.replace(/\/[^/]+\/?$/, '') || '/'), new: mk, view: () => { view = view === 'grid' ? 'list' : 'grid'; grid.classList.toggle('list', view === 'list'); } })[b.dataset.a]();
    });
    pathIn.onkeydown = e => { e.stopPropagation(); if (e.key === 'Enter') go(pathIn.value || '/'); };
    grid.oncontextmenu = e => { e.preventDefault(); Menu.show(e.clientX, e.clientY, [{ label: T("New folder"), fn: mk }, { label: T("Refresh"), fn: () => go(path, false) }]); };
    go(path, false); hist = [path];
  }
};

Apps.files.destroy = c => document.removeEventListener('orbix:disks', c.onDisks);

/* ================= Terminal ================= */
Apps.terminal = {
  name: T("Terminal"), w: 780, h: 480,
  async create(c) {
    c.el.innerHTML = '<div class="term"></div>'; const host = $('.term', c.el);
    await Apps.terminal.lib();
    const t = new Terminal({ fontFamily: '"JetBrains Mono","DejaVu Sans Mono",monospace', fontSize: 14, cursorBlink: true, allowTransparency: true, theme: { background: 'rgba(0,0,0,0)', foreground: '#e6e9f2', cursor: '#7fb2ff', selectionBackground: '#3a5aa0' } });
    const fit = new FitAddon.FitAddon(); t.loadAddon(fit); t.open(host);
    const doFit = () => { try { fit.fit(); if (c.tid) API.call('/api/term/resize', { id: c.tid, cols: t.cols, rows: t.rows }); } catch (e) {} };
    let ft; c.ro = new ResizeObserver(() => { clearTimeout(ft); ft = setTimeout(doFit, 60); }); c.ro.observe(host); setTimeout(() => { doFit(); t.focus(); }, 60);
    c.win.el.addEventListener('pointerdown', () => t.focus());
    c.t = t;
    if (API.real) {
      const r = await API.call('/api/term/open', { cols: t.cols, rows: t.rows, cwd: c.opts.cwd, app: c.opts.app }); c.tid = r.id; c.alive = true;
      c.ws = API.ws('ch=term&id=' + c.tid, d => t.write(d), () => { if (c.alive) { c.alive = false; c.close(); } });
      t.onData(d => c.ws.readyState === 1 && c.ws.send(d));
    } else Apps.terminal.demo(t, c);
  },
  destroy(c) { c.alive = false; c.ws && c.ws.close(); c.ro && c.ro.disconnect(); if (c.tid) API.call('/api/term/close', { id: c.tid }).catch(() => {}); c.t && c.t.dispose(); },
  onresize() {},
  _p: null,
  lib() {
    if (Apps.terminal._p) return Apps.terminal._p;
    const ld = (tag, attrs) => new Promise(r => { const e = document.createElement(tag); Object.assign(e, attrs); e.onload = r; document.head.appendChild(e); });
    return Apps.terminal._p = (async () => { await ld('link', { rel: 'stylesheet', href: 'vendor/xterm.css' }); await ld('script', { src: 'vendor/xterm.js' }); await ld('script', { src: 'vendor/addon-fit.js' }); })();
  },
  demo(t, c) {
    let line = '', cwd = '~';
    const P = () => t.write(`\x1b[1;32morbix@demo\x1b[0m:\x1b[1;34m${cwd}\x1b[0m$ `);
    t.writeln('\x1b[1;36mORBIX OS\x1b[0m demo terminal — a full shell on a real system.'); t.writeln('Try: help, neofetch, date, ls, orb, clear\r\n'); P();
    const run = cmd => {
      const [a] = cmd.trim().split(/\s+/);
      const o = { help: 'help neofetch date ls whoami uname orb clear', whoami: 'orbix', date: new Date().toString(), uname: 'Linux orbix 6.12 x86_64 ORBIX/Debian', ls: 'Desktop  Documents  Downloads  Music  Pictures  Notes.txt', orb: 'orb install|remove|search|update|upgrade  (on top of Debian apt)' }[a];
      if (a === 'clear') return t.clear();
      if (a === 'neofetch') return t.write(['\x1b[1;36m   ▄▄████▄▄     \x1b[0morbix@demo', '\x1b[1;36m  ████████████  \x1b[0m------------', '\x1b[1;36m ██████████████ \x1b[0mOS: ORBIX OS (' + T("based on Debian") + ')', '\x1b[1;36m  ████████████  \x1b[0mShell: ORBIX Aero', '\x1b[1;36m   ▀▀████▀▀     \x1b[0mRAM: low'].join('\r\n') + '\r\n');
      if (cmd.trim()) t.write(o ? o.replace(/\n/g, '\r\n') + '\r\n' : `bash: ${a}: command not found (demo)\r\n`);
    };
    t.onData(d => { for (const ch of d) { if (ch === '\r') { t.write('\r\n'); run(line); line = ''; P(); } else if (ch === '\x7f') { if (line) { line = line.slice(0, -1); t.write('\b \b'); } } else if (ch >= ' ') { line += ch; t.write(ch); } } });
  }
};

/* ================= Notlar ================= */
Apps.notes = {
  name: T("Notes"), w: 720, h: 500,
  async create(c) {
    const file = c.opts.file;
    if (file) {
      c.el.innerHTML = `<div class="toolbar"><span style="color:var(--fg2)" class="fp"></span><span style="flex:1"></span><button class="btn pri" data-a="save">${T("Save")}</button></div><textarea class="ed mono" spellcheck="false"></textarea>`;
      const ta = $('textarea', c.el); $('.fp', c.el).textContent = file; c.setTitle(file.split('/').pop());
      try { ta.value = API.real ? (await API.call('/api/fs/read?path=' + encodeURIComponent(file))).text : (DemoFS.files[file] || ''); } catch (e) { ta.value = T("[could not read] ") + e.message; }
      const save = async () => { try { if (API.real) await API.call('/api/fs/write', { path: file, text: ta.value }); else DemoFS.files[file] = ta.value; notify(T("Saved"), file.split('/').pop(), Ico.app('notes')); } catch (e) { notify(T("Could not save"), e.message); } };
      $('[data-a=save]', c.el).onclick = save; ta.onkeydown = e => { e.stopPropagation(); if ((e.ctrlKey || e.metaKey) && e.key === 's') { e.preventDefault(); save(); } }; return;
    }
    let notes; try { notes = JSON.parse(localStorage.getItem('orbix.notes') || 'null'); } catch (e) {}
    if (!notes || !notes.length) notes = [{ id: 1, t: T("Welcome"), b: T("ORBIX Notes.\nEverything you type is saved automatically.") }];
    let cur = notes[0].id;
    c.el.innerHTML = `<div class="row"><div class="app-side" style="width:200px"><div class="toolbar" style="padding:0 0 8px;border:0"><button class="btn pri" style="flex:1" data-a="add">${T("+ New note")}</button></div><div class="nl"></div></div><textarea class="ed" spellcheck="false" placeholder="${T("Write something…")}"></textarea></div>`;
    const ta = $('textarea', c.el), nl = $('.nl', c.el);
    const persist = () => { try { localStorage.setItem('orbix.notes', JSON.stringify(notes)); } catch (e) {} };
    const draw = () => { nl.innerHTML = ''; notes.forEach(n => { const d = el('div', 'si2' + (n.id === cur ? ' on' : '')); d.innerHTML = `${Ico.glyph('doc')}<span style="overflow:hidden;text-overflow:ellipsis;white-space:nowrap"></span>`; $('span', d).textContent = n.t || T("Untitled"); d.onclick = () => { cur = n.id; ta.value = n.b; draw(); }; d.oncontextmenu = ev => { ev.preventDefault(); Menu.show(ev.clientX, ev.clientY, [{ label: T("Delete"), fn: () => { notes = notes.filter(x => x.id !== n.id); if (!notes.length) notes = [{ id: Date.now(), t: '', b: '' }]; cur = notes[0].id; ta.value = notes[0].b; persist(); draw(); } }]); }; nl.appendChild(d); }); };
    ta.value = notes[0].b; draw();
    ta.oninput = () => { const n = notes.find(x => x.id === cur); n.b = ta.value; n.t = ta.value.split('\n')[0].slice(0, 40); persist(); draw(); };
    ta.onkeydown = e => e.stopPropagation();
    $('[data-a=add]', c.el).onclick = () => { const n = { id: Date.now(), t: '', b: '' }; notes.unshift(n); cur = n.id; ta.value = ''; persist(); draw(); ta.focus(); };
  }
};

/* ================= Hesap makinesi ================= */
Apps.calc = {
  name: T("Calculator"), w: 330, h: 490, single: true,
  create(c) {
    const keys = ['C', '±', '%', '÷', 7, 8, 9, '×', 4, 5, 6, '−', 1, 2, 3, '+', 0, '.', '⌫', '='];
    c.el.innerHTML = `<div class="calc"><div class="disp"><small></small><span>0</span></div>${keys.map(k => `<button class="${'÷×−+'.includes(k) ? 'op' : k === '=' ? 'eq' : ''}" data-k="${k}">${k}</button>`).join('')}</div>`;
    let cur = '0', expr = '';
    const out = $('.disp span', c.el), sm = $('.disp small', c.el);
    const calc = s => { try { const v = Function('"use strict";return(' + s.replace(/÷/g, '/').replace(/×/g, '*').replace(/−/g, '-') + ')')(); return Number.isFinite(v) ? String(+v.toPrecision(12)) : T("Error"); } catch (e) { return T("Error"); } };
    const press = k => {
      k = String(k);
      if (/\d/.test(k)) cur = cur === '0' || cur === T("Error") ? k : cur + k;
      else if (k === '.') { if (!cur.includes('.')) cur += '.'; }
      else if (k === 'C') { cur = '0'; expr = ''; }
      else if (k === '⌫') cur = cur.length > 1 ? cur.slice(0, -1) : '0';
      else if (k === '±') cur = cur.startsWith('-') ? cur.slice(1) : cur === '0' ? cur : '-' + cur;
      else if (k === '%') cur = String(+cur / 100);
      else if (k === '=') { const r = calc(expr + cur); sm.textContent = expr + cur + ' ='; expr = ''; cur = r; out.textContent = cur; return; }
      else { expr += cur + k; cur = '0'; }
      out.textContent = cur; sm.textContent = expr;
    };
    c.el.onclick = e => { const b = e.target.closest('[data-k]'); if (b) press(b.dataset.k); };
    c.win.el.addEventListener('keydown', e => { const m = { '*': '×', '/': '÷', '-': '−', Enter: '=', Backspace: '⌫', Escape: 'C' }[e.key] || e.key; if (/^[\d.+%=×÷−⌫C]$/.test(m)) { e.preventDefault(); press(m); } });
    c.win.el.tabIndex = 0;
  }
};

/* ================= Sistem izleyici ================= */
Apps.monitor = {
  name: T("System Monitor"), w: 620, h: 460, single: true,
  create(c) {
    c.el.innerHTML = `<div class="mon"><div class="mcard"><h4>${T("Processor")}</h4><div class="big cpu">–</div><canvas class="cg" width="280" height="70"></canvas></div><div class="mcard"><h4>${T("Memory")}</h4><div class="big mem">–</div><div class="bar2"><i class="mb" style="width:0"></i></div><small class="mt" style="color:var(--fg2)"></small></div><div class="mcard"><h4>${T("Storage")}</h4><div class="big dsk">–</div><div class="bar2"><i class="db" style="width:0"></i></div></div><div class="mcard"><h4>${T("System")}</h4><div class="sys" style="line-height:1.9;user-select:text"></div></div></div>`;
    const hist = Array(40).fill(0), cv = $('.cg', c.el), g = cv.getContext('2d');
    const draw = () => { g.clearRect(0, 0, 280, 70); g.beginPath(); hist.forEach((v, i) => g[i ? 'lineTo' : 'moveTo'](i * 7.2, 68 - v * 0.66)); g.strokeStyle = getComputedStyle(document.body).getPropertyValue('--accent') || '#0a84ff'; g.lineWidth = 2; g.stroke(); g.lineTo(280, 70); g.lineTo(0, 70); g.fillStyle = 'rgba(10,132,255,.18)'; g.fill(); };
    const tick = async () => {
      let s; if (API.real) { try { s = await API.call('/api/sys'); } catch (e) { return; } } else s = { cpu: 8 + Math.random() * 14, mem_used: 0.42e9 + Math.random() * 3e7, mem_total: 2e9, disk_used: 3.1e9, disk_total: 16e9, uptime: (performance.now() / 1000) | 0, load: '0.21 0.18 0.12', kernel: 'Linux demo' };
      hist.push(s.cpu); hist.shift(); draw(); $('.cpu', c.el).textContent = Math.round(s.cpu) + '%';
      const mp = s.mem_used / s.mem_total * 100; $('.mem', c.el).textContent = fmtSize(s.mem_used); $('.mb', c.el).style.width = mp + '%'; $('.mt', c.el).textContent = `${mp.toFixed(0)}% · ${fmtSize(s.mem_total)}`;
      $('.dsk', c.el).textContent = fmtSize(s.disk_used); $('.db', c.el).style.width = (s.disk_used / s.disk_total * 100) + '%';
      $('.sys', c.el).innerHTML = `${T("Hostname")}: <b>${API.info.hostname}</b><br>${T("Kernel")}: ${s.kernel}<br>${T("Uptime")}: ${Math.floor(s.uptime / 3600)} h ${Math.floor(s.uptime % 3600 / 60)} min<br>${T("Load")}: ${s.load}`;
    };
    tick(); c.iv = setInterval(tick, 1500);
  },
  destroy(c) { clearInterval(c.iv); }
};

/* ================= Saat ================= */
Apps.clock = {
  name: T("Clock"), w: 420, h: 360, single: true,
  create(c) {
    c.el.innerHTML = `<div class="tabs"><button class="btn on" data-t="c">${T("Clock")}</button><button class="btn" data-t="s">${T("Stopwatch")}</button><button class="btn" data-t="t">${T("Timer")}</button></div><div class="clock"><div class="big mono">00:00:00</div><div class="sub" style="color:var(--fg2)"></div><div class="btns" style="display:flex;gap:10px"></div></div>`;
    const big = $('.big', c.el), sub = $('.sub', c.el), bt = $('.btns', c.el); let mode = 'c', run = false, t0 = 0, acc = 0, cd = 300000;
    const p = n => String(n).padStart(2, '0'), f = ms => `${p(Math.floor(ms / 3600000))}:${p(Math.floor(ms / 60000) % 60)}:${p(Math.floor(ms / 1000) % 60)}`;
    const btns = () => { bt.innerHTML = mode === 'c' ? '' : `<button class="btn pri" data-a="go">${run ? T("Stop") : T("Start")}</button><button class="btn" data-a="rs">${T("Reset")}</button>`; };
    const paint = () => { const now = Date.now(); if (mode === 'c') { const d = new Date(); big.textContent = d.toLocaleTimeString(LOCALE); sub.textContent = d.toLocaleDateString(LOCALE, { weekday: 'long', day: 'numeric', month: 'long', year: 'numeric' }); } else if (mode === 's') { const v = acc + (run ? now - t0 : 0); big.textContent = f(v) + '.' + p(Math.floor(v / 10) % 100); sub.textContent = ''; } else { let v = cd - (acc + (run ? now - t0 : 0)); if (v <= 0 && run) { run = false; acc = 0; v = 0; notify(T("Timer"), T("Time is up!"), Ico.app('clock')); btns(); } big.textContent = f(Math.max(0, v)); sub.textContent = T("5 minutes"); } };
    c.el.onclick = e => { const tb = e.target.closest('[data-t]'); if (tb) { mode = tb.dataset.t; run = false; acc = 0; $$('[data-t]', c.el).forEach(x => x.classList.toggle('on', x === tb)); btns(); paint(); } const a = e.target.closest('[data-a]'); if (!a) return; if (a.dataset.a === 'go') { if (run) acc += Date.now() - t0; else t0 = Date.now(); run = !run; } else { run = false; acc = 0; } btns(); };
    c.iv = setInterval(() => { if (mode === 's' || Date.now() % 1000 < 60) paint(); }, 50); paint();
  },
  destroy(c) { clearInterval(c.iv); }
};

/* ================= Hakkında ================= */
Apps.about = {
  name: T("About ORBIX"), w: 440, h: 420, single: true,
  create(c) {
    c.el.innerHTML = `<div class="about"><div class="orb"></div><h2>ORBIX OS</h2><p>${T("Version")} ${API.info.version || '1.0'} · ${T("based on Debian")}</p><p>${T("Tomorrow's Technology Today")}</p><p style="margin-top:18px;font-size:12px">${API.real ? API.info.hostname + ' · ' + API.info.kernel : T("Browser demo")}</p><p style="font-size:12px">© XADAN Tech</p></div>`;
  }
};

/* ================= Ayarlar ================= */
Apps.settings = {
  name: T("Settings"), w: 800, h: 560, single: true,
  create(c) {
    const panes = [[T("Appearance"), 'desk'], [T("Performance"), 'bolt'], [T("Sound & Display"), 'vol'], ['Wi-Fi', 'wifi'], ['Bluetooth', 'bt'], [T("Disks"), 'disk']];
    c.el.innerHTML = `<div class="row"><div class="app-side">${panes.map((p, i) => `<div class="si2${i ? '' : ' on'}" data-i="${i}">${Ico.glyph(p[1])}<span>${p[0]}</span></div>`).join('')}</div><div class="set-main"></div></div>`;
    const main = $('.set-main', c.el);
    const tog = (k, lbl, sub) => `<div class="srow"><div>${lbl}<small>${sub || ''}</small></div><div class="sw2${Settings.get(k) ? ' on' : ''}" data-tog="${k}"></div></div>`;
    const UI = [['aero', 'Aero', T("Top bar and dock, Mac style")], ['minimal', 'Minimal', T("Only what you need")], ['classic', T("Classic"), T("Taskbar at the bottom")]];
    const WP = [['aurora', 'Aurora'], ['gece', T("Night")], ['gunbatimi', T("Sunset")], ['okyanus', T("Ocean")], ['grafit', T("Graphite")], ['orman', T("Forest")]];
    const WPC = { aurora: '#1b5cff,#12c9a0', gece: '#2a2f8f,#5b2a86', gunbatimi: '#ff5c7a,#ff9a3c', okyanus: '#0a7bd6,#0fb7c9', grafit: '#3b3f4d,#23262f', orman: '#1e8a4f,#9bc53d' };
    const ACC = ['#0a84ff', '#7a5cff', '#ff4d8d', '#ff9f0a', '#30c48d', '#8e93a6'];
    const view = [() => `<h2>${T("Appearance")}</h2><h3>${T("Interface")}</h3><div class="cards">${UI.map(u => `<div class="card${Settings.get('ui') === u[0] ? ' on' : ''}" data-mode="${u[0]}"><div class="pv">${u[0] === 'aero' ? '<i style="left:0;right:0;top:0;height:7px;border-radius:0"></i><i style="left:28%;right:28%;bottom:6px;height:10px;border-radius:6px"></i>' : u[0] === 'minimal' ? '<i style="left:0;right:0;top:0;height:3px;border-radius:0;opacity:.4"></i><i style="left:12%;top:18%;width:40%;height:50%"></i>' : '<i style="left:0;right:0;bottom:0;height:9px;border-radius:0"></i><i style="left:3px;bottom:1px;width:9px;height:7px;opacity:.9"></i>'}</div><b>${u[1]}</b><small>${u[2]}</small></div>`).join('')}</div>
      <h3>${T("Theme")}</h3><div class="uiopt" style="max-width:300px"><button data-th="dark" class="${Settings.get('theme') === 'dark' ? 'on' : ''}">${T("Dark")}</button><button data-th="light" class="${Settings.get('theme') === 'light' ? 'on' : ''}">${T("Light")}</button></div>
      <h3>${T("Accent color")}</h3><div class="swatches">${ACC.map(a => `<div class="sw${Settings.get('accent') === a ? ' on' : ''}" data-ac="${a}" style="background:${a}"></div>`).join('')}</div>
      <h3>${T("Wallpaper")}</h3><div class="wps">${WP.map(w => `<div class="wpt${Settings.get('wp') === w[0] ? ' on' : ''}" data-bg="${w[0]}" style="background:linear-gradient(135deg,${WPC[w[0]]})"><span>${w[1]}</span></div>`).join('')}</div>`,
      () => `<h2>${T("Performance")}</h2><h3>${T("Effects")}</h3><div class="uiopt" style="max-width:460px">${[['auto', T("Automatic")], ['off', T("Full effects")], ['smooth', T("Smooth")], ['on', T("Light mode")]].map(x => `<button data-pf="${x[0]}" class="${Settings.get('perf') === x[0] ? 'on' : ''}">${x[1]}</button>`).join('')}</div><p style="color:var(--fg2);margin-top:14px;line-height:1.6">${T("Smooth: every animation, no blur; made for computers without a graphics card and virtual machines. Full effects: blurred glass and a moving wallpaper; needs a graphics card. Light mode: animations are off too. Automatic picks what suits your computer.")}</p>`,
      () => `<h2>${T("Sound & Display")}</h2><div class="srow"><div>${T("Sound")}</div><div class="slider" style="width:260px">${Ico.glyph('vol')}<input type="range" data-sl="vol" min="0" max="100" value="${Settings.get('vol')}"></div></div><div class="srow"><div>${T("Brightness")}</div><div class="slider" style="width:260px">${Ico.glyph('sun')}<input type="range" data-sl="bri" min="5" max="100" value="${Settings.get('bri')}"></div></div>`,
      () => `<h2>Wi-Fi</h2>${tog('wifi', 'Wi-Fi', T("Wireless network adapter"))}<div class="wbox muted">${T("Searching…")}</div>`,
      () => `<h2>Bluetooth</h2>${tog('bt', 'Bluetooth', T("Headphones, keyboards, mice and phones"))}<div class="bbox muted">${T("Loading…")}</div>`,
      () => `<h2>${T("Disks")}</h2><div class="dbox muted">${T("Searching…")}</div>`];
    const show = i => { main.innerHTML = view[i](); main.dataset.i = i; main.style.animation = 'none'; void main.offsetWidth; main.style.animation = 'fadeUp .4s var(--ease)'; $$('[type=range]', main).forEach(r => r.style.setProperty('--v', r.value + '%')); (c.timers || []).forEach(clearInterval); c.timers = []; ({ 3: wifiPane, 4: btPane, 5: diskPane })[i] && ({ 3: wifiPane, 4: btPane, 5: diskPane })[i](); };

    /* ---- Wi-Fi ---- */
    const busy = (b, t) => { b.disabled = !!t; if (t) b._t = b.textContent, b.textContent = t; else if (b._t) b.textContent = b._t; };
    async function wifiPane() {
      const box = $('.wbox', main); if (!box) return;
      const draw = async () => {
        let st; try { st = await API.net('wifi'); } catch (e) { box.textContent = T("Error") + ": " + e.message; return; }
        if (main.dataset.i !== '3') return;
        if (!st.available) return void (box.innerHTML = '<div class="srow">' + T("No wireless adapter found.") + '<small>' + T("Wired connections work automatically.") + '</small></div>');
        if (!st.enabled) return void (box.innerHTML = '<div class="srow">' + T("Wi-Fi is off.") + '</div>');
        if (box.querySelector('.pw input:focus')) return; // parola yazılırken listeyi yenileme
        box.classList.remove('muted');
        box.innerHTML = (st.nets.length ? '<h3>' + T("Available networks") + '</h3>' : '<div class="srow">' + T("No networks found.") + '</div>') + st.nets.map(n => `<div class="srow net" data-ssid="${esc(n.ssid)}" data-sec="${esc(n.security)}"><div>${esc(n.ssid)}<small>${n.active ? '' + T("Connected") + ' · ' : ''}${n.security ? esc(n.security) : T("Open network")} · ${n.signal}%</small></div><div>${n.active ? '<button class="btn" data-w="disc">' + T("Disconnect") + '</button>' : ''}</div></div>`).join('');
      };
      box.onclick = async e => {
        const disc = e.target.closest('[data-w=disc]');
        if (disc) { busy(disc, T("Disconnecting…")); try { await API.net('wifi/disconnect', {}); } catch (er) { notify(T("Error"), er.message); } return draw(); }
        const go2 = e.target.closest('[data-w=go]');
        if (go2) { const f = go2.closest('.pw'), ssid = f.dataset.ssid, pw = $('input', f).value; busy(go2, T("Connecting…"));
          try { await API.net('wifi/connect', { ssid, password: pw }); notify(T("Connected"), ssid, Ico.app('about')); f.remove(); } catch (er) { busy(go2, ''); let m = $('.err', box); if (!m) { m = el('div', 'err'); f.after(m); } m.textContent = T("Could not connect") + ": " + er.message; return; } return draw(); }
        const row = e.target.closest('.net'); if (!row || e.target.closest('button') || row.nextElementSibling && row.nextElementSibling.classList.contains('pw')) return;
        $$('.pw,.err', box).forEach(x => x.remove());
        const f = el('div', 'pw', `<input class="field" type="password" placeholder="${row.dataset.sec ? T("Password (leave empty if saved)") : T("Open network")}" ${row.dataset.sec ? '' : 'disabled'}><button class="btn pri" data-w="go">${T("Connect")}</button>`);
        f.dataset.ssid = row.dataset.ssid; row.after(f); const inp = $('input', f); inp.onkeydown = ev => { ev.stopPropagation(); if (ev.key === 'Enter') $('[data-w=go]', f).click(); }; row.dataset.sec ? inp.focus() : 0;
      };
      draw(); c.timers.push(setInterval(draw, 7000));
    }

    /* ---- Bluetooth ---- */
    async function btPane() {
      const box = $('.bbox', main); if (!box) return; let scanning = false;
      const draw = async () => {
        let st, devs = []; try { st = await API.net('bt/status'); if (st.available && st.powered) devs = await API.net('bt/devices'); } catch (e) { box.textContent = T("Error") + ": " + e.message; return; }
        if (main.dataset.i !== '4') return;
        if (!st.available) return void (box.innerHTML = '<div class="srow">' + T("No Bluetooth adapter found.") + '</div>');
        if (!st.powered) return void (box.innerHTML = '<div class="srow">' + T("Bluetooth is off.") + '</div>');
        box.classList.remove('muted');
        box.innerHTML = `<div style="display:flex;align-items:center;justify-content:space-between"><h3>${T("Devices")}</h3><button class="btn" data-b="scan">${scanning ? T("Searching…") : T("Find new devices")}</button></div>` + (devs.map(d => `<div class="srow" data-mac="${esc(d.mac)}"><div>${esc(d.name)}<small>${d.connected ? T("Connected") : d.paired ? T("Paired") : T("New device")} · ${esc(d.mac)}</small></div><div>${d.connected ? '<button class="btn" data-b="disconnect">' + T("Disconnect") + '</button>' : '<button class="btn pri" data-b="connect">' + T("Connect") + '</button>'}${d.paired ? '<button class="btn" data-b="remove">' + T("Forget") + '</button>' : ''}</div></div>`).join('') || '<div class="srow">' + T("No devices yet. Press “Find new devices” and put your device in pairing mode.") + '</div>');
      };
      box.onclick = async e => {
        const b = e.target.closest('[data-b]'); if (!b) return;
        if (b.dataset.b === 'scan') { scanning = true; try { await API.net('bt/scan', {}); } catch (er) {} draw(); setTimeout(() => { scanning = false; draw(); }, 9000); return; }
        const mac = b.closest('.srow').dataset.mac; busy(b, b.dataset.b === 'connect' ? T("Connecting…") : '…');
        try { await API.net('bt/action', { mac, action: b.dataset.b }); if (b.dataset.b === 'connect') notify('Bluetooth', T("Connected"), Ico.app('about')); } catch (er) { notify('Bluetooth', er.message); }
        draw();
      };
      draw(); c.timers.push(setInterval(draw, 2500));
    }

    /* ---- Diskler ---- */
    async function diskPane() {
      const box = $('.dbox', main); if (!box) return;
      const draw = async () => {
        let list; try { list = await API.net('disks'); } catch (e) { box.textContent = T("Error") + ": " + e.message; return; }
        if (main.dataset.i !== '5') return; box.classList.remove('muted');
        const row = d => `<div class="srow" data-path="${esc(d.path)}"><div>${esc(d.name)}<small>${esc(d.path)} · ${fmtSize(d.size)} · ${esc(d.fstype)}${d.mount ? ' · ' + esc(d.mount) : ''}</small></div><div>${d.mount ? `<button class="btn" data-d="open">${T("Show in Files")}</button><button class="btn" data-d="unmount">${d.removable ? T("Eject safely") : T("Unmount")}</button>` : '<button class="btn pri" data-d="mount">' + T("Mount") + '</button>'}</div></div>`;
        const rem = list.filter(d => d.removable), fix = list.filter(d => !d.removable);
        box.innerHTML = (rem.length ? '<h3>' + T("Removable devices") + '</h3>' + rem.map(row).join('') : '') + (fix.length ? '<h3>' + T("Disks") + '</h3>' + fix.map(row).join('') : '') || '<div class="srow">' + T("No disks found.") + '</div>';
        if (!rem.length && !fix.length) box.innerHTML = '<div class="srow">' + T("No disks found.") + '</div>';
      };
      box.onclick = async e => {
        const b = e.target.closest('[data-d]'); if (!b) return; const path = b.closest('.srow').dataset.path, k = b.dataset.d;
        busy(b, '…');
        try {
          if (k === 'mount') await API.net('disks/mount', { path });
          else if (k === 'unmount') { const d = (await API.net('disks')).find(x => x.path === path); await API.net('disks/unmount', { path, eject: d && d.removable }); notify(T("Device"), d && d.removable ? T("Safely ejected") : T("Unmounted"), Ico.app('files')); }
          else if (k === 'open') { const d = (await API.net('disks')).find(x => x.path === path); WM.open('files', { path: d.mount }); }
        } catch (er) { notify(T("Disk"), er.message); }
        draw(); document.dispatchEvent(new CustomEvent('orbix:disks'));
      };
      draw(); document.addEventListener('orbix:disks', draw); c.timers.push(setInterval(draw, 8000));
    }
    c.el.addEventListener('click', e => {
      const t = e.target, s = t.closest('.si2'); if (s) { $$('.si2', c.el).forEach(x => x.classList.toggle('on', x === s)); return show(+s.dataset.i); }
      const u = t.closest('[data-mode]'); if (u) { Settings.set('ui', u.dataset.mode); setTimeout(() => WM.wins.forEach(w => w.max && WM.toggleMax(w, true)), 30); return show(0); }
      const th = t.closest('[data-th]'); if (th) { Settings.set('theme', th.dataset.th); return show(0); }
      const ac = t.closest('[data-ac]'); if (ac) { Settings.set('accent', ac.dataset.ac); return show(0); }
      const wp = t.closest('[data-bg]'); if (wp) { Settings.set('wp', wp.dataset.bg); return show(0); }
      const pf = t.closest('[data-pf]'); if (pf) { Settings.set('perf', pf.dataset.pf); return show(1); }
      const tg = t.closest('[data-tog]'); if (tg) { const k = tg.dataset.tog, v = !Settings.get(k); Settings.set(k, v); tg.classList.toggle('on', v); if (k === 'wifi' || k === 'bt') { API.net('level', { key: k, value: v }).catch(() => {}); setTimeout(() => show(+main.dataset.i), 1600); } }
    });
    c.el.addEventListener('input', e => { const r = e.target.closest('[data-sl]'); if (!r) return; r.style.setProperty('--v', r.value + '%'); Shell.setLevel(r.dataset.sl, +r.value); });
    show(0);
  },
  destroy(c) { (c.timers || []).forEach(clearInterval); }
};
