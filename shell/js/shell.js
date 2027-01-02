/* ORBIX — kabuk: menü çubuğu, dock, başlatıcı, kontrol merkezi, klavye ve açılış */
'use strict';
const PINNED = ['files', 'store', 'terminal', 'notes', 'calc', 'monitor', 'settings'];
const DEMO_NATIVE = [{ id: 'firefox-esr', name: 'Firefox', icon: '', cat: 'Internet', desc: 'Web browser' }, { id: 'libreoffice', name: 'LibreOffice', icon: '', cat: 'Office', desc: 'Documents and spreadsheets' }, { id: 'vlc', name: 'VLC', icon: '', cat: 'Multimedia', desc: 'Media player' }];
/* yerleşik uygulamaların menüdeki kategorisi ve açıklaması */
const BUILTIN = { store: ['System', 'Find and install apps'], files: ['System', 'Browse your files and disks'], terminal: ['System', 'Command line'], notes: ['Utilities', 'Write and keep notes'], calc: ['Utilities', 'Quick calculations'], monitor: ['System', 'Processor, memory and storage'], clock: ['Utilities', 'Clock, stopwatch and timer'], about: ['System', 'Version and system details'], settings: ['System', 'Look, network, sound and disks'] };
const CAT_ICON = { Internet: 'globe', Office: 'doc', Multimedia: 'film', Graphics: 'brush', Development: 'code', Games: 'game', System: 'monitor', Utilities: 'tool', Other: 'app' };

