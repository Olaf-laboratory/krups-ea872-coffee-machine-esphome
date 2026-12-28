// KRUPS coffee machine – wheel picker like the machine display: fixed marker in the middle, values scroll underneath.
// mode: volume (ml, or M/L/XL for milk drinks) | strength (1-3 beans)
const KW_LISTS = {
  'Ristretto': [20, 25, 30, 35, 40],
  'Espresso': [40, 50, 60, 70],
  'Lungo': [70, 80, 90, 100],
  'Coffee': [80, 90, 100, 110, 120, 130, 140, 150, 160, 170, 180],
  'Doppio': [40, 50, 60, 70, 80, 90, 100, 110, 120, 130, 140],
  'Americano': [90, 100, 110, 120, 130, 140, 150],
  'Hot Water': [20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120, 130, 140, 150, 160, 170, 180, 190, 200, 210, 220, 230, 240, 250],
};
const KW_MILK = ['Cappuccino', 'Caffe Latte', 'Latte Macchiato', 'Milk Foam'];
const KW_ITEM = 40;

class KrupsWheelCard extends HTMLElement {
  setConfig(config) {
    this._cfg = Object.assign({
      drink: 'select.krups_coffee_machine_drink', volume: 'number.krups_coffee_machine_volume', size: 'select.krups_coffee_machine_size', strength: 'select.krups_coffee_machine_strength', height: 200, mode: 'volume',
    }, config || {});
    this._left = this._cfg.mode === 'strength';
  }
  getCardSize() { return 4; }

  _items() {
    const h = this._hass; const n = h.states[this._cfg.drink]?.state || 'Espresso';
    if (this._cfg.mode === 'strength') return { strength: true, n: (n === 'Milk Foam' || n === 'Hot Water') ? '-' : 'k', vals: (n === 'Milk Foam' || n === 'Hot Water') ? [] : ['1 bean', '2 beans', '3 beans'] };
    if (KW_MILK.includes(n)) return { milk: true, n, vals: ['M', 'L', 'XL'] };
    return { milk: false, n, vals: KW_LISTS[n] || [] };
  }
  _current(it) {
    const h = this._hass;
    if (it.strength) return Math.max(0, it.vals.indexOf(h.states[this._cfg.strength]?.state || '2 beans'));
    if (it.milk) return Math.max(0, it.vals.indexOf(h.states[this._cfg.size]?.state || 'L'));
    const ml = parseFloat(h.states[this._cfg.volume]?.state) || 0;
    let best = 0; it.vals.forEach((v, i) => { if (Math.abs(v - ml) < Math.abs(it.vals[best] - ml)) best = i; });
    return best;
  }

  _build() {
    const H = this._cfg.height, pad = (H - KW_ITEM) / 2;
    this.innerHTML = `
      <ha-card style="height:${H}px;position:relative;overflow:hidden;border:none;border-radius:10px;background:rgba(10,20,30,.28)">
        <div class="kw-scroll" style="position:absolute;inset:0;overflow-y:auto;scroll-snap-type:y mandatory;overscroll-behavior:contain;scrollbar-width:none;-webkit-overflow-scrolling:touch">
          <div style="height:${pad}px"></div><div class="kw-list"></div><div style="height:${pad}px"></div>
        </div>
        <div style="pointer-events:none;position:absolute;left:${this._left ? 0 : 10}px;right:${this._left ? 10 : 0}px;top:${pad}px;height:${KW_ITEM}px;border-top:1px solid rgba(255,255,255,.35);border-bottom:1px solid rgba(255,255,255,.35)"></div>
        <div style="pointer-events:none;position:absolute;${this._left ? 'left' : 'right'}:6px;top:${H / 2 - 1.5}px;width:20px;height:3px;border-radius:2px;background:#f5b301"></div>
        <div style="pointer-events:none;position:absolute;left:0;right:0;top:0;height:${pad - 10}px;background:linear-gradient(180deg,rgba(10,20,30,.55),rgba(10,20,30,0))"></div>
        <div style="pointer-events:none;position:absolute;left:0;right:0;bottom:0;height:${pad - 10}px;background:linear-gradient(0deg,rgba(10,20,30,.6),rgba(10,20,30,0))"></div>
      </ha-card>
      <style>.kw-scroll::-webkit-scrollbar{display:none}</style>`;
    this._sc = this.querySelector('.kw-scroll');
    this._list = this.querySelector('.kw-list');
    this._sc.addEventListener('scroll', () => this._onScroll(), { passive: true });
    const touch = () => { this._touched = true; this._prog = 0; };
    ['touchstart', 'pointerdown', 'wheel', 'mousedown'].forEach(ev => this._sc.addEventListener(ev, touch, { passive: true }));
    this._built = true;
  }

