/* ORBIX Mağaza — Debian'ın resmi kataloğu (logolar, açıklamalar, ekran görüntüleri) + bütün Debian paketlerinde arama */
'use strict';
const Store = {
  /* katalog satırı: [kimlik, paket, ad, özet, kategori, renk, boyut, anahtar sözcükler, logo var mı] */
  cats: [['Internet', 'globe'], ['Office', 'doc'], ['Multimedia', 'film'], ['Graphics', 'brush'], ['Games', 'game'], ['Education', 'book'], ['Development', 'code'], ['Utilities', 'tool'], ['Terminal tools', 'terminal'], ['System', 'monitor']],
  hero: ['gimp', 'vlc', 'supertuxkart', 'blender', 'libreoffice-writer', 'inkscape', 'obs-studio', 'krita'],
  rows: [
    ['Popular', null, ['vlc', 'gimp', 'thunderbird', 'libreoffice-writer', 'audacity', 'obs-studio', 'qbittorrent', 'keepassxc', 'telegram-desktop']],
    ['Play', 'Games', ['supertuxkart', '0ad', 'luanti', 'wesnoth', 'openttd', 'extremetuxracer', 'hedgewars', 'freeciv-client-gtk4', 'chromium-bsu', 'aisleriot']],
    ['Create', 'Graphics', ['krita', 'inkscape', 'blender', 'kdenlive', 'darktable', 'shotcut', 'scribus', 'freecad', 'mypaint']],
    ['Work and study', 'Office', ['libreoffice-calc', 'libreoffice-impress', 'evince', 'calibre', 'gnucash', 'stellarium', 'geogebra', 'xournalpp', 'anki']],
    ['For developers', 'Development', ['geany', 'btop', 'git', 'neovim', 'sqlitebrowser', 'meld', 'arduino', 'thonny', 'docker.io']]],
  list: null, by: new Map(), bypkg: new Map(), inst: new Set(), jobs: new Map(), wins: new Set(), lists: true, live: false, _p: null,
  ERR: { network: 'No internet connection, or the Debian servers cannot be reached.', space: 'Not enough free disk space.', busy: 'Another program is installing software right now. Try again in a minute.', 'not-found': 'This package is not available.', deps: 'This package conflicts with the installed system.', protected: 'ORBIX needs this package to run, so it cannot be removed.', failed: 'Something went wrong. The operation did not finish.' },

  load() {
    return this._p || (this._p = (async () => {
      const get = async l => { const r = await fetch(`store/katalog.${l}.json`); if (!r.ok) throw 0; return r.json(); };
      let d; try { d = await get(I18N[LANG] ? LANG : 'en'); } catch (e) { try { d = await get('en'); } catch (e2) { d = []; } }
      this.list = d.map(a => ({ id: a[0], pkg: a[1], name: a[2], sum: a[3], cat: a[4], col: a[5], size: a[6], kw: a[7], ic: a[8] !== 0, lc: (a[2] + ' ' + a[1]).toLocaleLowerCase(LOCALE) }));
      this.list.forEach(a => { this.by.set(a.id, a); if (!this.bypkg.has(a.pkg)) this.bypkg.set(a.pkg, a); });
      await this.sync();
    })());
  },
  async sync() { if (!API.real) return; const s = await API.call('/api/store/state'); this.inst = new Set(s.inst); this.live = s.live; this.lists = s.lists; this.jobs.clear(); [s.job, ...s.queue].forEach(j => j && this.jobs.set(j.pkg || '*', j)); },
  /* arka uçtan gelen ilerleme */
  async event(o) {
    const was = this.jobs; this.jobs = new Map(); [o.job, ...o.queue].forEach(j => { if (j && !j.done) this.jobs.set(j.pkg || '*', j); });
    const j = o.job;
    if (j && j.done && this._done !== j.id) {
      this._done = j.id;
      const a = this.bypkg.get(j.pkg) || { name: j.pkg, pkg: j.pkg, ic: false, col: '#5b6b8c' };
      if (j.error) { if (j.action !== 'refresh') notify(j.pkg ? a.name : T("Updates"), T(this.ERR[j.error] || this.ERR.failed), j.pkg ? this.icon(a) : Ico.app('store')); this.lastErr = j.error; }
      else if (j.action === 'install') notify(a.name, T("Installed and ready to use"), this.icon(a));
      else if (j.action === 'remove') notify(a.name, T("Removed"), this.icon(a));
      else if (j.action === 'upgrade') notify(T("Updates"), T("Your system is up to date"), Ico.app('store'));
      if (this._p) { await this.sync().catch(() => {}); this.wins.forEach(c => c.refresh(j)); }
    }
    if ((was.size || this.jobs.size) && this._p) this.wins.forEach(c => c.paint());
  },
  op(action, pkg) {
    if (!API.real) return notify(T("Demo mode"), T("On a real ORBIX system this app opens in its own window."), Ico.app('store'));
    this.jobs.set(pkg || '*', { pkg, action, pct: 0, stage: 'wait' }); this.wins.forEach(c => c.paint());
    API.call('/api/store/op', { action, pkg: pkg || '' }).catch(e => notify(T("Store"), e.message));
  },
  async open(pkg) {
    const i = await API.call('/api/store/info?pkg=' + encodeURIComponent(pkg));
    const e = i.open && (Shell.native.find(n => n.id === i.open) || { id: i.open, name: pkg });
    if (e) Shell.launch({ ...e, focus: true }); else if (i.cli) WM.open('terminal', { app: i.cli, title: i.cli }); else notify(pkg, T("This package has no window of its own. Use it from the terminal."), Ico.app('terminal'));
  },
  icon(a) {
    if (a.ic) return `<img loading="lazy" decoding="async" draggable="false" src="store/icons/${encodeURIComponent(a.id)}.webp" alt="">`;
    const t = a.cat === 'Terminal tools', id = 's' + Math.random().toString(36).slice(2, 8), n = (a.name || a.pkg).replace(/^lib/, '').slice(0, 2);
    return `<svg viewBox="0 0 64 64"><defs><linearGradient id="${id}" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="${t ? '#3a4152' : '#8a94ad'}"/><stop offset="1" stop-color="${t ? '#171b26' : '#5a6480'}"/></linearGradient></defs><rect x="3" y="3" width="58" height="58" rx="14" fill="url(#${id})"/>${t ? `<path d="M14 20l7 6-7 6" fill="none" stroke="#5ee08a" stroke-width="3.4" stroke-linecap="round" stroke-linejoin="round"/>` : '<path d="M32 14l15 8v18l-15 8-15-8V22zM17 22l15 8 15-8M32 30v18" fill="none" stroke="#fff" stroke-opacity=".34" stroke-width="2.4" stroke-linejoin="round"/>'}<text x="${t ? 54 : 32}" y="${t ? 50 : 38}" text-anchor="${t ? 'end' : 'middle'}" font-family="Inter" font-weight="700" font-size="${t ? 17 : 19}" fill="#fff">${esc(n)}</text></svg>`;
  },
  /* AppStream açıklaması: yalnız paragraf ve madde işaretleri alınır, gerisi düz metne çevrilir */
  clean(html) {
    const d = new DOMParser().parseFromString(html || '', 'text/html'), out = [];
    d.body.querySelectorAll('p,li').forEach(n => { const t = n.textContent.replace(/\s+/g, ' ').trim(); if (t) out.push(n.tagName === 'LI' ? `<li>${esc(t)}</li>` : `<p>${esc(t)}</p>`); });
    return out.length ? out.join('').replace(/(<li>.*?<\/li>)+/g, m => `<ul>${m}</ul>`) : `<p>${esc(d.body.textContent.trim())}</p>`;
  }
};