const Shell = {
  native: [], nativeWins: [], items: new Map(), lsel: 0, swState: null, dockMouse: null,

  /* ---------- yardımcılar ---------- */
  nativeIcon(a, cls) {
    if (API.real && a.icon) { const i = new Image(); i.src = API.iconUrl(a.icon); i.onerror = () => { const w = el('div'); w.innerHTML = Ico.letter((a.name || '?')[0].toUpperCase(), a.name.length); i.replaceWith(w.firstChild); }; return i; }
    const w = el('div'); w.innerHTML = Ico.letter((a.name || '?')[0].toUpperCase(), (a.name || '').length); return w.firstChild;
  },
  appIcon: id => Ico.app(id),
  launch(entry) {
    this.remember(entry);
    if (entry.builtin) return this.appClick(entry.id, true);
    const open = this.nativeWins.find(w => w.appid === entry.id); if (open && entry.focus) return API.call('/api/focus', { id: open.id });
    if (entry.term && API.real) return WM.open('terminal', { app: entry.id, title: entry.name });   // btop gibi terminal uygulamaları ORBIX Terminal'de açılır
    Shell.bounceKey('n:' + entry.id);
    if (API.real) API.call('/api/launch', { id: entry.id }).catch(e => notify(T("Could not open"), entry.name));
    else notify(entry.name, T("On a real ORBIX system this app opens in its own window."), Ico.letter(entry.name[0], 3));
  },
  bounce(appId) { const d = this.items.get('a:' + appId); if (d) { d.classList.remove('bounce'); void d.offsetWidth; d.classList.add('bounce'); setTimeout(() => d.classList.remove('bounce'), 1300); } },
  bounceKey(k) { const d = this.items.get(k); if (d) { d.classList.add('bounce'); setTimeout(() => d.classList.remove('bounce'), 1300); } },

  /* ---------- dock + görev çubuğu ---------- */
  render() {
    const dock = $('#dock'), wins = [...WM.wins.values()];
    const order = [{ key: 'launcher', name: T("Applications"), icon: Ico.app('launcher'), run: false, fn: () => Shell.toggleLauncher() }];
    PINNED.forEach(id => order.push({ key: 'a:' + id, id, name: Apps[id].name, icon: Ico.app(id), run: wins.some(w => w.appId === id), fn: () => Shell.appClick(id), app: id }));
    wins.filter(w => !PINNED.includes(w.appId)).forEach(w => { if (!order.some(o => o.key === 'a:' + w.appId)) order.push({ key: 'a:' + w.appId, id: w.appId, name: w.app.name, icon: Ico.app(w.appId), run: true, fn: () => Shell.appClick(w.appId), app: w.appId }); });
    order.push({ key: 'sep' });
    this.native.filter(n => n.pin).forEach(n => order.push({ key: 'n:' + n.id, name: n.name, nat: n, run: this.nativeWins.some(w => w.appid === n.id), fn: () => Shell.launch({ ...n, focus: true }) }));
    this.nativeWins.filter(w => !(this.native.find(n => n.id === w.appid && n.pin))).forEach(w => order.push({ key: 'nw:' + w.id, name: w.title, nat: { name: w.title || w.cls, icon: w.icon }, run: true, fn: () => API.call('/api/focus', { id: w.id }) }));
    order.push({ key: 'mc', name: 'Mission Control', icon: Ico.app('mc'), run: false, fn: () => WM.toggleMC() });
    let gone = false; const keep = new Set(order.map(o => o.key));
    this.items.forEach((d, k) => { if (!keep.has(k)) { d.remove(); this.items.delete(k); gone = true; } });
    let pos = 0, moved = false; // 0: dock zemini
    order.forEach(o => {
      let d = this.items.get(o.key);
      if (!d) {
        d = el('div', o.key === 'sep' ? 'dsep' : 'dk'); if (o.key !== 'sep') { d.innerHTML = `<span class="tip"></span><span class="dot"></span>`; const ic = o.nat ? this.nativeIcon(o.nat) : el('div', '', o.icon).firstChild, di = el('div', 'di'); di.append(ic); d.prepend(di); d.onclick = () => o.fn(); d.oncontextmenu = ev => { ev.preventDefault(); Shell.dockMenu(ev, o); }; }
        this.items.set(o.key, d);
      }
      if (o.app) d.dataset.app = o.app;
      if (o.key !== 'sep') { d.classList.toggle('run', !!o.run); $('.tip', d).textContent = o.name; d.onclick = () => o.fn(); }
      if (dock.children[++pos] !== d) { dock.insertBefore(d, dock.children[pos] || null); moved = true; }
    });
    if ((moved || gone) && this.magFix) this.magFix();
    this.renderTasks(wins); this.renderMenubar(); this.overlay();
  },
  dockMenu(ev, o) {
    const w = o.app ? [...WM.wins.values()].filter(x => x.appId === o.app) : [];
    const items = [{ label: o.name }, '-'];
    if (o.app) items.push({ label: T("New window"), fn: () => WM.open(o.app) }); else if (o.nat && o.key.startsWith('n:')) items.push({ label: T("Open"), fn: o.fn });
    if (w.length) items.push({ label: T("Close"), fn: () => w.forEach(x => WM.close(x)) });
    items[0].dis = true; Menu.show(ev.clientX, innerHeight - 110 - items.length * 31, items);
  },
  appClick(id, noMin) {
    const list = [...WM.wins.values()].filter(w => w.appId === id);
    if (!list.length) return WM.open(id);
    const top = list.sort((a, b) => b.el.style.zIndex - a.el.style.zIndex)[0];
    if (WM.active === top && !top.min && !noMin) WM.minimize(top); else WM.focus(top);
  },
  renderTasks(wins) {
    const t = $('#tasks'); if (!t) return; t.innerHTML = '';
    wins.forEach(w => { const b = el('div', 'task' + (WM.active === w && !w.min ? ' act' : ''), Ico.app(w.appId) + '<span></span>'); $('span', b).textContent = w.title || w.app.name; b.dataset.win = w.id; b.onclick = () => { if (WM.active === w && !w.min) WM.minimize(w); else WM.focus(w); }; t.appendChild(b); });
    this.nativeWins.forEach(w => { const b = el('div', 'task', '<span></span>'); b.prepend(this.nativeIcon({ name: w.title || w.cls, icon: w.icon })); $('span', b).textContent = w.title; b.onclick = () => API.call('/api/focus', { id: w.id }); t.appendChild(b); });
  },
  renderMenubar() {
    const a = WM.active && !WM.active.min ? WM.active.app : null, nm = $('#menubar .appname');
    if (nm) nm.textContent = a ? a.name : T("Desktop");
  },
  buildMenubar() {
    const m = $('#menubar');
    m.innerHTML = `<div class="mi sys" title="ORBIX"><span class="logo"></span></div><div class="mi appname">${T("Desktop")}</div><div class="mi appmenu" data-m="win">${T("Window")}</div><div id="tasks"></div><div class="wsdots"><i class="on"></i><i></i><i></i></div><div class="sp"></div>
      <div class="mi" data-t="search">${Ico.glyph('search', 'ico')}</div><div class="mi" data-t="mc">${Ico.glyph('mc', 'ico')}</div><div class="mi tray" data-t="cc">${Ico.glyph('wifi', 'ico')}${Ico.glyph('vol', 'ico')}<span class="batt" style="display:none;align-items:center;gap:4px">${Ico.glyph('bat', 'ico')}<span class="bp"></span></span></div><div class="mi clk" data-t="cc" style="font-variant-numeric:tabular-nums"></div>`;
    $('.sys', m).onclick = () => Shell.toggleMenu();
    $('[data-m=win]', m).onclick = e => { const r = e.currentTarget.getBoundingClientRect(), w = WM.active; Menu.show(r.left, r.bottom + 4, [{ label: T("Minimize"), key: '', fn: () => w && WM.minimize(w), dis: !w }, { label: T("Maximize / Restore"), fn: () => w && WM.toggleMax(w), dis: !w }, { label: T("Snap left"), fn: () => w && WM.snap(w, 'l'), dis: !w }, { label: T("Snap right"), fn: () => w && WM.snap(w, 'r'), dis: !w }, '-', { label: T("Close"), key: 'Alt+F4', fn: () => WM.closeActive(), dis: !w }]); };
    $$('[data-t]', m).forEach(b => b.onclick = () => ({ search: () => Shell.toggleLauncher(), mc: () => WM.toggleMC(), cc: () => Shell.toggleCC() })[b.dataset.t]());
    this.clock();
  },
  clock() {
    const d = new Date(), ui = document.body.dataset.ui, c = $('.clk');
    if (c) c.innerHTML = ui === 'classic' ? `<div style="text-align:center;line-height:1.2">${d.toLocaleTimeString(LOCALE, { hour: '2-digit', minute: '2-digit' })}<br><small style="opacity:.7">${d.toLocaleDateString(LOCALE)}</small></div>` : ui === 'minimal' ? d.toLocaleTimeString(LOCALE, { hour: '2-digit', minute: '2-digit' }) : d.toLocaleDateString(LOCALE, { weekday: 'short', day: 'numeric', month: 'short' }) + '&nbsp;&nbsp;' + d.toLocaleTimeString(LOCALE, { hour: '2-digit', minute: '2-digit' });
    const wt = $('#widget .wt'); if (wt) { wt.textContent = d.toLocaleTimeString(LOCALE, { hour: '2-digit', minute: '2-digit' }); $('#widget .wd').textContent = d.toLocaleDateString(LOCALE, { weekday: 'long', day: 'numeric', month: 'long' }); }
    const lt = $('#lock .lt'); if (lt) { lt.textContent = d.toLocaleTimeString(LOCALE, { hour: '2-digit', minute: '2-digit' }); $('#lock .ld').textContent = d.toLocaleDateString(LOCALE, { weekday: 'long', day: 'numeric', month: 'long' }); }
  },

  /* ---------- dock büyütme efekti ---------- */
  /* Yerleşim hiç değişmez: simgeler yalnız transform ile büyür ve yana kayar. Her kare için tek rAF, yay gibi yumuşatma. */
  magnify() {
    const dock = $('#dock'), M = this.mag = { k: 0, tk: 0, x: 0, tx: 0, raf: 0 };
    const frame = () => {
      M.raf = 0;
      M.k += (M.tk - M.k) * .24; M.x += (M.tx - M.x) * .38;
      const done = Math.abs(M.tk - M.k) < .004 && Math.abs(M.tx - M.x) < .3; if (done) { M.k = M.tk; M.x = M.tx; }
      const c = M.c || [], R = M.base * 2.5; let total = 0, anchor = 0;
      const ex = c.map(i => { const f = i.sep ? 0 : Math.max(0, 1 - Math.abs(M.x - i.x) / R), e = M.base * .5 * M.k * f * f * (3 - 2 * f); anchor += e * clamp((M.x - i.x) / i.w + .5, 0, 1); total += e; return e; });
      let sum = 0;
      c.forEach((i, n) => { const e = ex[n]; i.d.style.translate = M.k ? (sum + e / 2 - anchor).toFixed(2) + 'px 0' : ''; if (!i.sep) i.di.style.transform = e ? `scale(${((M.base + e) / 88).toFixed(4)})` : ''; sum += e; });
      const bg = dock.firstElementChild; bg.style.left = -anchor.toFixed(1) + 'px'; bg.style.right = -(total - anchor).toFixed(1) + 'px';
      if (!done) M.raf = requestAnimationFrame(frame); else if (!M.k) this.overlay();
    };
    const kick = () => { if (!M.raf) M.raf = requestAnimationFrame(frame); };
    const measure = () => { const l = dock.getBoundingClientRect().left; M.base = document.body.dataset.ui === 'minimal' ? 42 : 54; M.c = [...dock.children].slice(1).map(d => ({ d, di: $('.di', d), sep: d.className === 'dsep', w: d.offsetWidth, x: l + d.offsetLeft + d.offsetWidth / 2 })); };
    this.magFix = () => { if (M.c) { measure(); kick(); } };      // simge eklenip çıkınca yerleri yeniden ölç
    this.magReset = () => { M.tk = 0; if (M.c) kick(); };
    dock.addEventListener('pointermove', e => {
      if (document.body.classList.contains('perf')) return;
      if (!M.tk || !M.c || M.c.length !== dock.children.length - 1) { measure(); if (!M.k) M.x = e.clientX; }
      if (!M.tk) { M.tk = 1; this.overlay(); } M.tx = e.clientX; kick();
    });
    dock.addEventListener('pointerleave', () => { this.magReset(); $('#dockwrap').classList.remove('peek'); });
    $('#dockedge').addEventListener('pointerenter', () => $('#dockwrap').classList.add('peek'));
  },

  /* ---------- uygulama menüsü (ORBIX logosu) ---------- */
  store(k, v) { try { if (v === undefined) return JSON.parse(localStorage.getItem('orbix.' + k) || 'null'); localStorage.setItem('orbix.' + k, JSON.stringify(v)); } catch (e) {} return null; },
  key: e => (e.builtin ? 'b:' : 'n:') + e.id,
  favs() { return this.store('favs') || ['b:files', 'b:store', 'b:terminal', ...this.native.filter(n => n.pin).map(n => 'n:' + n.id), 'b:notes', 'b:monitor', 'b:settings']; },
  remember(e) { const k = this.key(e); this.store('recent', [k, ...(this.store('recent') || []).filter(x => x !== k)].slice(0, 10)); },
  menuEntries() {
    const b = Object.keys(Apps).map(id => ({ id, name: Apps[id].name, builtin: true, cat: BUILTIN[id][0], desc: T(BUILTIN[id][1]) }));
    return [...b, ...this.native].sort((a, c) => a.name.localeCompare(c.name, LOCALE));
  },
  buildMenu() {
    const m = $('#wmenu'), u = API.info.user || 'orbix';
    const all = this.menuEntries(), cats = ['Internet', 'Office', 'Multimedia', 'Graphics', 'Development', 'Games', 'Utilities', 'System', 'Other'].filter(c => all.some(e => e.cat === c));
    const side = [['fav', T("Favorites"), 'star'], ['recent', T("Recently used"), 'clock'], ['all', T("All applications"), 'grid'], null, ...cats.map(c => ['c:' + c, T(c), CAT_ICON[c]])];
    m.innerHTML = `<div class="mh"><div class="av">${esc(u[0].toUpperCase())}</div><b>${esc(u)}</b><span class="sp"></span>${[['settings', T("Settings"), 'settings'], ['lock', T("Lock"), 'lock'], ['logout', T("Log out"), 'logout'], ['reboot', T("Restart"), 'restart'], ['shutdown', T("Shut down"), 'power']].map(x => `<button data-x="${x[0]}" title="${x[1]}">${Ico.glyph(x[2])}</button>`).join('')}</div>
      <input class="ms" placeholder="${T("Search applications…")}" autocomplete="off" spellcheck="false">
      <div class="mb"><div class="ml"></div><div class="mc2">${side.map(x => x ? `<div class="mcat" data-c="${x[0]}">${Ico.glyph(x[2])}<span>${x[1]}</span></div>` : '<hr>').join('')}</div></div>`;
    this.menuAll = all; this.fillMenu('fav');
    $('.ms', m).oninput = e => this.fillMenu(e.target.value.trim() ? 'q:' + e.target.value : 'fav');
    $$('.mcat', m).forEach(c => c.onclick = () => { $('.ms', m).value = ''; this.fillMenu(c.dataset.c); $('.ms', m).focus(); });
    $$('[data-x]', m).forEach(b => b.onclick = () => { this.toggleMenu(false); b.dataset.x === 'settings' ? this.appClick('settings', true) : this.power(b.dataset.x); });
  },
  fillMenu(c) {
    const m = $('#wmenu'), l = $('.ml', m), all = this.menuAll; this.menuCat = c;
    const pick = ks => ks.map(k => all.find(e => this.key(e) === k)).filter(Boolean);
    const q = c.startsWith('q:') ? c.slice(2).trim().toLocaleLowerCase(LOCALE) : '';
    const list = q ? all.filter(e => (e.name + ' ' + (e.desc || '') + ' ' + e.id).toLocaleLowerCase(LOCALE).includes(q)).sort((a, b) => b.name.toLocaleLowerCase(LOCALE).startsWith(q) - a.name.toLocaleLowerCase(LOCALE).startsWith(q)) : c === 'fav' ? pick(this.favs()) : c === 'recent' ? pick(this.store('recent') || []) : c === 'all' ? all : all.filter(e => 'c:' + e.cat === c);
    $$('.mcat', m).forEach(x => x.classList.toggle('on', x.dataset.c === c)); l.innerHTML = ''; l.scrollTop = 0;
    if (!list.length) l.innerHTML = `<div class="mnone">${q ? T("Nothing found") : T("Nothing here yet")}</div>`;
    list.forEach((e, i) => {
      const d = el('div', 'mapp' + (i ? '' : ' sel'), '<div><b></b><small></small></div>');
      d.prepend(e.builtin ? el('div', '', Ico.app(e.id)).firstChild : this.nativeIcon(e)); $('b', d).textContent = e.name; $('small', d).textContent = e.desc || T(e.cat); d._e = e;
      d.onclick = () => { this.toggleMenu(false); this.launch(e); };
      d.onpointermove = () => { if (!d.classList.contains('sel')) this.menuSel(i, false); };
      d.oncontextmenu = ev => { ev.preventDefault(); ev.stopPropagation(); const k = this.key(e), f = this.favs(), has = f.includes(k); Menu.show(ev.clientX, ev.clientY, [{ label: T("Open"), fn: d.onclick }, { label: has ? T("Remove from favorites") : T("Add to favorites"), fn: () => { this.store('favs', has ? f.filter(x => x !== k) : [...f, k]); this.fillMenu(this.menuCat); } }]); };
      l.appendChild(d);
    });
  },
  menuSel(i, scroll = true) { const a = $$('#wmenu .mapp'); if (!a.length) return; i = clamp(i, 0, a.length - 1); a.forEach((x, n) => x.classList.toggle('sel', n === i)); scroll && a[i].scrollIntoView({ block: 'nearest' }); },
  toggleMenu(force) {
    const m = $('#wmenu'), on = force !== undefined ? force : !m.classList.contains('on'); if (on === m.classList.contains('on')) return;
    if (on) { this.toggleCC(false); this.toggleLauncher(false); this.buildMenu(); m.classList.add('on'); $('.ms', m).focus({ preventScroll: true }); } else { m.classList.remove('on'); $('.ms', m) && $('.ms', m).blur(); }
    const sys = $('#menubar .sys'); sys && sys.classList.toggle('on', on); this.overlay();
  },

  /* ---------- diğer programların (Firefox vb.) önüne çıkma ----------
     Kabuk normalde en altta durur. Açık menü, panel, bildirim ya da odaktaki ORBIX penceresi varken arka uç kabuğu
     öne alır ve yalnız bu dikdörtgenleri görünür bırakır; aralarından diğer programlar görünmeye devam eder. */
  overlay() { if (API.real && !this._ov) this._ov = requestAnimationFrame(() => { this._ov = 0; this.sendOverlay(); }); },
  sendOverlay() {
    const on = s => $(s) && $(s).classList.contains('on'), b = document.body.classList; let r = null;
    if (this.nativeWins.length) {
      const wins = this.shellFocus ? [...WM.wins.values()].filter(w => !w.min) : [], pops = ['#wmenu', '#cc', '#ctx'].filter(on).map(s => $(s));
      if (on('#launcher') || on('#switcher') || on('#shut') || b.contains('mc') || $('#lock').style.display !== 'none' || (b.contains('dragging') && wins.length)) r = 'full';
      else if (wins.length || pops.length || $('.note')) {
        const box = (e, rad) => { let x = e.offsetLeft, y = e.offsetTop, p = e.offsetParent; while (p && p !== document.body) { x += p.offsetLeft; y += p.offsetTop; p = p.offsetParent; } return [x, y, e.offsetWidth, e.offsetHeight, rad]; };
        const front = [...wins.map(w => [w.x, w.y, w.w, w.h, w.max ? 0 : parseInt(getComputedStyle(w.el).borderRadius) || 0]), ...[...pops, ...$$('.note')].map(e => box(e, parseInt(getComputedStyle(e).borderRadius) || 0))];
        const hit = (a, g) => a[0] < g[0] + g[2] && a[0] + a[2] > g[0] && a[1] < g[1] + g[3] && a[1] + a[3] > g[1] - 32; // 32: dış pencerenin başlığı
        const nat = this.nativeWins.map(w => w.g);
        if (front.some(a => nat.some(g => hit(a, g)))) { // hiçbir dış pencereyle çakışma yoksa öne çıkmaya gerek yok
          const extra = [box($('#menubar'), 0)]; if (document.body.dataset.ui === 'aero') { const d = box($('#dock'), 24), g = this.mag && (this.mag.k || this.mag.tk) ? 70 : 0; extra.push(g ? [d[0] - g, d[1] - 28, d[2] + 2 * g, d[3] + 28, 24] : d); } // üstüne gelinip büyümüş dock kesilmesin const wg = box($('#widget'), 0); if (!nat.some(g => hit(wg, g))) extra.push(wg);
          r = []; [...front, ...extra].forEach(([x, y, w, h, R]) => { // yuvarlak köşe: satır satır
            r.push([x, y + R, w, h - 2 * R]); for (let i = 0; i < R; i++) { const d = R - i - .5, c = Math.ceil(R - Math.sqrt(R * R - d * d)); r.push([x + c, y + i, w - 2 * c, 1], [x + c, y + h - 1 - i, w - 2 * c, 1]); }
          });
        }
      }
      if (r && r !== 'full') {
        r = r.map(a => a.map(Math.round));
      }
    }
    const k = JSON.stringify(r); if (k === this._ovk) return; this._ovk = k; API.call('/api/overlay', { rects: r }).catch(() => { this._ovk = ''; });
  },

  /* ---------- başlatıcı ---------- */
  launcherEntries() {
    const b = Object.keys(Apps).map(id => ({ id, name: Apps[id].name, builtin: true, cat: 'ORBIX' }));
    return [...b, ...this.native.map(n => ({ ...n, cat: T(n.cat || 'Other') }))].filter(e => e.builtin || e.name);
  },
  fillLauncher(q = '') {
    const g = $('#lgrid'); g.innerHTML = ''; q = q.trim().toLocaleLowerCase(LOCALE);
    let list = this.launcherEntries().filter(e => !q || e.name.toLocaleLowerCase(LOCALE).includes(q));
    const calc = $('#lcalc'); calc.textContent = '';
    if (/^[\d\s+\-*/().%]+$/.test(q) && /[+\-*/]/.test(q)) { try { const v = Function('"use strict";return(' + q + ')')(); if (Number.isFinite(v)) calc.textContent = q + ' = ' + +v.toPrecision(12); } catch (e) {} }
    let lastCat = '', i = 0;
    list.forEach(e => {
      if (!q && e.cat !== lastCat) { g.appendChild(el('div', 'cat', e.cat)); lastCat = e.cat; }
      const d = el('div', 'la'); d.style.animationDelay = Math.min(i++ * 14, 220) + 'ms';
      d.appendChild(e.builtin ? el('div', '', Ico.app(e.id)).firstChild : this.nativeIcon(e)); d.appendChild(el('span', '', '')).textContent = e.name;
      d.onclick = () => { Shell.toggleLauncher(false); Shell.launch(e); }; d._e = e; g.appendChild(d);
    });
    this.lsel = 0; this.lhi();
  },
  lhi() { const l = $$('.la', $('#lgrid')); l.forEach((d, i) => d.classList.toggle('sel', i === this.lsel)); },
  toggleLauncher(force) {
    const L = $('#launcher'), on = force !== undefined ? force : !L.classList.contains('on');
    if (on === L.classList.contains('on')) return;
    if (on) { this.toggleCC(false); this.toggleMenu(false); $('#lsearch').value = ''; this.fillLauncher(); L.classList.add('on'); setTimeout(() => $('#lsearch').focus(), 60); } else { L.classList.remove('on'); $('#lsearch').blur(); }
    this.overlay();
  },

  /* ---------- kontrol merkezi ---------- */
  buildCC() {
    const cc = $('#cc'), S = Settings;
    const tile = (k, ic, t, s) => `<div class="tile${S.get(k) === true || (k === 'theme' && S.get('theme') === 'dark') || (k === 'perf' && document.body.classList.contains('perf')) ? ' act' : ''}" data-tile="${k}"><div class="ti">${Ico.glyph(ic)}</div><div><b>${t}</b><small>${s}</small></div></div>`;
    cc.innerHTML = `${tile('wifi', 'wifi', 'Wi-Fi', S.get('wifi') ? T("On") : T("Off"))}${tile('bt', 'bt', 'Bluetooth', S.get('bt') ? T("On") : T("Off"))}${tile('theme', 'moon', T("Dark mode"), S.get('theme') === 'dark' ? T("On") : T("Off"))}${tile('perf', 'bolt', T("Light mode"), document.body.classList.contains('perf') ? T("On") : T("Off"))}
    <div class="tile wide" style="display:block"><b style="display:block;margin-bottom:6px">${T("Interface")}</b><div class="uiopt">${['aero', 'minimal', 'classic'].map(u => `<button data-mode="${u}" class="${S.get('ui') === u ? 'on' : ''}">${{ aero: 'Aero', minimal: 'Minimal', classic: T("Classic") }[u]}</button>`).join('')}</div></div>
    <div class="tile wide" style="display:block"><b>${T("Sound")}</b><div class="slider" style="margin-top:4px">${Ico.glyph('vol')}<input type="range" data-sl="vol" min="0" max="100" value="${S.get('vol')}" style="--v:${S.get('vol')}%"></div></div>
    <div class="tile wide" style="display:block"><b>${T("Brightness")}</b><div class="slider" style="margin-top:4px">${Ico.glyph('sun')}<input type="range" data-sl="bri" min="5" max="100" value="${S.get('bri')}" style="--v:${S.get('bri')}%"></div></div>
    <div class="wide pwr"><button data-p="lock">${T("Lock")}</button><button data-p="logout">${T("Log out")}</button><button data-p="reboot" class="danger">${T("Restart")}</button><button data-p="shutdown" class="danger">${T("Shut down")}</button></div>`;
  },
  toggleCC(force) {
    const cc = $('#cc'), on = force !== undefined ? force : !cc.classList.contains('on');
    if (on === cc.classList.contains('on')) return; if (on) { this.buildCC(); this.syncNet(); } cc.classList.toggle('on', on); this.overlay();
  },
  setLevel(k, v) { Settings.set(k, v); if (API.real) API.call('/api/level', { key: k, value: v }).catch(() => {}); },
  async power(a) {
    if (a === 'lock') { this.toggleCC(false); return this.lock(); }
    const s = $('#shut'); setTimeout(() => this.overlay()); s.textContent = { shutdown: T("SHUTTING DOWN"), reboot: T("RESTARTING"), logout: T("LOGGING OUT") }[a]; s.classList.add('on');
    WM.wins.forEach(w => { w.el.style.transition = 'transform .6s var(--ease),opacity .5s'; w.el.style.transform = 'scale(.9)'; w.el.style.opacity = 0; });
    await new Promise(r => setTimeout(r, 1300));
    if (API.real) API.call('/api/power', { action: a }).catch(() => {}); else setTimeout(() => location.reload(), 900);
  },
  lock() { const l = $('#lock'), u = API.info.user || 'orbix'; $('.av', l).textContent = u[0].toUpperCase(); $('.un', l).textContent = u; $('.hint', l).textContent = T("Click or press any key to enter"); l.classList.remove('out'); l.style.display = ''; this.clock(); this.overlay(); },

  /* ---------- alt-tab ---------- */
  switcher(list, dir) {
    const sw = $('#switcher');
    if (!this.swState) { this.swState = { list, i: 0 }; }
    const s = this.swState; s.i = (s.i + dir + s.list.length) % s.list.length; if (s.i === 0 && dir > 0 && s.list.length > 1) s.i = 1;
    sw.innerHTML = s.list.map((w, i) => `<div class="si${i === s.i ? ' sel' : ''}">${Ico.app(w.appId)}<span>${(w.title || w.app.name).replace(/</g, '&lt;')}</span></div>`).join(''); sw.classList.add('on'); this.overlay();
  },
  commitSwitch() { const s = this.swState; if (!s) return; this.swState = null; $('#switcher').classList.remove('on'); this.overlay(); WM.focus(s.list[s.i]); },

  /* ---------- klavye ---------- */
  keys() {
    /* Chromium pencereyi kendi küçültürse hemen ekrana yeniden oturt */
    let fitT, fitN = 0; const fit = () => { clearTimeout(fitT); fitT = setTimeout(() => { if (!API.real || (innerWidth >= screen.width && innerHeight >= screen.height)) { fitN = 0; return; } if (fitN++ < 6) { API.call('/api/fit', {}).catch(() => {}); fit(); } }, 350); }; addEventListener('resize', fit); fit();
    addEventListener('keydown', e => {
      if (e.key === 'Meta') { Shell._meta = true; return; } Shell._meta = false;
      const inField = /INPUT|TEXTAREA/.test(e.target.tagName) || e.target.closest && e.target.closest('.xterm');
      if (e.key === 'Escape') { Menu.hide(); Shell.toggleMenu(false); if ($('#launcher').classList.contains('on')) Shell.toggleLauncher(false); Shell.toggleCC(false); if (document.body.classList.contains('mc')) WM.toggleMC(); return; }
      if ((e.ctrlKey || e.altKey) && e.code === 'Space') { e.preventDefault(); return Shell.toggleLauncher(); }
      if (e.ctrlKey && e.altKey && e.key.toLowerCase() === 't') { e.preventDefault(); return WM.open('terminal'); }
      if (e.altKey && e.key === 'Tab') { e.preventDefault(); return WM.cycle(e.shiftKey ? -1 : 1); }
      if (e.altKey && e.key === 'F4') { e.preventDefault(); return WM.closeActive(); }
      if (e.key === 'F3' || (e.ctrlKey && e.key === 'ArrowUp' && !inField)) { e.preventDefault(); return WM.toggleMC(); }
      if (e.metaKey && WM.active && ['ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown'].includes(e.key)) { e.preventDefault(); const w = WM.active; return { ArrowLeft: () => WM.snap(w, 'l'), ArrowRight: () => WM.snap(w, 'r'), ArrowUp: () => WM.toggleMax(w, true), ArrowDown: () => w.max || w.snapped ? WM.toggleMax(w) : WM.minimize(w) }[e.key](); }
      if ($('#wmenu').classList.contains('on')) {
        const a = $$('#wmenu .mapp'), n = a.findIndex(x => x.classList.contains('sel'));
        if (e.key === 'ArrowDown') { e.preventDefault(); Shell.menuSel(n + 1); } else if (e.key === 'ArrowUp') { e.preventDefault(); Shell.menuSel(n - 1); } else if (e.key === 'Enter' && a[n]) { e.preventDefault(); a[n].onclick(); }
        return;
      }
      if ($('#launcher').classList.contains('on')) {
        const l = $$('.la', $('#lgrid'));
        if (e.key === 'Enter') { const t = l[this.lsel]; if (t) { Shell.toggleLauncher(false); Shell.launch(t._e); } }
        else if (e.key === 'ArrowRight') { this.lsel = Math.min(l.length - 1, this.lsel + 1); this.lhi(); e.preventDefault(); }
        else if (e.key === 'ArrowLeft') { this.lsel = Math.max(0, this.lsel - 1); this.lhi(); e.preventDefault(); }
      }
    }, true);
    addEventListener('keyup', e => {
      if (e.key === 'Meta' && Shell._meta) { Shell._meta = false; Shell._metaT = performance.now(); Shell.toggleLauncher(); }
      if (e.key === 'Alt') Shell.commitSwitch();
    }, true);
    addEventListener('contextmenu', e => { if (!e.target.closest('.win,#dock,.fi,#ctx')) { e.preventDefault(); if (e.target.closest('#desktop') && !e.target.closest('#launcher,#menubar,#wmenu,#cc')) Menu.show(e.clientX, e.clientY, [{ label: T("Change wallpaper…"), fn: () => WM.open('settings') }, { label: T("Open terminal"), fn: () => WM.open('terminal') }, { label: T("Files"), fn: () => WM.open('files') }, '-', { label: 'Mission Control', fn: () => WM.toggleMC() }]); } });
  },

  /* ---------- olaylar ---------- */
  wire() {
    $('#lsearch').addEventListener('input', e => Shell.fillLauncher(e.target.value));
    $('#launcher').addEventListener('pointerdown', e => { if (e.target.id === 'launcher' || e.target.id === 'lgrid') Shell.toggleLauncher(false); });
    $('#mcdim').addEventListener('click', () => WM.toggleMC());
    document.addEventListener('pointerdown', e => { if (!e.target.closest('#cc,[data-t=cc],.clk')) Shell.toggleCC(false); if (!e.target.closest('#wmenu,.sys,#ctx')) Shell.toggleMenu(false); }, true);
    $('#cc').addEventListener('click', e => {
      const t = e.target.closest('[data-tile]'), u = e.target.closest('[data-mode]'), p = e.target.closest('[data-p]');
      if (t) { const k = t.dataset.tile; if (k === 'theme') Settings.set('theme', Settings.get('theme') === 'dark' ? 'light' : 'dark'); else if (k === 'perf') Settings.set('perf', document.body.classList.contains('perf') ? 'off' : 'on'); else { Settings.set(k, !Settings.get(k)); if (API.real) API.call('/api/level', { key: k, value: Settings.get(k) }).catch(() => {}); } this.buildCC(); setTimeout(() => this.syncNet(), 1500); }
      if (u) { Settings.set('ui', u.dataset.mode); this.buildCC(); }
      if (p) Shell.power(p.dataset.p);
    });
    $('#cc').addEventListener('input', e => { const r = e.target.closest('[data-sl]'); if (r) { r.style.setProperty('--v', r.value + '%'); Shell.setLevel(r.dataset.sl, +r.value); } });
    document.addEventListener('orbix:settings', e => { if (e.detail === 'ui') { if (API.real) API.call('/api/ui', { mode: Settings.get('ui') }).catch(() => {}); this.buildMenubar(); this.render(); this.magReset && this.magReset(); this.mag.c = null; } });
    addEventListener('resize', () => { clearTimeout(this._rt); this._rt = setTimeout(() => this.wallpaper(), 150); });
    document.addEventListener('orbix:settings', e => { if (e.detail === 'wp') this.wallpaper(); });
    addEventListener('resize', () => WM.wins.forEach(w => w.max && WM.toggleMax(w, true)));
    const lock = $('#lock'); const unlock = () => { lock.classList.add('out'); setTimeout(() => { lock.style.display = 'none'; this.overlay(); }, 600); };
    lock.addEventListener('click', unlock); addEventListener('keydown', e => { if (lock.style.display !== 'none' && !lock.classList.contains('out')) unlock(); }, true);
  },
  events() {
    if (!API.real) return;
    const conn = () => API.ws('ch=events', m => {
      const o = JSON.parse(m);
      if (o.ev === 'wins') { this.nativeWins = o.wins; const was = this.shellFocus; this.shellFocus = o.shell; if (was && !o.shell) { Menu.hide(); this.toggleMenu(false); this.toggleCC(false); } this.render(); }
      if (o.ev === 'disks') this.disksChanged();
      if (o.ev === 'apps') this.loadNative().then(() => { this.render(); if ($('#wmenu').classList.contains('on') && !$('.ms').value) { this.menuAll = this.menuEntries(); this.fillMenu(this.menuCat); } });
      if (o.ev === 'store') Store.event(o);
      if (o.ev === 'cmd') { this._meta = false; if (o.cmd === 'terminal') WM.open('terminal'); else if (o.cmd === 'close') WM.closeActive(); else if (performance.now() - (this._metaT || -1e4) > 400) this.toggleLauncher(); }   // Super bırakılışı zaten açtıysa ikinci kez sayma
    }, () => setTimeout(conn, 1000));
    conn();
    const bat = async () => { try { const s = await API.call('/api/sys'); if (s.battery != null) { const b = $('.batt'); if (b) { b.style.display = 'flex'; $('.bp', b).textContent = s.battery + '%'; } } } catch (e) {} };
    bat(); setInterval(bat, 30000);
  },

  /* ---------- disk takılıp çıkarılınca ---------- */
  async disksChanged() {
    let d; try { d = await API.call('/api/disks'); } catch (e) { return; }
    const now = new Set(d.map(x => x.path)), known = this._disks, names = this._dnames || (this._dnames = {});
    this._disks = now;
    if (known) {
      for (const x of d) if (!known.has(x.path)) {
        notify(x.removable ? T("Device connected") : T("Disk found"), `${x.name} · ${fmtSize(x.size)}`, Ico.app('files'));
        if (x.removable && !x.mount) { try { await API.call('/api/disks/mount', { path: x.path }); } catch (e) {} }
      }
      known.forEach(p => { if (!now.has(p)) notify(T("Device removed"), names[p] || p, Ico.app('files')); });
      document.dispatchEvent(new CustomEvent('orbix:disks'));
    }
    d.forEach(x => { names[x.path] = x.name; });
  },
  /* gerçek Wi-Fi / Bluetooth durumunu anahtarlara yansıt */
  async syncNet() {
    if (!API.real) return;
    try {
      const w = await API.call('/api/wifi/status'), b = await API.call('/api/bt/status');
      Settings.d.wifi = !!w.enabled; Settings.d.bt = !!b.powered; this._net = { w, b };
      const t = $('[data-tile=wifi]'); if (t) { t.classList.toggle('act', !!w.enabled); $('small', t).textContent = !w.available ? T("No device") : w.enabled ? (w.active || T("On")) : T("Off"); }
      const tb = $('[data-tile=bt]'); if (tb) { tb.classList.toggle('act', !!b.powered); $('small', tb).textContent = !b.available ? T("No device") : b.powered ? T("On") : T("Off"); }
    } catch (e) {}
  },

  async loadNative() {
    try { this.native = API.real ? (await API.call('/api/apps')).apps : DEMO_NATIVE; } catch (e) { this.native = []; }
    const pins = ['firefox', 'chromium', 'firefox-esr']; this.native.forEach(n => { n.pin = pins.some(p => n.id.toLowerCase().startsWith(p)); });
    if (this.native.filter(n => n.pin).length > 1) { let f = false; this.native.forEach(n => { if (n.pin) { if (f) n.pin = false; f = true; } }); }
  },

  /* ---------- duvar kağıdı ----------
     Bir kez tuvale çizilir: arayüz bunu gösterir, arka uç da aynısını kök pencereye koyar (ikisi birebir aynı). */
  wallpaper() {
    const c = $('#wpc'), W = innerWidth, H = innerHeight, k = [Settings.get('wp'), W, H].join(); if (k === this._wk || !W) return; this._wk = k;
    c.width = W; c.height = H; const g = c.getContext('2d'), cs = getComputedStyle(document.body), v = n => cs.getPropertyValue(n).trim();
    g.fillStyle = v('--wp1'); g.fillRect(0, 0, W, H);
    const el1 = (x, y, rx, ry, col, stop) => { const q = g.createRadialGradient(0, 0, 0, 0, 0, 1), a = h => { const n = parseInt(col.slice(1), 16); return `rgba(${n >> 16},${n >> 8 & 255},${n & 255},${h})`; }; for (let i = 0; i <= 12; i++) { const t = i / 12; q.addColorStop(t * stop, a(.96 * (1 - t) * (1 - t) * (1 + 2 * t))); } g.save(); g.translate(x * W, y * H); g.scale(rx * W, ry * H); g.fillStyle = q; g.fillRect(-3, -3, 6, 6); g.restore(); };
    el1(.42, 1.05, .95, 1.1, v('--wp4'), 1); el1(.94, .26, .72, .95, v('--wp3'), 1); el1(.1, .04, .8, 1.05, v('--wp2'), 1);
    const sh = g.createLinearGradient(0, H * .55, 0, H); sh.addColorStop(0, 'rgba(0,0,0,0)'); sh.addColorStop(1, 'rgba(0,0,0,.28)'); g.fillStyle = sh; g.fillRect(0, 0, W, H);
    // ince kum: geniş geçişlerde renk basamakları görünmesin
    const d = g.getImageData(0, 0, W, H), p = d.data; for (let i = 0, r = 1; i < p.length; i += 4) { r = (r * 16807) % 2147483647; const n = (r & 3) - 1.5; p[i] += n; p[i + 1] += n; p[i + 2] += n; } g.putImageData(d, 0, 0);
    if (API.real) c.toBlob(b => { const f = new FileReader(); f.onload = () => API.call('/api/wallpaper', { png: f.result.split(',')[1] }).catch(() => {}); f.readAsDataURL(b); });
  },

  /* ---------- açılış ---------- */
  async start() {
    const t0 = performance.now(); Settings.apply(); $('#lsearch').placeholder = T("Search, launch or calculate");
    WM.layer = $('#windows');
    await API.init();
    if (API.real) setTimeout(() => API.call('/api/painted', {}).catch(() => {}), 150); // ilk kare çizildi: örtüyü kaldır
    await this.loadNative();
    if (API.real) API.call('/api/ui', { mode: Settings.get('ui') }).catch(() => {});
    this.wallpaper(); this.buildMenubar(); this.render(); this.magnify(); this.keys(); this.wire(); this.events(); this.disksChanged(); this.syncNet();
    setInterval(() => this.clock(), 2000);
    if (API.real) { const s = Settings; API.call('/api/level', { key: 'get' }).then(v => { if (v && v.vol != null) { s.d.vol = v.vol; } if (v && v.bri != null) s.d.bri = v.bri; }).catch(() => {}); }
    await new Promise(r => setTimeout(r, document.body.classList.contains('perf') ? 0 : Math.max(0, 1500 - (performance.now() - t0))));
    $('#boot').classList.add('done'); $('#desktop').classList.add('on'); document.body.classList.add('ready');
    this.clock();
    setTimeout(() => { $('#boot').remove(); }, 1200);
    if (API.real === false) setTimeout(() => notify('ORBIX demo', T("This version runs in your browser. On a real system files, terminal and apps are live.")), 2600);
    else setTimeout(() => notify(T("Welcome"), `${API.info.user}${T(", ORBIX is ready.")}`, Ico.app('about')), 1400);
    if (API.real) { await API.call('/api/overlay', { rects: 'full' }).catch(() => {}); await API.call('/api/overlay', { rects: null }).catch(() => {}); this._ovk = 'null'; }
    window.ORBIX_READY = true;
  }
};
addEventListener('DOMContentLoaded', () => Shell.start());
