/* Kabuk bir tarayıcı sayfası gibi davranmasın: F12, Ctrl+P, F5, Ctrl+Shift+I, yakınlaştırma, sağ tık "İncele" vb. kapalı.
   Yalnız tarayıcının varsayılan davranışı iptal edilir; tuşlar uygulamalara ve terminale (Ctrl+W, Ctrl+R, F5…) yine ulaşır. */
'use strict';
(() => {
  const EDIT = new Set(['a', 'c', 'v', 'x', 'z', 'y', 'arrowleft', 'arrowright', 'arrowup', 'arrowdown', 'home', 'end', 'backspace', 'delete', 'insert', 'enter', 'control', 'shift', 'alt', 'meta']);
  const SHIFT_OK = new Set(['v', 'z', 'arrowleft', 'arrowright', 'arrowup', 'arrowdown', 'home', 'end', 'control', 'shift', 'alt', 'meta']);
  const KEYS = /^(f\d+|browser.*|launch.*|print|open|save|find|close|new|zoom.*|contextmenu)$/;
  const field = t => t && t.closest && t.closest('input,textarea,[contenteditable]');
  addEventListener('keydown', e => {
    const k = (e.key || '').toLowerCase(), c = e.ctrlKey || e.metaKey;
    if (e.getModifierState('AltGraph') && !KEYS.test(k)) return;                  // AltGr ile yazılan @ # € gibi karakterler
    if (c && e.shiftKey && k === 'c') { e.preventDefault(); document.execCommand('copy'); return; }
    if (KEYS.test(k) || (e.altKey && k !== 'alt') || (c && !(e.shiftKey ? SHIFT_OK : EDIT).has(k)) || (e.shiftKey && k === 'escape')) e.preventDefault();
  }, true);
  addEventListener('keyup', e => { if (e.key === 'Alt' || e.key === 'F10') e.preventDefault(); }, true);
  addEventListener('wheel', e => { if (e.ctrlKey) e.preventDefault(); }, { capture: true, passive: false });
  for (const t of ['mousedown', 'mouseup', 'auxclick']) addEventListener(t, e => { if (e.button > 2 || (e.button === 1 && !field(e.target))) e.preventDefault(); }, true);
  addEventListener('dragstart', e => { if (e.target.closest && e.target.closest('img,a,svg')) e.preventDefault(); }, true);
  for (const t of ['dragover', 'drop']) addEventListener(t, e => { if (!field(e.target) || [...e.dataTransfer.types].includes('Files')) e.preventDefault(); });
  /* sağ tık: tarayıcı menüsü hiç çıkmaz; yazı alanlarında ve terminalde Kes / Kopyala / Yapıştır */
  addEventListener('contextmenu', e => {
    e.preventDefault();
    const x = e.target.closest && e.target.closest('.xterm'), f = x ? x.querySelector('textarea') : field(e.target); if (!f || typeof API === 'undefined') return;
    e.stopPropagation();
    const term = x && [...WM.wins.values()].map(w => w.ctx && w.ctx.t).find(t => t && t.element === x), ro = f.readOnly || f.disabled;
    const sel = x ? term && term.hasSelection() : f.selectionStart !== f.selectionEnd && f.type !== 'password', txt = x && sel ? term.getSelection() : '';
    const run = cmd => { f.focus(); document.execCommand(cmd); };
    Menu.show(e.clientX, e.clientY, [...(x ? [] : [{ label: T("Cut"), dis: !sel || ro, fn: () => run('cut') }]),
      { label: T("Copy"), dis: !sel, fn: () => x ? navigator.clipboard.writeText(txt) : run('copy') },
      { label: T("Paste"), dis: ro, fn: async () => { f.focus(); const t = await navigator.clipboard.readText().catch(() => ''); if (!t) return; x ? term.paste(t) : document.execCommand('insertText', false, t); } }]);
  }, true);
})();