  _renderList(it) {
    const BEAN = '<svg width="16" height="22" viewBox="0 0 16 22" style="margin:0 2px"><ellipse cx="8" cy="11" rx="6.3" ry="9.3" fill="none" stroke="currentColor" stroke-width="1.6"/><path d="M8 2.2 C4.5 7 11.5 15 8 19.8" fill="none" stroke="currentColor" stroke-width="1.5"/></svg>';
    if (!it.vals.length) { this._list.innerHTML = '<div style="height:' + KW_ITEM + 'px;display:flex;align-items:center;justify-content:center;color:rgba(255,255,255,.45);font-size:12px">—</div>'; return; }
    if (it.strength) { this._list.innerHTML = it.vals.map((v, i) => `<div data-i="${i}" style="height:${KW_ITEM}px;scroll-snap-align:center;display:flex;align-items:center;justify-content:center;cursor:pointer"><span class="kw-v" style="display:flex">${BEAN.repeat(i + 1)}</span></div>`).join('');
      this._list.querySelectorAll('[data-i]').forEach(el => el.addEventListener('click', () => { this._touched = true; this._prog = 0; this._sc.scrollTo({ top: +el.dataset.i * KW_ITEM, behavior: 'smooth' }); }));
      return; }
    this._list.innerHTML = it.vals.map((v, i) => it.milk
      ? `<div data-i="${i}" style="height:${KW_ITEM}px;scroll-snap-align:center;display:flex;align-items:center;justify-content:flex-end;padding-right:34px;cursor:pointer"><span class="kw-v" style="display:inline-block;border:1.6px solid currentColor;border-radius:4px;padding:0 6px;font-weight:700">${v}</span></div>`
      : `<div data-i="${i}" style="height:${KW_ITEM}px;scroll-snap-align:center;display:flex;align-items:center;justify-content:flex-end;padding-right:34px;cursor:pointer"><span class="kw-v">${v}</span><span class="kw-u" style="font-size:11px;margin-left:3px">ml</span></div>`).join('');
    this._list.querySelectorAll('[data-i]').forEach(el => el.addEventListener('click', () => {
      this._touched = true; this._prog = 0; this._sc.scrollTo({ top: +el.dataset.i * KW_ITEM, behavior: 'smooth' });
    }));
  }

  _highlight(idx) {
    this._list.querySelectorAll('[data-i]').forEach(el => {
      const d = Math.abs(+el.dataset.i - idx);
      const v = el.querySelector('.kw-v'), u = el.querySelector('.kw-u');
      if (!v) return;
      if (this._it && this._it.strength) { v.style.transform = d === 0 ? 'scale(1.25)' : 'scale(.9)'; }
      else v.style.fontSize = d === 0 ? '21px' : (d === 1 ? '15px' : '13px');
      v.style.fontWeight = d === 0 ? '800' : '400';
      el.style.color = d === 0 ? '#fff' : `rgba(220,235,245,${d === 1 ? .75 : .45})`;
      if (u) u.style.display = d === 0 ? 'inline' : 'none';
    });
  }

  _onScroll() {
    const idx = Math.round(this._sc.scrollTop / KW_ITEM);
    this._highlight(idx);
    if (!this._touched || Date.now() - (this._prog || 0) < 800) return;   
    this._userTs = Date.now();
    clearTimeout(this._t);
    this._t = setTimeout(() => this._commit(), 350);
  }

  _commit() {
    const it = this._it; if (!it || !it.vals.length || !this._touched) return;
    this._touched = false;
    let idx = Math.round(this._sc.scrollTop / KW_ITEM); idx = Math.max(0, Math.min(it.vals.length - 1, idx));
    if (idx === this._current(it)) return;
    const v = it.vals[idx];
    this._pending = { n: it.n, idx, ts: Date.now() };
    if (it.strength) this._hass.callService('select', 'select_option', { entity_id: this._cfg.strength, option: v });
    else if (it.milk) this._hass.callService('select', 'select_option', { entity_id: this._cfg.size, option: v });
    else this._hass.callService('number', 'set_value', { entity_id: this._cfg.volume, value: v });
  }

  set hass(h) {
    this._hass = h;
    if (!this._built) this._build();
    const it = this._items();
    const key = it.n + '|' + it.vals.join(',');
    if (key !== this._key) {          
      this._key = key; this._it = it; this._renderList(it);
      const c = this._current(it);
      this._touched = false; clearTimeout(this._t);
      requestAnimationFrame(() => { this._prog = Date.now(); this._sc.scrollTop = c * KW_ITEM; this._highlight(c); });
      return;
    }
    this._it = it;
    
    const busy = Date.now() - (this._userTs || 0) < 1500 || (this._pending && Date.now() - this._pending.ts < 3000);
    if (!busy) {
      const c = this._current(it);
      if (Math.round(this._sc.scrollTop / KW_ITEM) !== c) { this._touched = false; this._prog = Date.now(); this._sc.scrollTo({ top: c * KW_ITEM, behavior: 'smooth' }); this._highlight(c); }
    }
  }
}
customElements.define('krups-wheel-card', KrupsWheelCard);
window.customCards = window.customCards || [];
window.customCards.push({ type: 'krups-wheel-card', name: 'KRUPS coffee machine – wheel picker' });
