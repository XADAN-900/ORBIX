/* ORBIX — ayarlar, menüler, bildirimler ve pencere yöneticisi */
'use strict';

/* ---- ayarlar ---- */
const Settings = {
  d: Object.assign({ ui: 'aero', theme: 'dark', accent: '#0a84ff', wp: 'aurora', perf: 'auto', vol: 60, bri: 80, wifi: true, bt: false }, (() => { try { return JSON.parse(localStorage.getItem('orbix.settings') || '{}'); } catch (e) { return {}; } })()),
  get(k) { return this.d[k]; },
  set(k, v) { this.d[k] = v; try { localStorage.setItem('orbix.settings', JSON.stringify(this.d)); } catch (e) {} this.apply(); document.dispatchEvent(new CustomEvent('orbix:settings', { detail: k })); },
  /* ekran kartı yoksa (sanal makine, sürücüsüz) tarayıcı işlemciyle çizer: bulanıklık çok pahalıdır */
  softGL() {
    if (this._gl === undefined) { try { const g = document.createElement('canvas').getContext('webgl'), x = g && g.getExtension('WEBGL_debug_renderer_info'); this._gl = !g || /swiftshader|llvmpipe|softpipe|software/i.test(x ? g.getParameter(x.UNMASKED_RENDERER_WEBGL) : ''); g && g.getExtension('WEBGL_lose_context') && g.getExtension('WEBGL_lose_context').loseContext(); } catch (e) { this._gl = true; } }
    return this._gl;
  },
  lowEnd() { return (navigator.hardwareConcurrency || 4) <= 2 || (navigator.deviceMemory || 4) <= 2 || this.softGL(); },
  /* full: bulanık cam + hareketli duvar kağıdı · smooth: bütün animasyonlar, bulanıklık yok · light: animasyon da yok */
  tier() {
    const p = this.d.perf;
    if (p === 'on') return 'light'; if (p === 'off') return 'full'; if (p === 'smooth') return 'smooth';
    return new URLSearchParams(location.search).has('hafif') ? 'light' : this.lowEnd() ? 'smooth' : 'full';
  },
  apply() {
    const b = document.body, d = this.d, t = this.tier();
    b.dataset.ui = d.ui; b.dataset.theme = d.theme; b.dataset.wp = d.wp;
    b.classList.toggle('perf', t === 'light'); b.classList.toggle('lite', t !== 'full');
    document.documentElement.style.setProperty('--accent', d.accent);
  }
};

/* ---- bağlam / açılır menü ---- */
const Menu = {
  el: null,
  show(x, y, items) {
    const m = this.el || (this.el = $('#ctx')); m.innerHTML = '';
    items.forEach(it => {
      if (it === '-') return m.appendChild(el('hr'));
      const d = el('div', it.dis ? 'dis' : '', `<span>${esc(it.label)}</span><span style="opacity:.55">${it.key || ''}</span>`);
      d.onclick = () => { this.hide(); it.fn && it.fn(); };
      m.appendChild(d);
    });
    m.classList.add('on');
    const r = m.getBoundingClientRect();
    m.style.left = clamp(x, 4, innerWidth - r.width - 4) + 'px';
    m.style.top = clamp(y, 4, innerHeight - m.offsetHeight - 4) + 'px'; Shell.overlay();
  },
  hide() { const m = this.el || $('#ctx'); if (m.classList.contains('on')) { m.classList.remove('on'); Shell.overlay(); } }
};
document.addEventListener('pointerdown', e => { if (!e.target.closest('#ctx')) Menu.hide(); }, true);

/* ---- bildirim ---- */
function notify(title, text, icon) {
  const n = el('div', 'note', `${icon || Ico.app('about')}<div><b>${esc(title)}</b><span>${esc(text || '')}</span></div>`);
  $('#notifs').appendChild(n); Shell.overlay();
  setTimeout(() => { n.classList.add('out'); setTimeout(() => { n.remove(); Shell.overlay(); }, 400); }, 4200);
}

