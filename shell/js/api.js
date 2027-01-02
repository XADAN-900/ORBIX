/* ORBIX — ikonlar ve arka uç (orbixd) bağlantısı. Arka uç yoksa tarayıcıda demo modu çalışır. */
'use strict';
const $ = (s, r = document) => r.querySelector(s);
const $$ = (s, r = document) => [...r.querySelectorAll(s)];
const el = (tag, cls, html) => { const e = document.createElement(tag); if (cls) e.className = cls; if (html != null) e.innerHTML = html; return e; };
const clamp = (v, a, b) => Math.max(a, Math.min(b, v));

/* ---- ikonlar: gradyanlı yuvarlak kare + beyaz çizgi simge ---- */
const GLYPH = {
  store: '<path d="M5 8h14l-1 12H6zM9 8V7a3 3 0 0 1 6 0v1"/>', check: '<path d="M5 12.5l4.5 4.5L19 7.5"/>', book: '<path d="M12 6c-2-1.5-5-2-8-1.5v13c3-.5 6 0 8 1.5 2-1.5 5-2 8-1.5v-13c-3-.5-6 0-8 1.5zM12 6v13"/>', usb: '<rect x="7" y="9" width="10" height="12" rx="2"/><path d="M9 9V3h6v6"/>',
  files: '<path d="M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/>',
  terminal: '<path d="M5 7l5 5-5 5M12 18h7"/>',
  notes: '<path d="M7 3h8l4 4v14H7zM14 3v5h5M10 13h6M10 17h6"/>',
  calc: '<rect x="6" y="3" width="12" height="18" rx="2"/><path d="M9 7h6M9 12h1M14 12h1M9 16h1M14 16h1"/>',
  settings: '<path d="M4 7h9M17 7h3M4 17h3M11 17h9"/><circle cx="15" cy="7" r="2"/><circle cx="9" cy="17" r="2"/>',
  monitor: '<path d="M3 13h4l3-7 4 12 3-5h4"/>',
  clock: '<circle cx="12" cy="12" r="8.5"/><path d="M12 7v5l3 2"/>',
  about: '<circle cx="12" cy="12" r="8.5"/><path d="M12 11v6M12 7.5v.2"/>',
  launcher: '<rect x="4" y="4" width="6.5" height="6.5" rx="1.6"/><rect x="13.5" y="4" width="6.5" height="6.5" rx="1.6"/><rect x="4" y="13.5" width="6.5" height="6.5" rx="1.6"/><rect x="13.5" y="13.5" width="6.5" height="6.5" rx="1.6"/>',
  mc: '<rect x="3" y="5" width="8" height="6" rx="1.5"/><rect x="13" y="5" width="8" height="6" rx="1.5"/><rect x="3" y="13" width="18" height="6" rx="1.5"/>',
  trash: '<path d="M4 7h16M9 7V4h6v3M6 7l1 13h10l1-13"/>',
  app: '<rect x="5" y="5" width="14" height="14" rx="3"/>',
  wifi: '<path d="M2 9a15 15 0 0 1 20 0M5.5 12.5a10 10 0 0 1 13 0M9 16a5 5 0 0 1 6 0"/><path d="M12 19.5v.1"/>',
  bt: '<path d="M7 7l10 10-5 4V3l5 4L7 17"/>',
  sun: '<circle cx="12" cy="12" r="4"/><path d="M12 2v2M12 20v2M2 12h2M20 12h2M5 5l1.5 1.5M17.5 17.5L19 19M5 19l1.5-1.5M17.5 6.5L19 5"/>',
  vol: '<path d="M4 9v6h4l5 4V5L8 9zM16.5 9a4 4 0 0 1 0 6M19 6.5a8 8 0 0 1 0 11"/>',
  moon: '<path d="M20 14.5A8 8 0 1 1 9.5 4a6.5 6.5 0 0 0 10.5 10.5z"/>',
  bolt: '<path d="M13 2L4 14h7l-1 8 9-12h-7z"/>',
  bat: '<rect x="2" y="8" width="17" height="9" rx="2"/><path d="M22 11v3"/>',
  back: '<path d="M15 5l-7 7 7 7"/>', fwd: '<path d="M9 5l7 7-7 7"/>', up: '<path d="M5 15l7-7 7 7"/>',
  plus: '<path d="M12 5v14M5 12h14"/>', grid: '<path d="M4 4h6v6H4zM14 4h6v6h-6zM4 14h6v6H4zM14 14h6v6h-6z"/>',
  list: '<path d="M4 6h16M4 12h16M4 18h16"/>', home: '<path d="M4 11l8-7 8 7v9h-5v-6H9v6H4z"/>',
  doc: '<path d="M7 3h8l4 4v14H7zM14 3v5h5"/>', img: '<rect x="3" y="4" width="18" height="16" rx="2"/><circle cx="9" cy="10" r="2"/><path d="M21 17l-5-5-9 8"/>',
  down: '<path d="M12 4v12M6 11l6 6 6-6M5 20h14"/>', desk: '<rect x="3" y="4" width="18" height="12" rx="2"/><path d="M8 20h8M12 16v4"/>',
  disk: '<rect x="3" y="6" width="18" height="12" rx="2"/><path d="M7 14h.01M11 14h6"/>', eject: '<path d="M5 15l7-9 7 9zM5 19h14"/>', lock: '<rect x="5" y="11" width="14" height="9" rx="2"/><path d="M8 11V8a4 4 0 0 1 8 0v3"/>',
  star: '<path d="M12 3.5l2.6 5.4 5.9.8-4.3 4.1 1 5.9-5.2-2.8-5.2 2.8 1-5.9L3.5 9.7l5.9-.8z"/>', globe: '<circle cx="12" cy="12" r="8.5"/><path d="M3.5 12h17M12 3.5c5 5 5 12 0 17M12 3.5c-5 5-5 12 0 17"/>', film: '<path d="M9 18V6l10-2v12"/><circle cx="6.5" cy="18" r="2.5"/><circle cx="16.5" cy="16" r="2.5"/>', brush: '<path d="M14 4l6 6-9 9H5v-6zM12 6l6 6"/>', code: '<path d="M8 7l-5 5 5 5M16 7l5 5-5 5M13.5 5l-3 14"/>', game: '<rect x="3" y="8" width="18" height="10" rx="5"/><path d="M8 11v4M6 13h4M15 12h.01M17.5 14.5h.01"/>', tool: '<path d="M14.5 6.5a4 4 0 0 0-5 5L4 17l3 3 5.5-5.5a4 4 0 0 0 5-5L15 12l-3-3z"/>', logout: '<path d="M10 4H5v16h5M15 8l4 4-4 4M19 12H9"/>', restart: '<path d="M19 12a7 7 0 1 1-2.2-5.1M19 4v4h-4"/>',
  power: '<path d="M12 3v9"/><path d="M6.5 6.5a8 8 0 1 0 11 0"/>', search: '<circle cx="11" cy="11" r="7"/><path d="M20 20l-4-4"/>'
};
const GRAD = {
  store: ['#39c2ff', '#0a6cff'],
  files: ['#4cc2ff', '#1f6bff'], terminal: ['#3a3f52', '#14161f'], notes: ['#ffd84a', '#ff9f1a'], calc: ['#ff9b3d', '#ff5a36'],
  settings: ['#9aa3b8', '#5a6278'], monitor: ['#38e0a4', '#13a07a'], clock: ['#7b8cff', '#4b3fd6'], about: ['#8ec5ff', '#5a7bff'],
  launcher: ['#7a7fff', '#a15bff'], mc: ['#5fb0ff', '#6b5bff'], trash: ['#b7bdcd', '#7d8499'], app: ['#8a93ad', '#566079']
};
const Ico = {
  glyph: (n, cls = '') => `<svg class="${cls}" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">${GLYPH[n] || ''}</svg>`,
  app(n, color) {
    const g = GRAD[n] || GRAD.app, id = 'g' + Math.random().toString(36).slice(2, 8);
    const [a, b] = color || g;
    return `<svg viewBox="0 0 64 64"><defs><linearGradient id="${id}" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="${a}"/><stop offset="1" stop-color="${b}"/></linearGradient><linearGradient id="${id}s" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".38"/><stop offset=".5" stop-color="#fff" stop-opacity="0"/></linearGradient></defs><rect x="2" y="2" width="60" height="60" rx="15" fill="url(#${id})"/><rect x="2" y="2" width="60" height="60" rx="15" fill="url(#${id}s)"/><rect x="2.5" y="2.5" width="59" height="59" rx="14.5" fill="none" stroke="#fff" stroke-opacity=".22"/><g transform="translate(14 14) scale(1.5)" fill="none" stroke="#fff" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round">${GLYPH[n] || GLYPH.app}</g></svg>`;
  },
  letter(ch, seed) {
    const hues = [210, 260, 330, 20, 150, 190, 40]; const h = hues[(seed || 0) % hues.length], id = 'l' + Math.random().toString(36).slice(2, 8);
    return `<svg viewBox="0 0 64 64"><defs><linearGradient id="${id}" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="hsl(${h} 80% 62%)"/><stop offset="1" stop-color="hsl(${h + 30} 70% 42%)"/></linearGradient></defs><rect x="2" y="2" width="60" height="60" rx="15" fill="url(#${id})"/><text x="32" y="43" text-anchor="middle" font-size="30" font-weight="600" fill="#fff" font-family="Inter,sans-serif">${ch}</text></svg>`;
  },
  folder: `<svg viewBox="0 0 64 64"><path d="M6 16a5 5 0 0 1 5-5h13l6 6h23a5 5 0 0 1 5 5v27a5 5 0 0 1-5 5H11a5 5 0 0 1-5-5z" fill="#3c8dff"/><path d="M6 24a5 5 0 0 1 5-5h42a5 5 0 0 1 5 5v22a5 5 0 0 1-5 5H11a5 5 0 0 1-5-5z" fill="#63b2ff"/></svg>`,
  file: (ext) => `<svg viewBox="0 0 64 64"><path d="M14 6h25l13 13v35a4 4 0 0 1-4 4H14a4 4 0 0 1-4-4V10a4 4 0 0 1 4-4z" fill="#e9edf5"/><path d="M39 6l13 13H43a4 4 0 0 1-4-4z" fill="#b9c3d8"/><text x="31" y="47" text-anchor="middle" font-size="11" font-weight="700" fill="#5b6785" font-family="Inter,sans-serif">${(ext || '').slice(0, 4).toUpperCase()}</text></svg>`
};