Apps.store = {
  name: T("Store"), w: 1060, h: 690, single: true,
  async create(c) {
    c.el.innerHTML = `<div class="st"><aside><label class="ssr">${Ico.glyph('search')}<input placeholder="${T("Search")}" autocomplete="off" spellcheck="false"></label><nav></nav><div class="sfoot"></div></aside><main tabindex="-1"><div class="sload"><i></i></div></main></div>`;
    const main = $('main', c.el), nav = $('nav', c.el), inp = $('input', c.el), foot = $('.sfoot', c.el);
    const S = Store, hist = []; let page = 'home', gen = 0, upd = null, timer = 0, io = null;
    const item = (id, ic, t) => `<div class="sn" data-go="${id}">${Ico.glyph(ic)}<span>${t}</span><em></em></div>`;
    nav.innerHTML = item('home', 'star', T("Discover")) + item('installed', 'check', T("Installed")) + item('updates', 'restart', T("Updates")) + `<h5>${T("Categories")}</h5>` + S.cats.map(x => item('cat:' + x[0], x[1], T(x[0]))).join('');

    /* ---- düğme: Al / sıra / ilerleme / Aç ---- */
    const btn = (p, big) => `<button class="sb${big ? ' big' : ''}" data-b="${esc(p)}"><i></i><span></span></button>`;
    const paintBtn = b => {
      const p = b.dataset.b, j = S.jobs.get(p), up = upd && upd.find(u => u.pkg === p); let t, cls, pct = 0;
      if (j) { cls = 'run'; pct = j.pct || 0; t = j.stage === 'wait' ? T("Waiting") : j.stage === 'refresh' ? T("Preparing") : (j.action === 'remove' ? T("Removing") : j.stage === 'download' ? T("Downloading") : T("Installing")) + ` ${pct}%`; if (!b.classList.contains('big')) t = j.stage === 'wait' ? '···' : pct + '%'; }
      else if (S.inst.has(p)) { cls = 'open'; t = T("Open"); } else { cls = 'get'; t = T("Get"); }
      b.className = 'sb ' + cls + (b.classList.contains('big') ? ' big' : ''); b.disabled = !!j; b.lastChild.textContent = t; b.firstChild.style.transform = `scaleX(${pct / 100})`;
    };
    c.paint = () => {
      $$('[data-b]', main).forEach(paintBtn);
      const rm = $('.srm', main); if (rm) rm.style.display = S.inst.has(rm.dataset.p) && !S.jobs.has(rm.dataset.p) ? '' : 'none';
      $$('.sn', nav).forEach(n => n.classList.toggle('on', n.dataset.go === page));
      const n = (upd || []).length, e = $('[data-go=updates] em', nav); e.textContent = n || ''; e.style.display = n ? '' : 'none';
      const r = S.jobs.get('*') || [...S.jobs.values()].find(j => j.stage && j.stage !== 'wait'); const nm = r && r.pkg ? (S.bypkg.get(r.pkg) || {}).name || r.pkg : '';
      foot.innerHTML = r ? `<b>${esc(nm || (r.action === 'upgrade' ? T("Updating everything") : T("Refreshing the package list")))}</b><div class="sbar"><i style="transform:scaleX(${(r.pct || 0) / 100})"></i></div>` : '';
      $$('[data-all]', main).forEach(b => { const j = S.jobs.get('*'); b.disabled = !!j; b.textContent = j && j.action === 'upgrade' ? `${T("Installing")} ${j.pct || 0}%` : T("Update all"); });
    };
    c.refresh = async j => { if (!c.win.el.isConnected) return; if (['refresh', 'upgrade', 'install'].includes(j.action)) loadUpd(); if (page === 'installed' || page === 'updates' || (page.startsWith('pkg:') || page.startsWith('app:'))) go(page, true); else if (page.startsWith('q:') && j.action === 'refresh') go(page, true); c.paint(); };
    const loadUpd = async () => { if (!API.real) return; try { const u = await API.call('/api/store/updates'); upd = u.r; S.lists = u.lists; c.paint(); } catch (e) {} };

    /* ---- parçalar ---- */
    const row = a => `<div class="sa" data-go="app:${esc(a.id)}"><div class="si">${S.icon(a)}</div><div class="sx"><b>${esc(a.name)}</b><small>${esc(a.sum)}</small></div>${btn(a.pkg)}</div>`;
    const prow = p => { const a = { pkg: p.pkg, name: p.pkg, ic: false }; return `<div class="sa" data-go="pkg:${esc(p.pkg)}"><div class="si">${S.icon(a)}</div><div class="sx"><b>${esc(p.pkg)}</b><small>${esc(p.sum)}</small></div>${btn(p.pkg)}</div>`; };
    /* uzun listeler parça parça eklenir: 400 uygulamalık kategori de anında açılır */
    const fill = (box, arr, fn) => { let i = 0; io && io.disconnect(); const more = () => { const t = document.createElement('template'); t.innerHTML = arr.slice(i, i += 36).map(fn).join(''); $$('[data-b]', t.content).forEach(paintBtn); box.insertBefore(t.content, end); if (i >= arr.length) { io.disconnect(); end.remove(); } }; const end = el('div', 'send'); box.append(end); io = new IntersectionObserver(e => e[0].isIntersecting && more(), { root: main, rootMargin: '600px' }); more(); if (end.isConnected) io.observe(end); };
    const head = (t, s, r) => `<header class="sh"><div><h1>${t}</h1>${s ? `<p>${s}</p>` : ''}</div>${r || ''}</header>`;
    const empty = (ic, t, s) => `<div class="sempty">${Ico.glyph(ic)}<b>${t}</b><p>${s || ''}</p></div>`;
    const pickIds = ids => ids.map(x => S.by.get(x) || S.bypkg.get(x)).filter(Boolean);

    const pages = {
      home() {
        if (!S.list.length) { main.innerHTML = empty('grid', T("Store"), T("The catalog is only available on a real ORBIX system.")); return; }
        const H = pickIds(S.hero).slice(0, 6); let k = 0;
        main.innerHTML = (S.live ? `<div class="snote">${Ico.glyph('usb')}<span>${T("You are trying ORBIX without installing it: apps you add here disappear when you restart.")}</span></div>` : '') +
          `<section class="hero">${H.map((a, i) => `<div class="hs" data-go="app:${esc(a.id)}" style="--c:${a.col}"><div class="hb">${S.icon(a)}</div><div class="ht"><em>${T(a.cat)}</em><h2>${esc(a.name)}</h2><p>${esc(a.sum)}</p>${btn(a.pkg, 1)}</div><div class="hi">${S.icon(a)}</div></div>`).join('')}<div class="hd">${H.map((a, i) => `<i data-h="${i}"></i>`).join('')}</div></section>` +
          S.rows.map(([t, cat, ids]) => { let L = pickIds(ids); if (cat) L = [...new Set([...L, ...S.list.filter(a => a.cat === cat)])]; L = L.slice(0, 6); return L.length ? `<section><div class="sttl"><h3>${T(t)}</h3>${cat ? `<a data-go="cat:${cat}">${T("See all")}</a>` : ''}</div><div class="sg">${L.map(row).join('')}</div></section>` : ''; }).join('');
        const hs = $$('.hs', main), dots = $$('.hd i', main), show = i => { k = (i + hs.length) % hs.length; hs.forEach((h, n) => h.classList.toggle('on', n === k)); dots.forEach((d, n) => d.classList.toggle('on', n === k)); };
        show(0); dots.forEach((d, n) => d.onclick = e => { e.stopPropagation(); show(n); clearInterval(timer); });
        timer = setInterval(() => { if (WM.active === c.win && main.scrollTop < 200 && !document.body.classList.contains('perf')) show(k + 1); }, 6000);
      },
      cat(x) { const L = S.list.filter(a => a.cat === x); main.innerHTML = head(T(x), `${L.length} ${T("apps")}`) + '<div class="sg"></div>'; fill($('.sg', main), L, row); },
      async q(x) {
        const q = x.trim().toLocaleLowerCase(LOCALE), w = q.split(/\s+/);
        const score = a => a.lc.startsWith(q) || a.pkg === q ? 0 : a.lc.includes(' ' + q) ? 1 : a.lc.includes(q) ? 2 : w.every(k => (a.lc + ' ' + a.kw).includes(k)) ? 3 : w.every(k => a.sum.toLocaleLowerCase(LOCALE).includes(k)) ? 4 : 9;
        const L = S.list.map(a => [score(a), a]).filter(s => s[0] < 9).sort((a, b) => a[0] - b[0]).map(s => s[1]).slice(0, 48), me = gen;
        main.innerHTML = head(`“${esc(x)}”`) + (L.length ? `<div class="sg">${L.map(row).join('')}</div>` : '') + `<section class="deb"><div class="sttl"><h3>${T("All Debian packages")}</h3></div><div class="sload in"><i></i></div></section>`; c.paint();
        if (!API.real) return $('.deb', main).remove();
        let r; try { r = await API.call('/api/store/search?q=' + encodeURIComponent(x)); } catch (e) { r = { lists: true, r: [] }; } if (me !== gen) return;
        const known = new Set(L.map(a => a.pkg)), P = r.r.filter(p => !known.has(p.pkg)), box = $('.deb', main);
        if (!r.lists) { $('.sload', box).outerHTML = `<p class="smut">${S.jobs.has('*') ? T("Refreshing the package list") + '…' : T("Connect to the internet to search all Debian packages.")}</p>`; return; }
        if (!P.length) { box.remove(); if (!L.length) main.innerHTML = empty('search', T("Nothing found"), T("Check the spelling or try another word.")); return; }
        $('.sload', box).outerHTML = `<div class="sg">${P.map(prow).join('')}</div>`; c.paint();
      },
      installed() {
        const L = S.list.filter(a => S.inst.has(a.pkg)).sort((a, b) => a.name.localeCompare(b.name, LOCALE)), seen = new Set(), U = L.filter(a => !seen.has(a.pkg) && seen.add(a.pkg));
        main.innerHTML = head(T("Installed"), `${U.length} ${T("apps")}`) + (U.length ? '<div class="sg"></div>' : empty('check', T("Nothing here yet"))); if (U.length) fill($('.sg', main), U, row);
      },
      async updates() {
        const me = gen; main.innerHTML = head(T("Updates")) + '<div class="sload in"><i></i></div>'; await loadUpd(); if (me !== gen) return; const L = upd || [], run = S.jobs.has('*');
        main.innerHTML = head(T("Updates"), L.length ? `${L.length} ${T("packages can be updated")}` : '', `<div class="sact"><button class="btn2" data-chk>${T("Check now")}</button>${L.length ? `<button class="sb get big" data-all></button>` : ''}</div>`) +
          (L.length ? `<div class="sg one">${L.map(u => { const a = S.bypkg.get(u.pkg) || { pkg: u.pkg, name: u.pkg, ic: false }; return `<div class="sa" data-go="${S.bypkg.has(u.pkg) ? 'app:' + esc(a.id) : 'pkg:' + esc(u.pkg)}"><div class="si">${S.icon(a)}</div><div class="sx"><b>${esc(a.name)}</b><small>${esc(u.old)} → ${esc(u.new)}</small></div></div>`; }).join('')}</div>`
            : S.lists ? empty('check', T("Everything is up to date"), T("New versions appear here when Debian publishes them.")) : empty('wifi', T("The package list has not been downloaded yet"), T("Connect to the internet and press “Check now”.")));
        $('[data-chk]', main).onclick = () => S.op('refresh'); const A = $('[data-all]', main); if (A) A.onclick = () => S.op('upgrade'); c.paint();
      },
      app(id) { const a = S.by.get(id); return a ? pages.detail(a) : pages.home(); },
      pkg(p) { const a = S.bypkg.get(p); return pages.detail(a || { pkg: p, name: p, sum: '', ic: false, col: '#5b6b8c' }); },
      async detail(a) {
        const me = gen, cat = a.cat ? T(a.cat) : T("Debian package");
        main.innerHTML = `<div class="sd" style="--c:${a.col}"><button class="sback">${Ico.glyph('back')}<span>${T("Back")}</span></button>
          <div class="sdh"><div class="sdi">${S.icon(a)}</div><div class="sdt"><h1>${esc(a.name)}</h1><p class="ssum">${esc(a.sum)}</p><small class="sdev"></small><div class="sdb">${btn(a.pkg, 1)}<button class="srm" data-p="${esc(a.pkg)}" style="display:none">${T("Remove")}</button></div></div></div>
          <div class="sstat"><div><small>${T("Category")}</small><b>${esc(cat)}</b></div><div><small>${T("Download")}</small><b class="v-dl">${a.size ? fmtSize(a.size) : '—'}</b></div><div><small>${T("On disk")}</small><b class="v-in">—</b></div><div><small>${T("Version")}</small><b class="v-ver">—</b></div></div>
          <div class="sshots"></div><div class="sdesc"></div><dl class="sinfo"></dl><div class="ssim"></div></div>`;
        $('.sback', main).onclick = back; c.paint();
        const rm = $('.srm', main); rm.onclick = () => { if (!rm.classList.contains('sure')) { rm.classList.add('sure'); rm.textContent = T("Remove for real?"); setTimeout(() => { rm.classList.remove('sure'); rm.textContent = T("Remove"); }, 3500); } else S.op('remove', a.pkg); };
        rm.style.display = S.inst.has(a.pkg) && !S.jobs.has(a.pkg) ? '' : 'none';
        if (a.cat) { const sim = S.list.filter(x => x.cat === a.cat && x !== a && x.ic); const at = S.list.indexOf(a), near = sim.sort((x, y) => Math.abs(S.list.indexOf(x) - at) - Math.abs(S.list.indexOf(y) - at)).slice(0, 6); $('.ssim', main).innerHTML = `<div class="sttl"><h3>${T("You may also like")}</h3></div><div class="sg">${near.map(row).join('')}</div>`; c.paint(); }
        const ver = v => (v || '').replace(/^\d+:/, '').replace(/[-+~](deb|dfsg|ds|\d+(\.\d+)*$).*/, '') || v || '—', set = (k, v) => { const e = $('.v-' + k, main); if (e && v) e.textContent = v; };
        const info = (L) => { $('.sinfo', main).innerHTML = L.filter(x => x[1]).map(x => `<dt>${x[0]}</dt><dd>${esc(x[1])}</dd>`).join(''); };
        let d = {}; if (a.id) try { d = await (await fetch(`store/app/${encodeURIComponent(a.id)}.json`)).json(); } catch (e) {} if (me !== gen) return;
        const tx = d.desc ? d.desc[LANG] || d.desc.en : ''; if (tx) $('.sdesc', main).innerHTML = `<h3>${T("About this app")}</h3>` + S.clean(tx);
        if (d.dev) $('.sdev', main).textContent = d.dev; set('ver', d.ver && ver(d.ver)); set('in', d.inst && fmtSize(d.inst));
        const base = [[T("Package"), a.pkg], [T("License"), (d.lic || '').slice(0, 60)], [T("Website"), d.url], [T("Source"), 'Debian 13']]; info(base);
        if (d.shots && d.shots.length) { const sh = $('.sshots', main); d.shots.forEach(u => { const i = new Image(); i.loading = 'lazy'; i.decoding = 'async'; i.src = u[0]; i.onerror = () => i.remove(); i.onclick = () => { const z = el('div', 'szoom'); const b = new Image(); b.src = u[1]; b.onerror = () => { b.onerror = null; b.src = u[0]; }; z.append(b); z.onclick = () => z.remove(); c.el.firstChild.append(z); }; sh.append(i); }); }
        if (!API.real) return; let n; try { n = await API.call('/api/store/info?pkg=' + encodeURIComponent(a.pkg)); } catch (e) { return; } if (me !== gen) return;
        set('ver', n.ver && ver(n.ver)); set('in', n.isize && fmtSize(n.isize)); if (!n.inst && n.size) set('dl', fmtSize(n.size)); if (n.sum && !a.sum) { $('.ssum', main).textContent = n.sum; $('.sdesc', main).innerHTML = `<h3>${T("About this package")}</h3><p>${esc(n.sum)}</p>`; }
        base[2][1] = base[2][1] || n.url; if (!n.inst && n.n > 1) base.push([T("Also installs"), `${n.n - 1} ${T("helper packages")}`]); info(base);
      }
    };
    const go = (p, same) => {
      if (!same && p !== page) hist.push([page, main.scrollTop]); page = p; gen++; clearInterval(timer); io && io.disconnect(); const top = same ? main.scrollTop : 0;
      const i = p.indexOf(':'); (i < 0 ? pages[p] : pages[p.slice(0, i)]).call(pages, p.slice(i + 1)); main.scrollTop = top; main.classList.remove('in'); if (!same) { void main.offsetWidth; main.classList.add('in'); } c.paint();
    };
    const back = () => { const h = hist.pop(); if (!h) return go('home'); const n = hist.length; go(h[0]); hist.length = n; main.scrollTop = h[1]; };
    c.go = go;

    c.el.addEventListener('click', e => {
      const b = e.target.closest('[data-b]'); if (b) { e.stopPropagation(); const p = b.dataset.b; if (b.classList.contains('open')) S.open(p); else S.op('install', p); return; }
      const g = e.target.closest('[data-go]'); if (g) { if (g.classList.contains('sn')) { inp.value = ''; hist.length = 0; } go(g.dataset.go); }
    });
    /* logosu açılamayan uygulamaya kırık resim yerine çizilmiş simge */
    c.el.addEventListener('error', e => { const i = e.target; if (i.tagName !== 'IMG' || !/store\/icons\//.test(i.src)) return; const a = S.by.get(decodeURIComponent(i.src.split('/').pop().slice(0, -5))); if (a) { a.ic = false; i.outerHTML = S.icon(a); } }, true);
    c.win.el.addEventListener('mouseup', e => { if (e.button === 3) back(); });
    let deb; inp.oninput = () => { clearTimeout(deb); deb = setTimeout(() => { const v = inp.value.trim(); if (v.length > 1) go('q:' + v, page.startsWith('q:')); else if (!v) go('home'); }, 220); };
    inp.onkeydown = e => { if (e.key === 'Escape') { inp.value = ''; go('home'); } };
    await S.load(); if (!c.win.el.isConnected) return; S.wins.add(c); go(c.opts.page || 'home', true); inp.focus({ preventScroll: true });
    if (API.real) { loadUpd(); if (!S.lists && !S.jobs.has('*')) S.op('refresh'); }
    c.stop = () => { clearInterval(timer); io && io.disconnect(); S.wins.delete(c); };
  },
  destroy(c) { c.stop && c.stop(); }
};