/* ---- pencere yöneticisi ---- */
const WM = {
  wins: new Map(), n: 0, z: 10, active: null, mru: [],
  layer: null,
  bounds() {
    const cs = getComputedStyle(document.body);
    const top = parseInt(cs.getPropertyValue('--top')) || 0, bottom = parseInt(cs.getPropertyValue('--bottom')) || 0;
    return { x: 0, y: top, w: innerWidth, h: innerHeight - top - bottom };
  },
  open(appId, opts = {}) {
    const app = Apps[appId]; if (!app) return;
    if (app.single) { const ex = [...this.wins.values()].find(w => w.appId === appId); if (ex) { this.restore(ex); this.focus(ex); return ex; } }
    const B = this.bounds();
    const id = ++this.n;
    const w = Math.min(app.w || 760, B.w - 40), h = Math.min(app.h || 500, B.h - 30);
    const off = (this.n % 7) * 30;
    const win = { id, appId, app, x: clamp(Math.round((B.w - w) / 2) - 60 + off, 8, B.w - w), y: clamp(B.y + Math.min(34, Math.round((B.h - h) / 2)) + off, B.y, Math.max(B.y, B.y + B.h - h - 6)), w, h, max: false, min: false, prev: null };
    const e = el('div', 'win opening');
    e.innerHTML = `<div class="tb"><div class="ctl"><i class="x"></i><i class="m"></i><i class="z"></i></div><div class="ttl"></div><div class="tbx"></div></div><div class="wc"></div>` +
      ['n', 's', 'e', 'w', 'ne', 'nw', 'se', 'sw'].map(d => `<div class="rz ${d}" data-d="${d}"></div>`).join('');
    win.el = e; win.content = $('.wc', e); win.tbx = $('.tbx', e);
    $('.ttl', e).textContent = opts.title || app.name;
    this.layer.appendChild(e); this.wins.set(id, win);
    this.place(win); this.focus(win);
    win.ctx = {
      win, el: win.content, opts, tbx: win.tbx,
      setTitle: t => { $('.ttl', e).textContent = t; win.title = t; Shell.render(); },
      close: () => this.close(win)
    };
    try { app.create(win.ctx); } catch (err) { console.error(err); win.content.textContent = T("App error: ") + err.message; }
    e.addEventListener('animationend', ev => { if (ev.animationName === 'winIn') e.classList.remove('opening'); });
    this.bind(win);
    if (opts.max) this.toggleMax(win, true);
    Shell.render(); Shell.bounce(appId);
    return win;
  },
  place(w) { Shell.overlay(); w.el.style.width = w.w + 'px'; w.el.style.height = w.h + 'px'; w.el.style.translate = `${w.x}px ${w.y}px`; },
  bind(win) {
    const e = win.el, tb = $('.tb', e);
    e.addEventListener('pointerdown', () => this.focus(win), true);
    $('.x', e).onclick = ev => { ev.stopPropagation(); this.close(win); };
    $('.m', e).onclick = ev => { ev.stopPropagation(); this.minimize(win); };
    $('.z', e).onclick = ev => { ev.stopPropagation(); this.toggleMax(win); };
    $('.ctl', e).addEventListener('pointerdown', ev => ev.stopPropagation());
    tb.addEventListener('dblclick', ev => { if (!ev.target.closest('.ctl,.tbx')) this.toggleMax(win); });
    tb.addEventListener('pointerdown', ev => { if (ev.button !== 0 || ev.target.closest('.ctl,.tbx')) return; this.drag(win, ev); });
    e.addEventListener('contextmenu', ev => { if (ev.target.closest('.tb')) { ev.preventDefault(); Menu.show(ev.clientX, ev.clientY, [{ label: T("Minimize"), fn: () => this.minimize(win) }, { label: win.max ? T("Restore") : T("Maximize"), fn: () => this.toggleMax(win) }, '-', { label: T("Snap left"), fn: () => this.snap(win, 'l') }, { label: T("Snap right"), fn: () => this.snap(win, 'r') }, '-', { label: T("Close"), key: 'Alt+F4', fn: () => this.close(win) }]); } });
    $$('.rz', e).forEach(h => h.addEventListener('pointerdown', ev => { if (ev.button === 0) this.resize(win, h.dataset.d, ev); }));
  },
  drag(win, ev) {
    const B = this.bounds(); let moved = false, zone = null, raf = 0;
    const sx = ev.clientX, sy = ev.clientY; let ox = win.x, oy = win.y;
    const mv = e => {
      if (!moved && Math.hypot(e.clientX - sx, e.clientY - sy) < 4) return;
      if (!moved) {
        moved = true; document.body.classList.add('dragging'); Shell.overlay();
        if (win.max) { const r = win.prev; const fx = (sx) / win.w; win.max = false; win.el.classList.remove('max'); win.w = r.w; win.h = r.h; ox = win.x = clamp(sx - r.w * fx, 0, innerWidth - r.w); oy = win.y = B.y; win.el.style.width = win.w + 'px'; win.el.style.height = win.h + 'px'; }
        else if (win.snapped) { win.snapped = false; const r = win.prev; if (r) { const fx = sx - win.x; win.w = r.w; win.h = r.h; ox = win.x = e.clientX - r.w * (fx / win.el.offsetWidth); win.el.style.width = win.w + 'px'; win.el.style.height = win.h + 'px'; } }
      }
      win.x = ox + (e.clientX - sx); win.y = clamp(oy + (e.clientY - sy), B.y > 0 ? B.y : 0, innerHeight - 40);
      zone = this.zoneAt(e.clientX, e.clientY);
      if (!raf) raf = requestAnimationFrame(() => { raf = 0; win.el.style.translate = `${Math.round(win.x)}px ${Math.round(win.y)}px`; this.showSnap(up.done ? null : zone); });
    };
    const up = () => {
      up.done = true; removeEventListener('pointermove', mv); removeEventListener('pointerup', up);
      document.body.classList.remove('dragging'); this.showSnap(null);
      if (moved && zone) this.snap(win, zone); else if (moved) { win.x = Math.round(win.x); win.y = Math.round(win.y); this.place(win); }
      Shell.overlay();
    };
    addEventListener('pointermove', mv); addEventListener('pointerup', up);
  },
  zoneAt(x, y) {
    const t = 6, B = this.bounds(); if (y > B.y + B.h + 30) return null;
    const L = x <= t, R = x >= innerWidth - t, T = y <= t;
    if (T && L) return 'tl'; if (T && R) return 'tr'; if (T) return 'max';
    if (L) return 'l'; if (R) return 'r'; return null;
  },
  zoneRect(z) {
    const B = this.bounds(), hw = Math.floor(B.w / 2), hh = Math.floor(B.h / 2), g = 6;
    const m = { l: [B.x + g, B.y + g, hw - g * 1.5, B.h - g * 2], r: [B.x + hw + g / 2, B.y + g, hw - g * 1.5, B.h - g * 2], max: [B.x, B.y, B.w, B.h], tl: [g, B.y + g, hw - g * 1.5, hh - g * 1.5], tr: [hw + g / 2, B.y + g, hw - g * 1.5, hh - g * 1.5], bl: [g, B.y + hh + g / 2, hw - g * 1.5, hh - g * 1.5], br: [hw + g / 2, B.y + hh + g / 2, hw - g * 1.5, hh - g * 1.5] }[z];
    return m && { x: m[0], y: m[1], w: m[2], h: m[3] };
  },
  showSnap(z) {
    const s = $('#snap'); if (!z) return s.classList.remove('on');
    const r = this.zoneRect(z); Object.assign(s.style, { left: r.x + 'px', top: r.y + 'px', width: r.w + 'px', height: r.h + 'px' }); s.classList.add('on');
  },
  geo(win) { win.el.classList.add('geo'); clearTimeout(win._g); win._g = setTimeout(() => win.el.classList.remove('geo'), 420); },
  snap(win, z) {
    if (z === 'max') return this.toggleMax(win, true);
    if (!win.max && !win.snapped) win.prev = { x: win.x, y: win.y, w: win.w, h: win.h };
    const r = this.zoneRect(z); if (!r) return;
    this.geo(win); win.max = false; win.snapped = true; win.el.classList.remove('max');
    Object.assign(win, { x: r.x, y: r.y, w: r.w, h: r.h }); this.place(win); win.ctx && win.app.onresize && win.app.onresize(win.ctx);
  },
  toggleMax(win, force) {
    const B = this.bounds(); this.geo(win);
    if (win.max && !force) { const r = win.prev; win.max = false; win.el.classList.remove('max'); Object.assign(win, r); }
    else {
      if (!win.max) { if (!win.snapped) win.prev = { x: win.x, y: win.y, w: win.w, h: win.h }; }
      win.snapped = false; win.max = true; win.el.classList.add('max'); Object.assign(win, { x: B.x, y: B.y, w: B.w, h: B.h });
    }
    this.place(win); win.app.onresize && win.app.onresize(win.ctx);
  },
  resize(win, d, ev) {
    ev.preventDefault(); ev.stopPropagation(); document.body.classList.add('dragging'); Shell.overlay();
    let raf = 0; const s = { x: ev.clientX, y: ev.clientY, wx: win.x, wy: win.y, ww: win.w, wh: win.h }, mn = { w: 300, h: 200 };
    win.snapped = false;
    const mv = e => {
      const dx = e.clientX - s.x, dy = e.clientY - s.y;
      if (d.includes('e')) win.w = Math.max(mn.w, s.ww + dx);
      if (d.includes('s')) win.h = Math.max(mn.h, s.wh + dy);
      if (d.includes('w')) { const nw = Math.max(mn.w, s.ww - dx); win.x = s.wx + (s.ww - nw); win.w = nw; }
      if (d.includes('n')) { const nh = Math.max(mn.h, s.wh - dy); win.y = Math.max(0, s.wy + (s.wh - nh)); win.h = nh; }
      if (!raf) raf = requestAnimationFrame(() => { raf = 0; this.place(win); win.app.onresize && win.app.onresize(win.ctx); });
    };
    const up = () => { document.body.classList.remove('dragging'); Shell.overlay(); removeEventListener('pointermove', mv); removeEventListener('pointerup', up); };
    addEventListener('pointermove', mv); addEventListener('pointerup', up);
  },
  focus(win) {
    if (!win || !this.wins.has(win.id)) return;
    if (win.min) this.restore(win);
    this.active = win; win.el.style.zIndex = ++this.z;
    this.wins.forEach(w => w.el.classList.toggle('inactive', w !== win));
    this.mru = [win.id, ...this.mru.filter(i => i !== win.id)];
    Shell.render();
  },
  targetRect(win) {
    const t = $(`[data-app="${win.appId}"]`, $('#dock')) || $(`[data-win="${win.id}"]`, $('#tasks')) || $('#dock');
    const r = t.getBoundingClientRect(); return { cx: r.left + r.width / 2, cy: r.top + r.height / 2 };
  },
  minimize(win) {
    if (win.min) return; const wr = win.el.getBoundingClientRect(), t = this.targetRect(win);
    win.min = true; win.el.classList.add('mini');
    win.el.style.transformOrigin = '50% 50%';
    win.el.style.transform = `translate(${t.cx - (wr.left + wr.width / 2)}px,${t.cy - (wr.top + wr.height / 2)}px) scale(.06,.04)`;
    win.el.style.opacity = '0';
    setTimeout(() => { if (win.min) win.el.style.visibility = 'hidden'; }, 480);
    if (this.active === win) { this.active = null; const nx = [...this.mru].map(i => this.wins.get(i)).find(w => w && !w.min); nx && this.focus(nx); }
    Shell.render();
  },
  restore(win) {
    if (!win.min) return; win.min = false; win.el.style.visibility = '';
    requestAnimationFrame(() => { win.el.style.transform = ''; win.el.style.opacity = ''; });
    setTimeout(() => win.el.classList.remove('mini'), 520);
  },
  close(win) {
    if (!this.wins.has(win.id)) return;
    win.app.destroy && win.app.destroy(win.ctx);
    win.el.classList.remove('opening'); win.el.classList.add('closing');
    this.wins.delete(win.id); this.mru = this.mru.filter(i => i !== win.id);
    setTimeout(() => win.el.remove(), 290);
    if (this.active === win) { this.active = null; const nx = this.mru.map(i => this.wins.get(i)).find(w => w && !w.min); nx && this.focus(nx); }
    Shell.render();
  },
  closeActive() { this.active && this.close(this.active); },
  toggleMC() {
    const on = !document.body.classList.contains('mc');
    if (on) {
      const list = [...this.wins.values()].filter(w => !w.min); if (!list.length) return;
      document.body.classList.add('mc'); this.mcList = list; Shell.overlay();
      const B = { x: 40, y: 70, w: innerWidth - 80, h: innerHeight - 150 };
      const cols = Math.ceil(Math.sqrt(list.length * B.w / B.h)), rows = Math.ceil(list.length / cols);
      const cw = B.w / cols, ch = B.h / rows;
      list.forEach((w, i) => {
        const c = i % cols, r = Math.floor(i / cols), s = Math.min((cw - 30) / w.w, (ch - 50) / w.h, 1);
        const cx = B.x + c * cw + cw / 2, cy = B.y + r * ch + ch / 2;
        w.el.style.transform = `translate(${cx - (w.x + w.w / 2)}px,${cy - (w.y + w.h / 2)}px) scale(${s})`;
        w.el._mc = () => { this.toggleMC(); this.focus(w); };
        w.el.addEventListener('click', w.el._mc);
        const lb = el('div', 'mclabel', w.title || w.app.name); lb.style.left = (cx - 100) + 'px'; lb.style.top = (cy + (w.h * s) / 2 + 8) + 'px'; lb.style.width = '200px'; lb.className = 'mclabel mcl'; document.body.appendChild(lb);
      });
    } else {
      document.body.classList.remove('mc'); Shell.overlay(); $$('.mcl').forEach(x => x.remove());
      (this.mcList || []).forEach(w => { w.el.style.transform = ''; w.el._mc && w.el.removeEventListener('click', w.el._mc); });
    }
  },
  cycle(dir = 1) {
    const list = this.mru.map(i => this.wins.get(i)).filter(Boolean); if (list.length < 2) return;
    Shell.switcher(list, dir);
  }
};