/* ---- arka uç ---- */
const API = {
  real: false, token: window.ORBIX_TOKEN || '', info: null,
  async init() {
    try {
      const r = await this.call('/api/info');
      if (r && r.hostname) { this.real = true; this.info = r; }
    } catch (e) { this.real = false; }
    if (!this.real) this.info = { hostname: 'orbix-demo', user: 'orbix', live: false, version: '1.0', demo: true };
    return this.real;
  },
  async call(path, body) {
    const o = { headers: { 'X-Orbix-Token': this.token } };
    if (body !== undefined) { o.method = 'POST'; o.headers['Content-Type'] = 'application/json'; o.body = JSON.stringify(body); }
    const r = await fetch(path, o);
    if (!r.ok) throw new Error(Terr(await r.text()));
    const ct = r.headers.get('content-type') || '';
    return ct.includes('json') ? r.json() : r.text();
  },
  /* kalıcı bağlantı: pencere/disk olayları ve terminal. Koparsa kendisi yeniden bağlanır. */
  ws(q, onmsg, onclose) {
    const w = new WebSocket(`ws://${location.host}/api/ws?${q}&t=${encodeURIComponent(this.token)}`);
    w.onmessage = e => onmsg(e.data); w.onclose = () => onclose && onclose(); return w;
  },
  rawUrl: (p) => `/api/fs/raw?path=${encodeURIComponent(p)}&t=${API.token}`,
  iconUrl: (n) => `/api/icon?name=${encodeURIComponent(n)}&t=${API.token}`
};

