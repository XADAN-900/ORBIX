/* ORBIX — kabuk: menü çubuğu, dock, başlatıcı, kontrol merkezi, klavye ve açılış */
'use strict';
const PINNED = ['files', 'terminal', 'notes', 'calc', 'monitor', 'settings'];
const DEMO_NATIVE = [{ id: 'firefox-esr', name: 'Firefox', icon: '', cat: 'Ağ' }, { id: 'libreoffice', name: 'LibreOffice', icon: '', cat: 'Ofis' }, { id: 'vlc', name: 'VLC', icon: '', cat: 'Ses ve Video' }];

const Shell = {
  native: [], nativeWins: [], items: new Map(), lsel: 0, swState: null, dockMouse: null,

  /* ---------- yardımcılar ---------- */
  nativeIcon(a, cls) {
    if (API.real && a.icon) { const i = new Image(); i.src = API.iconUrl(a.icon); i.onerror = () => { const w = el('div'); w.innerHTML = Ico.letter((a.name || '?')[0].toUpperCase(), a.name.length); i.replaceWith(w.firstChild); }; return i; }
    const w = el('div'); w.innerHTML = Ico.letter((a.name || '?')[0].toUpperCase(), (a.name || '').length); return w.firstChild;
  },
  appIcon: id => Ico.app(id),
  launch(entry) {
    if (entry.builtin) return WM.open(entry.id);
    Shell.bounceKey('n:' + entry.id);
    if (API.real) API.call('/api/launch', { id: entry.id }).catch(e => notify('Açılamadı', entry.name));
    else notify(entry.name, 'Demo modu — gerçek ORBIX sisteminde bu uygulama kendi penceresinde açılır.', Ico.letter(entry.name[0], 3));
  },
  bounce(appId) { const d = this.items.get('a:' + appId); if (d) { d.classList.remove('bounce'); void d.offsetWidth; d.classList.add('bounce'); setTimeout(() => d.classList.remove('bounce'), 1300); } },
  bounceKey(k) { const d = this.items.get(k); if (d) { d.classList.add('bounce'); setTimeout(() => d.classList.remove('bounce'), 1300); } },

  /* ---------- dock + görev çubuğu ---------- */
  render() {
    const dock = $('#dock'), wins = [...WM.wins.values()];
    const order = [{ key: 'launcher', name: 'Uygulamalar', icon: Ico.app('launcher'), run: false, fn: () => Shell.toggleLauncher() }];
    PINNED.forEach(id => order.push({ key: 'a:' + id, id, name: Apps[id].name, icon: Ico.app(id), run: wins.some(w => w.appId === id), fn: () => Shell.appClick(id), app: id }));
    wins.filter(w => !PINNED.includes(w.appId)).forEach(w => { if (!order.some(o => o.key === 'a:' + w.appId)) order.push({ key: 'a:' + w.appId, id: w.appId, name: w.app.name, icon: Ico.app(w.appId), run: true, fn: () => Shell.appClick(w.appId), app: w.appId }); });
    order.push({ key: 'sep' });
    this.native.filter(n => n.pin).forEach(n => order.push({ key: 'n:' + n.id, name: n.name, nat: n, run: this.nativeWins.some(w => w.appid === n.id), fn: () => Shell.launch(n) }));
    this.nativeWins.filter(w => !(this.native.find(n => n.id === w.appid && n.pin))).forEach(w => order.push({ key: 'nw:' + w.id, name: w.title, nat: { name: w.title || w.cls, icon: w.icon }, run: true, fn: () => API.call('/api/focus', { id: w.id }) }));
    order.push({ key: 'mc', name: 'Mission Control', icon: Ico.app('mc'), run: false, fn: () => WM.toggleMC() });
    const keep = new Set(order.map(o => o.key));
    this.items.forEach((d, k) => { if (!keep.has(k)) { d.remove(); this.items.delete(k); } });
    order.forEach(o => {
      let d = this.items.get(o.key);
      if (!d) {
        d = el('div', o.key === 'sep' ? 'dsep' : 'dk'); if (o.key !== 'sep') { d.innerHTML = `<span class="tip"></span><span class="dot"></span>`; const ic = o.nat ? this.nativeIcon(o.nat) : el('div', '', o.icon).firstChild; d.prepend(ic); d.onclick = () => o.fn(); d.oncontextmenu = ev => { ev.preventDefault(); Shell.dockMenu(ev, o); }; }
        this.items.set(o.key, d);
      }
      if (o.app) d.dataset.app = o.app;
      if (o.key !== 'sep') { d.classList.toggle('run', !!o.run); $('.tip', d).textContent = o.name; d.onclick = () => o.fn(); }
      dock.appendChild(d);
    });
    this.renderTasks(wins); this.renderMenubar();
  },
  dockMenu(ev, o) {
    const w = o.app ? [...WM.wins.values()].filter(x => x.appId === o.app) : [];
    const items = [{ label: o.name }, '-'];
    if (o.app) items.push({ label: 'Yeni pencere', fn: () => WM.open(o.app) }); else if (o.nat && o.key.startsWith('n:')) items.push({ label: 'Aç', fn: o.fn });
    if (w.length) items.push({ label: 'Kapat', fn: () => w.forEach(x => WM.close(x)) });
    items[0].dis = true; Menu.show(ev.clientX, ev.clientY - 90, items);
  },
  appClick(id) {
    const list = [...WM.wins.values()].filter(w => w.appId === id);
    if (!list.length) return WM.open(id);
    const top = list.sort((a, b) => b.el.style.zIndex - a.el.style.zIndex)[0];
    if (WM.active === top && !top.min) WM.minimize(top); else WM.focus(top);
  },
  renderTasks(wins) {
    const t = $('#tasks'); if (!t) return; t.innerHTML = '';
    wins.forEach(w => { const b = el('div', 'task' + (WM.active === w && !w.min ? ' act' : ''), Ico.app(w.appId) + '<span></span>'); $('span', b).textContent = w.title || w.app.name; b.dataset.win = w.id; b.onclick = () => { if (WM.active === w && !w.min) WM.minimize(w); else WM.focus(w); }; t.appendChild(b); });
    this.nativeWins.forEach(w => { const b = el('div', 'task', '<span></span>'); b.prepend(this.nativeIcon({ name: w.title || w.cls, icon: w.icon })); $('span', b).textContent = w.title; b.onclick = () => API.call('/api/focus', { id: w.id }); t.appendChild(b); });
  },
  renderMenubar() {
    const a = WM.active && !WM.active.min ? WM.active.app : null, nm = $('#menubar .appname');
    if (nm) nm.textContent = a ? a.name : 'Masaüstü';
  },
  buildMenubar() {
    const m = $('#menubar');
    m.innerHTML = `<div class="mi sys" title="ORBIX"><span class="logo"></span></div><div class="mi appname">Masaüstü</div><div class="mi appmenu" data-m="win">Pencere</div><div id="tasks"></div><div class="wsdots"><i class="on"></i><i></i><i></i></div><div class="sp"></div>
      <div class="mi" data-t="search">${Ico.glyph('search', 'ico')}</div><div class="mi" data-t="mc">${Ico.glyph('mc', 'ico')}</div><div class="mi tray" data-t="cc">${Ico.glyph('wifi', 'ico')}${Ico.glyph('vol', 'ico')}<span class="batt" style="display:none;align-items:center;gap:4px">${Ico.glyph('bat', 'ico')}<span class="bp"></span></span></div><div class="mi clk" data-t="cc" style="font-variant-numeric:tabular-nums"></div>`;
    $('.sys', m).onclick = e => { if (document.body.dataset.ui === 'classic') return Shell.toggleLauncher(); const r = e.currentTarget.getBoundingClientRect(); Menu.show(r.left, r.bottom + 4, [{ label: 'ORBIX Hakkında', fn: () => WM.open('about') }, { label: 'Ayarlar…', fn: () => WM.open('settings') }, '-', { label: 'Kilitle', fn: () => Shell.lock() }, { label: 'Oturumu kapat', fn: () => Shell.power('logout') }, { label: 'Yeniden başlat', fn: () => Shell.power('reboot') }, { label: 'Kapat', fn: () => Shell.power('shutdown') }]); };
    $('[data-m=win]', m).onclick = e => { const r = e.currentTarget.getBoundingClientRect(), w = WM.active; Menu.show(r.left, r.bottom + 4, [{ label: 'Küçült', key: '', fn: () => w && WM.minimize(w), dis: !w }, { label: 'Büyüt / Eski boyut', fn: () => w && WM.toggleMax(w), dis: !w }, { label: 'Sola yasla', fn: () => w && WM.snap(w, 'l'), dis: !w }, { label: 'Sağa yasla', fn: () => w && WM.snap(w, 'r'), dis: !w }, '-', { label: 'Kapat', key: 'Alt+F4', fn: () => WM.closeActive(), dis: !w }]); };
    $$('[data-t]', m).forEach(b => b.onclick = () => ({ search: () => Shell.toggleLauncher(), mc: () => WM.toggleMC(), cc: () => Shell.toggleCC() })[b.dataset.t]());
    this.clock();
  },
  clock() {
    const d = new Date(), ui = document.body.dataset.ui, c = $('.clk');
    if (c) c.innerHTML = ui === 'classic' ? `<div style="text-align:center;line-height:1.2">${d.toLocaleTimeString('tr-TR', { hour: '2-digit', minute: '2-digit' })}<br><small style="opacity:.7">${d.toLocaleDateString('tr-TR')}</small></div>` : ui === 'minimal' ? d.toLocaleTimeString('tr-TR', { hour: '2-digit', minute: '2-digit' }) : d.toLocaleDateString('tr-TR', { weekday: 'short', day: 'numeric', month: 'short' }) + '&nbsp;&nbsp;' + d.toLocaleTimeString('tr-TR', { hour: '2-digit', minute: '2-digit' });
    const wt = $('#widget .wt'); if (wt) { wt.textContent = d.toLocaleTimeString('tr-TR', { hour: '2-digit', minute: '2-digit' }); $('#widget .wd').textContent = d.toLocaleDateString('tr-TR', { weekday: 'long', day: 'numeric', month: 'long' }); }
    const lt = $('#lock .lt'); if (lt) { lt.textContent = d.toLocaleTimeString('tr-TR', { hour: '2-digit', minute: '2-digit' }); $('#lock .ld').textContent = d.toLocaleDateString('tr-TR', { weekday: 'long', day: 'numeric', month: 'long' }); }
  },

  /* ---------- dock büyütme efekti ---------- */
  magnify() {
    const dock = $('#dock'); let raf = 0;
    dock.addEventListener('pointermove', e => {
      if (document.body.classList.contains('perf') || document.body.dataset.ui === 'classic') return;
      const x = e.clientX; cancelAnimationFrame(raf);
      raf = requestAnimationFrame(() => { const base = document.body.dataset.ui === 'minimal' ? 42 : 54, max = base * 0.62; $$('.dk', dock).forEach(d => { const r = d.getBoundingClientRect(), c = r.left + r.width / 2, dist = Math.abs(x - c), f = Math.max(0, 1 - dist / 120); const s = base + max * Math.cos((1 - f) * Math.PI / 2) ** 2 * (f > 0 ? 1 : 0); d.style.width = d.style.height = s + 'px'; }); });
    });
    dock.addEventListener('pointerleave', () => { cancelAnimationFrame(raf); $$('.dk', dock).forEach(d => { d.style.width = d.style.height = ''; }); $('#dockwrap').classList.remove('peek'); });
    $('#dockedge').addEventListener('pointerenter', () => $('#dockwrap').classList.add('peek'));
  },

  /* ---------- başlatıcı ---------- */
  launcherEntries() {
    const b = Object.keys(Apps).map(id => ({ id, name: Apps[id].name, builtin: true, cat: 'ORBIX' }));
    return [...b, ...this.native.filter(n => !n.builtin).map(n => ({ ...n, cat: n.cat || 'Uygulamalar' }))];
  },
  fillLauncher(q = '') {
    const g = $('#lgrid'); g.innerHTML = ''; q = q.trim().toLowerCase();
    let list = this.launcherEntries().filter(e => !q || e.name.toLowerCase().includes(q));
    const calc = $('#lcalc'); calc.textContent = '';
    if (/^[\d\s+\-*/().%]+$/.test(q) && /[+\-*/]/.test(q)) { try { const v = Function('"use strict";return(' + q + ')')(); if (Number.isFinite(v)) calc.textContent = q + ' = ' + +v.toPrecision(12); } catch (e) {} }
    let lastCat = '', i = 0;
    list.forEach(e => {
      if (!q && e.cat !== lastCat) { g.appendChild(el('div', 'cat', e.cat)); lastCat = e.cat; }
      const d = el('div', 'la'); d.style.animationDelay = Math.min(i++ * 22, 360) + 'ms';
      d.appendChild(e.builtin ? el('div', '', Ico.app(e.id)).firstChild : this.nativeIcon(e)); d.appendChild(el('span', '', '')).textContent = e.name;
      d.onclick = () => { Shell.toggleLauncher(false); Shell.launch(e); }; d._e = e; g.appendChild(d);
    });
    this.lsel = 0; this.lhi();
  },
  lhi() { const l = $$('.la', $('#lgrid')); l.forEach((d, i) => d.classList.toggle('sel', i === this.lsel)); },
  toggleLauncher(force) {
    const L = $('#launcher'), on = force !== undefined ? force : !L.classList.contains('on');
    if (on) { this.toggleCC(false); $('#lsearch').value = ''; this.fillLauncher(); L.classList.add('on'); setTimeout(() => $('#lsearch').focus(), 60); } else { L.classList.remove('on'); $('#lsearch').blur(); }
  },

  /* ---------- kontrol merkezi ---------- */
  buildCC() {
    const cc = $('#cc'), S = Settings;
    const tile = (k, ic, t, s) => `<div class="tile${S.get(k) === true || (k === 'theme' && S.get('theme') === 'dark') || (k === 'perf' && document.body.classList.contains('perf')) ? ' act' : ''}" data-tile="${k}"><div class="ti">${Ico.glyph(ic)}</div><div><b>${t}</b><small>${s}</small></div></div>`;
    cc.innerHTML = `${tile('wifi', 'wifi', 'Wi-Fi', S.get('wifi') ? 'Açık' : 'Kapalı')}${tile('bt', 'bt', 'Bluetooth', S.get('bt') ? 'Açık' : 'Kapalı')}${tile('theme', 'moon', 'Koyu mod', S.get('theme') === 'dark' ? 'Açık' : 'Kapalı')}${tile('perf', 'bolt', 'Hafif mod', document.body.classList.contains('perf') ? 'Açık' : 'Kapalı')}
    <div class="tile wide" style="display:block"><b style="display:block;margin-bottom:6px">Arayüz</b><div class="uiopt">${['aero', 'minimal', 'classic'].map(u => `<button data-mode="${u}" class="${S.get('ui') === u ? 'on' : ''}">${{ aero: 'Aero', minimal: 'Minimal', classic: 'Klasik' }[u]}</button>`).join('')}</div></div>
    <div class="tile wide" style="display:block"><b>Ses</b><div class="slider" style="margin-top:4px">${Ico.glyph('vol')}<input type="range" data-sl="vol" min="0" max="100" value="${S.get('vol')}" style="--v:${S.get('vol')}%"></div></div>
    <div class="tile wide" style="display:block"><b>Parlaklık</b><div class="slider" style="margin-top:4px">${Ico.glyph('sun')}<input type="range" data-sl="bri" min="5" max="100" value="${S.get('bri')}" style="--v:${S.get('bri')}%"></div></div>
    <div class="wide pwr"><button data-p="lock">Kilitle</button><button data-p="logout">Oturumu kapat</button><button data-p="reboot" class="danger">Yeniden başlat</button><button data-p="shutdown" class="danger">Kapat</button></div>`;
  },
  toggleCC(force) {
    const cc = $('#cc'), on = force !== undefined ? force : !cc.classList.contains('on');
    if (on) { this.buildCC(); this.syncNet(); } cc.classList.toggle('on', on);
  },
  setLevel(k, v) { Settings.set(k, v); if (API.real) API.call('/api/level', { key: k, value: v }).catch(() => {}); },
  async power(a) {
    if (a === 'lock') { this.toggleCC(false); return this.lock(); }
    const s = $('#shut'); s.textContent = { shutdown: 'KAPATILIYOR', reboot: 'YENİDEN BAŞLATILIYOR', logout: 'OTURUM KAPATILIYOR' }[a]; s.classList.add('on');
    WM.wins.forEach(w => { w.el.style.transition = 'transform .6s var(--ease),opacity .5s'; w.el.style.transform = 'scale(.9)'; w.el.style.opacity = 0; });
    await new Promise(r => setTimeout(r, 1300));
    if (API.real) API.call('/api/power', { action: a }).catch(() => {}); else setTimeout(() => location.reload(), 900);
  },
  lock() { const l = $('#lock'); l.classList.remove('out'); l.style.display = ''; this.clock(); },

  /* ---------- alt-tab ---------- */
  switcher(list, dir) {
    const sw = $('#switcher');
    if (!this.swState) { this.swState = { list, i: 0 }; }
    const s = this.swState; s.i = (s.i + dir + s.list.length) % s.list.length; if (s.i === 0 && dir > 0 && s.list.length > 1) s.i = 1;
    sw.innerHTML = s.list.map((w, i) => `<div class="si${i === s.i ? ' sel' : ''}">${Ico.app(w.appId)}<span>${(w.title || w.app.name).replace(/</g, '&lt;')}</span></div>`).join(''); sw.classList.add('on');
  },
  commitSwitch() { const s = this.swState; if (!s) return; this.swState = null; $('#switcher').classList.remove('on'); WM.focus(s.list[s.i]); },

  /* ---------- klavye ---------- */
  keys() {
    let metaAlone = false;
    addEventListener('keydown', e => {
      if (e.key === 'Meta') { metaAlone = true; return; } metaAlone = false;
      const inField = /INPUT|TEXTAREA/.test(e.target.tagName) || e.target.closest && e.target.closest('.xterm');
      if (e.key === 'Escape') { Menu.hide(); if ($('#launcher').classList.contains('on')) Shell.toggleLauncher(false); Shell.toggleCC(false); if (document.body.classList.contains('mc')) WM.toggleMC(); return; }
      if ((e.ctrlKey || e.altKey) && e.code === 'Space') { e.preventDefault(); return Shell.toggleLauncher(); }
      if (e.ctrlKey && e.altKey && e.key.toLowerCase() === 't') { e.preventDefault(); return WM.open('terminal'); }
      if (e.altKey && e.key === 'Tab') { e.preventDefault(); return WM.cycle(e.shiftKey ? -1 : 1); }
      if (e.altKey && e.key === 'F4') { e.preventDefault(); return WM.closeActive(); }
      if (e.key === 'F3' || (e.ctrlKey && e.key === 'ArrowUp' && !inField)) { e.preventDefault(); return WM.toggleMC(); }
      if (e.metaKey && WM.active && ['ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown'].includes(e.key)) { e.preventDefault(); const w = WM.active; return { ArrowLeft: () => WM.snap(w, 'l'), ArrowRight: () => WM.snap(w, 'r'), ArrowUp: () => WM.toggleMax(w, true), ArrowDown: () => w.max || w.snapped ? WM.toggleMax(w) : WM.minimize(w) }[e.key](); }
      if ($('#launcher').classList.contains('on')) {
        const l = $$('.la', $('#lgrid'));
        if (e.key === 'Enter') { const t = l[this.lsel]; if (t) { Shell.toggleLauncher(false); Shell.launch(t._e); } }
        else if (e.key === 'ArrowRight') { this.lsel = Math.min(l.length - 1, this.lsel + 1); this.lhi(); e.preventDefault(); }
        else if (e.key === 'ArrowLeft') { this.lsel = Math.max(0, this.lsel - 1); this.lhi(); e.preventDefault(); }
      }
    }, true);
    addEventListener('keyup', e => {
      if (e.key === 'Meta' && metaAlone) { metaAlone = false; Shell.toggleLauncher(); }
      if (e.key === 'Alt') Shell.commitSwitch();
    }, true);
    addEventListener('contextmenu', e => { if (!e.target.closest('.win,#dock,.fi,#ctx')) { e.preventDefault(); if (e.target.closest('#desktop') && !e.target.closest('#launcher,#menubar')) Menu.show(e.clientX, e.clientY, [{ label: 'Duvar kağıdını değiştir…', fn: () => WM.open('settings') }, { label: 'Terminal aç', fn: () => WM.open('terminal') }, { label: 'Dosyalar', fn: () => WM.open('files') }, '-', { label: 'Mission Control', fn: () => WM.toggleMC() }]); } });
  },

  /* ---------- olaylar ---------- */
  wire() {
    $('#lsearch').addEventListener('input', e => Shell.fillLauncher(e.target.value));
    $('#launcher').addEventListener('pointerdown', e => { if (e.target.id === 'launcher' || e.target.id === 'lgrid') Shell.toggleLauncher(false); });
    $('#mcdim').addEventListener('click', () => WM.toggleMC());
    document.addEventListener('pointerdown', e => { if (!e.target.closest('#cc,[data-t=cc],.clk')) Shell.toggleCC(false); }, true);
    $('#cc').addEventListener('click', e => {
      const t = e.target.closest('[data-tile]'), u = e.target.closest('[data-mode]'), p = e.target.closest('[data-p]');
      if (t) { const k = t.dataset.tile; if (k === 'theme') Settings.set('theme', Settings.get('theme') === 'dark' ? 'light' : 'dark'); else if (k === 'perf') Settings.set('perf', document.body.classList.contains('perf') ? 'off' : 'on'); else { Settings.set(k, !Settings.get(k)); if (API.real) API.call('/api/level', { key: k, value: Settings.get(k) }).catch(() => {}); } this.buildCC(); setTimeout(() => this.syncNet(), 1500); }
      if (u) { Settings.set('ui', u.dataset.mode); this.buildCC(); }
      if (p) Shell.power(p.dataset.p);
    });
    $('#cc').addEventListener('input', e => { const r = e.target.closest('[data-sl]'); if (r) { r.style.setProperty('--v', r.value + '%'); Shell.setLevel(r.dataset.sl, +r.value); } });
    document.addEventListener('orbix:settings', e => { if (e.detail === 'ui') { if (API.real) API.call('/api/ui', { mode: Settings.get('ui') }).catch(() => {}); this.buildMenubar(); this.render(); $$('.dk').forEach(d => { d.style.width = d.style.height = ''; }); } });
    addEventListener('resize', () => WM.wins.forEach(w => w.max && WM.toggleMax(w, true)));
    const lock = $('#lock'); const unlock = () => { lock.classList.add('out'); setTimeout(() => lock.style.display = 'none', 800); };
    lock.addEventListener('click', unlock); addEventListener('keydown', e => { if (lock.style.display !== 'none' && !lock.classList.contains('out')) unlock(); }, true);
  },
  async pollNative() {
    if (!API.real) return;
    const tick = async () => {
      try { const w = await API.call('/api/windows'); const s = JSON.stringify(w); if (s !== this._nw) { this._nw = s; this.nativeWins = w; this.render(); } } catch (e) {}
      try { const s = await API.call('/api/sys'); if (s.battery != null) { const b = $('.batt'); if (b) { b.style.display = 'flex'; $('.bp', b).textContent = s.battery + '%'; } } } catch (e) {}
    };
    tick(); setInterval(tick, 2000);
  },

  /* ---------- disk takılıp çıkarılınca ---------- */
  async pollDisks() {
    if (!API.real) return;
    let known = null, names = {};
    const tick = async () => {
      let d; try { d = await API.call('/api/disks'); } catch (e) { return; }
      const now = new Set(d.map(x => x.path)); let changed = false;
      if (known) {
        for (const x of d) if (!known.has(x.path)) {
          changed = true; notify(x.removable ? 'Aygıt takıldı' : 'Disk bulundu', `${x.name} · ${fmtSize(x.size)}`, Ico.app('files'));
          if (x.removable && !x.mount) { try { await API.call('/api/disks/mount', { path: x.path }); } catch (e) {} }
        }
        known.forEach(p => { if (!now.has(p)) { changed = true; notify('Aygıt çıkarıldı', names[p] || p, Ico.app('files')); } });
      }
      d.forEach(x => { names[x.path] = x.name; }); known = now;
      if (changed) document.dispatchEvent(new CustomEvent('orbix:disks'));
    };
    tick(); setInterval(tick, 3000);
  },
  /* gerçek Wi-Fi / Bluetooth durumunu anahtarlara yansıt */
  async syncNet() {
    if (!API.real) return;
    try {
      const w = await API.call('/api/wifi/status'), b = await API.call('/api/bt/status');
      Settings.d.wifi = !!w.enabled; Settings.d.bt = !!b.powered; this._net = { w, b };
      const t = $('[data-tile=wifi]'); if (t) { t.classList.toggle('act', !!w.enabled); $('small', t).textContent = !w.available ? 'Aygıt yok' : w.enabled ? (w.active || 'Açık') : 'Kapalı'; }
      const tb = $('[data-tile=bt]'); if (tb) { tb.classList.toggle('act', !!b.powered); $('small', tb).textContent = !b.available ? 'Aygıt yok' : b.powered ? 'Açık' : 'Kapalı'; }
    } catch (e) {}
  },

  /* ---------- açılış ---------- */
  async start() {
    Settings.apply();
    $('#dock').innerHTML = '';
    WM.layer = $('#windows');
    await API.init();
    try { this.native = API.real ? (await API.call('/api/apps')).apps : DEMO_NATIVE; } catch (e) { this.native = []; }
    const pins = ['firefox', 'chromium', 'firefox-esr']; this.native.forEach(n => { n.pin = pins.some(p => n.id.toLowerCase().startsWith(p)); });
    if (this.native.filter(n => n.pin).length > 1) { let f = false; this.native.forEach(n => { if (n.pin) { if (f) n.pin = false; f = true; } }); }
    if (API.real) API.call('/api/ui', { mode: Settings.get('ui') }).catch(() => {});
    this.buildMenubar(); this.render(); this.magnify(); this.keys(); this.wire(); this.pollNative(); this.pollDisks(); this.syncNet();
    setInterval(() => this.clock(), 5000);
    if (API.real) { const s = Settings; API.call('/api/level', { key: 'get' }).then(v => { if (v && v.vol != null) { s.d.vol = v.vol; } if (v && v.bri != null) s.d.bri = v.bri; }).catch(() => {}); }
    const skipLock = API.real && API.info.live;
    await new Promise(r => setTimeout(r, Settings.get('perf') === 'on' ? 400 : 2900));
    $('#boot').classList.add('done'); $('#desktop').classList.add('on');
    if (skipLock) { $('#lock').style.display = 'none'; } else { this.clock(); }
    setTimeout(() => { $('#boot').remove(); }, 1200);
    if (API.real === false) setTimeout(() => notify('ORBIX demo', 'Bu sürüm tarayıcıda çalışıyor. Gerçek sistemde dosyalar, terminal ve uygulamalar canlıdır.'), 2600);
    else setTimeout(() => notify('Hoş geldin', `${API.info.user}, ORBIX hazır.`, Ico.app('about')), 1400);
    window.ORBIX_READY = true;
  }
};
addEventListener('DOMContentLoaded', () => Shell.start());