const sleep = ms => new Promise(r => setTimeout(r, ms));
const esc = t => String(t == null ? '' : t).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));

/* ---- demo: Wi-Fi, Bluetooth, diskler (gerçek sistemde orbixd'den gelir) ---- */
const DemoNet = {
  wifi: { available: true, enabled: true, active: 'ORBIX-Home', nets: [{ ssid: 'ORBIX-Home', signal: 88, security: 'WPA2' }, { ssid: 'Neighbor_5G', signal: 61, security: 'WPA2' }, { ssid: 'Cafe Open', signal: 42, security: '' }] },
  bt: { available: true, powered: true, devs: [{ mac: 'AA:BB:CC:00:11:22', name: 'Headphones', paired: true, connected: false, icon: 'audio-headset' }, { mac: 'AA:BB:CC:33:44:55', name: 'Wireless Keyboard', paired: false, connected: false, icon: 'input-keyboard' }] },
  disks: [{ path: '/dev/sdb1', name: 'USB DRIVE', size: 15.6e9, fstype: 'vfat', mount: '', removable: true, model: 'Flash Disk', tran: 'usb' }, { path: '/dev/sda3', name: 'Data', size: 200e9, fstype: 'ext4', mount: '/mnt/data', removable: false, model: 'SSD', tran: 'sata' }],
  async call(ep, b = {}) {
    await sleep(350);
    const w = this.wifi, t = this.bt;
    if (ep === 'wifi') return { ...w, nets: w.enabled ? w.nets.map(n => ({ ...n, active: n.ssid === w.active })) : [] };
    if (ep === 'wifi/status') return { available: true, enabled: w.enabled, active: w.active };
    if (ep === 'wifi/connect') { await sleep(900); const n = w.nets.find(x => x.ssid === b.ssid); if (n && n.security && !b.password && n.ssid !== 'Neighbor_5G') throw new Error('Password required'); w.active = b.ssid; return { ok: 1 }; }
    if (ep === 'wifi/disconnect') { w.active = null; return { ok: 1 }; }
    if (ep === 'level') { if (b.key === 'wifi') w.enabled = !!b.value; if (b.key === 'bt') t.powered = !!b.value; return { ok: 1 }; }
    if (ep === 'bt/status') return { available: true, powered: t.powered };
    if (ep === 'bt/devices') return t.devs;
    if (ep === 'bt/scan') return { ok: 1 };
    if (ep === 'bt/action') { await sleep(800); const d = t.devs.find(x => x.mac === b.mac); if (b.action === 'connect') { d.paired = d.connected = true; } else if (b.action === 'disconnect') d.connected = false; else t.devs = t.devs.filter(x => x !== d); return { ok: 1 }; }
    if (ep === 'disks') return this.disks;
    if (ep === 'disks/mount') { const d = this.disks.find(x => x.path === b.path); d.mount = d.mount || '/media/orbix/' + d.name; return { mount: d.mount }; }
    if (ep === 'disks/unmount') { const d = this.disks.find(x => x.path === b.path); d.mount = ''; if (b.eject) this.disks = this.disks.filter(x => x !== d); return { ok: 1 }; }
    throw new Error('demo: ' + ep);
  }
};
/* arayüzün ağ/disk çağrıları: gerçek sistemde /api, tarayıcı demosunda DemoNet */
API.net = (ep, body) => API.real ? API.call('/api/' + ep, body === undefined && !/^(wifi|wifi\/status|bt\/status|bt\/devices|disks)$/.test(ep) ? {} : body) : DemoNet.call(ep, body);

/* ---- demo dosya sistemi ---- */
const DemoFS = {
  home: '/home/orbix',
  tree: {
    '/home/orbix': ['Desktop', 'Documents', 'Downloads', 'Pictures', 'Music', 'Notes.txt'],
    '/home/orbix/Desktop': [], '/home/orbix/Documents': ['Report.txt', 'Ideas.md'], '/home/orbix/Downloads': [],
    '/home/orbix/Pictures': [], '/home/orbix/Music': []
  },
  files: { '/home/orbix/Notes.txt': 'ORBIX demo file.\nOn a real system this is your home folder.', '/home/orbix/Documents/Report.txt': 'Report draft…', '/home/orbix/Documents/Ideas.md': '# Ideas\n- Tomorrow\'s technology today' },
  async list(p) {
    const items = this.tree[p]; if (!items) throw new Error('yok');
    return items.map(n => { const fp = p + '/' + n; const dir = !!this.tree[fp]; return { name: n, dir, size: dir ? 0 : (this.files[fp] || '').length }; });
  }
};
