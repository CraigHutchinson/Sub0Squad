// A small fake DOM for tests (no browser, no jsdom).
// It does NOT read index.html: a test adds every element the code looks for with add(), and getElementById is null for any other.
// Nothing is laid out or rendered. A canvas records what is drawn on it, and animation frames run only when a test calls frame().
class Element {
  constructor(tag = 'div', id = '') {
    Object.assign(this, { tagName: tag.toUpperCase(), id, value: '', textContent: '', innerHTML: '', checked: false, className: '', dataset: {}, style: {}, attributes: {}, children: [], parentNode: null, listeners: {} });
    if (this.tagName === 'CANVAS') Object.assign(this, { width: 300, height: 150 });
    const names = () => this.className.split(/\s+/).filter(Boolean);
    const set = (list) => { this.className = list.join(' '); };
    this.classList = {
      contains: (n) => names().includes(n),
      add: (...n) => set([...new Set([...names(), ...n])]),
      remove: (...n) => set(names().filter((x) => !n.includes(x))),
      toggle: (n, on = !names().includes(n)) => { if (on) this.classList.add(n); else this.classList.remove(n); return on; },
    };
  }
  getContext(type) { return this.tagName === 'CANVAS' && type === '2d' ? (this.context ||= context2d(this)) : null; }
  getBoundingClientRect() { const width = this.width ?? 0, height = this.height ?? 0; return { x: 0, y: 0, left: 0, top: 0, right: width, bottom: height, width, height }; }
  appendChild(child) { child.remove(); child.parentNode = this; this.children.push(child); return child; }
  append(...children) { for (const c of children) this.appendChild(c); }
  removeChild(child) { child.remove(); return child; }
  remove() { if (this.parentNode) this.parentNode.children = this.parentNode.children.filter((c) => c !== this); this.parentNode = null; }
  setAttribute(name, value) { this.attributes[name] = String(value); if (name === 'id') this.id = String(value); if (name === 'class') this.className = String(value); if (name.startsWith('data-')) this.dataset[camel(name.slice(5))] = String(value); }
  getAttribute(name) { if (name === 'id') return this.id || null; if (name === 'class') return this.className || null; return this.attributes[name] ?? null; }
  removeAttribute(name) { delete this.attributes[name]; if (name === 'id') this.id = ''; if (name === 'class') this.className = ''; if (name.startsWith('data-')) delete this.dataset[camel(name.slice(5))]; }
  hasAttribute(name) { return this.getAttribute(name) !== null; }
  toggleAttribute(name, on = !this.hasAttribute(name)) { if (on) this.setAttribute(name, ''); else this.removeAttribute(name); return on; }
  insertBefore(child, before) { if (!before) return this.appendChild(child); child.remove(); child.parentNode = this; this.children.splice(this.children.indexOf(before), 0, child); return child; }
  replaceChildren(...children) { for (const c of [...this.children]) c.remove(); this.append(...children); }
  get parentElement() { return this.parentNode; }
  get firstChild() { return this.children[0] ?? null; }
  get lastChild() { return this.children[this.children.length - 1] ?? null; }
  get nextElementSibling() { const all = this.parentNode?.children ?? []; return all[all.indexOf(this) + 1] ?? null; }
  after(...nodes) { const next = this.nextElementSibling; for (const n of nodes) this.parentNode?.insertBefore(n, next); }
  before(...nodes) { for (const n of nodes) this.parentNode?.insertBefore(n, this); }
  addEventListener(type, fn) { (this.listeners[type] ||= []).push(fn); }
  removeEventListener(type, fn) { this.listeners[type] = (this.listeners[type] || []).filter((f) => f !== fn); }
  dispatch(type, extra = {}) {
    const event = { type, target: this, defaultPrevented: false, preventDefault() { this.defaultPrevented = true; }, stopPropagation() { this.stopped = true; }, ...extra };
    for (let at = this; at && !event.stopped; at = at.parentNode) {
      event.currentTarget = at;
      for (const fn of at.listeners[type] || []) fn.call(at, event);
      const handler = at['on' + type];
      if (handler) handler.call(at, event);
    }
    return event;
  }
  dispatchEvent(event) { return !this.dispatch(event.type, event).defaultPrevented; }
  click() { this.dispatch('click'); }
  focus() { Element.focused = this; }
  blur() { if (Element.focused === this) Element.focused = null; }
  querySelectorAll(selector) { const found = []; const walk = (e) => { for (const c of e.children) { if (matches(c, selector)) found.push(c); walk(c); } }; walk(this); return found; }
  querySelector(selector) { return this.querySelectorAll(selector)[0] ?? null; }
}

// A recording 2D context: every method call lands in `calls` as [name, ...args]; a property keeps what was set.
function context2d(canvas) {
  const calls = [];
  const gradient = () => ({ addColorStop() {} });
  const image = (width, height) => ({ width, height, data: new Uint8ClampedArray(width * height * 4) });
  const results = { measureText: (text) => ({ width: String(text).length * 6 }), createLinearGradient: gradient, createRadialGradient: gradient,
    createPattern: () => ({}), createImageData: image, getImageData: (x, y, width, height) => image(width, height) };
  return new Proxy({ canvas, calls, fillStyle: '#000000', strokeStyle: '#000000', lineWidth: 1, font: '10px sans-serif', globalAlpha: 1 }, {
    get(target, name) {
      if (typeof name === 'symbol' || name in target) return target[name];
      return (target[name] = (...args) => { calls.push([name, ...args]); return results[name]?.(...args); });
    },
  });
}

function createWindow(document) {
  const window = new Element('window');
  const frames = new Map();
  const store = new Map();
  let next = 0;
  let now = 0;
  Object.assign(window, { document, innerWidth: 1280, innerHeight: 800, devicePixelRatio: 1, performance: { now: () => now },
    localStorage: { getItem: (k) => store.get(k) ?? null, setItem: (k, v) => store.set(k, String(v)), removeItem: (k) => store.delete(k), clear: () => store.clear() },
    requestAnimationFrame: (fn) => (frames.set(++next, fn), next), cancelAnimationFrame: (id) => frames.delete(id) });
  // Runs the frames queued so far, once; returns how many ran.
  const frame = (ms = 16) => { now += ms; const due = [...frames.values()]; frames.clear(); for (const fn of due) fn(now); return due.length; };
  return { window, frame };
}

const camel = (name) => name.replace(/-([a-z])/g, (all, c) => c.toUpperCase());

// One simple selector: tag, #id, .class, [data-x], [data-x="v"] and combinations of them. Combinators (spaces, >) are not supported.
function matches(element, selector) {
  const parts = selector.match(/^[a-zA-Z][\w-]*|[#.][\w-]+|\[[^\]]+\]/g);
  if (!parts || parts.join('') !== selector) throw new Error('the fake DOM supports one simple selector, not: ' + selector);
  return parts.every((part) => {
    if (part[0] === '#') return element.id === part.slice(1);
    if (part[0] === '.') return element.classList.contains(part.slice(1));
    if (part[0] !== '[') return element.tagName === part.toUpperCase();
    const [, name, value] = part.match(/^\[([\w-]+)(?:=["']?(.*?)["']?)?\]$/);
    const actual = name.startsWith('data-') ? element.dataset[camel(name.slice(5))] : element.getAttribute(name);
    return actual != null && (value === undefined || actual === value);
  });
}

// A name a browser's createElement takes: an HTML, SVG or custom element (`blockquote`, `circle`, `calc-display`).
const ELEMENT_NAME = /^[A-Za-z][^\t\n\f\r />\0]*$/;

export function createDom() {
  const root = new Element('html');
  const body = root.appendChild(new Element('body'));
  const added = new Set();   // what add() made with no id
  // Makes the element and returns it: value, textContent, style, dataset and classList, addEventListener(type, fn), dispatch(type, extra) and click().
  const add = (tag, props = {}, parent = body) => {
    if (!ELEMENT_NAME.test(String(tag)))
      throw new Error(`S0Q-MISUSE: add(tag, props) takes a tag first, and '${tag}' is no element name. For an element with that id: add('div', { id: '${tag}' }).`);
    const element = new Element(tag, props.id || '');
    if (!element.id) added.add(element);
    const { dataset, ...rest } = props;
    Object.assign(element, rest);
    Object.assign(element.dataset, dataset);
    return parent.appendChild(element);
  };
  // `add('input-a')` makes an <input-a> with no id. Any name may be a custom element's, so that is only known to be an id given as a tag when the id is
  // looked for: then no program can find it, and the test is the one to correct.
  const misnamed = (id) => {
    for (const element of added)
      if (!element.id && element.tagName === String(id).toUpperCase())
        throw new Error(`S0Q-MISUSE: add('${id}') made an element <${id}> with no id, and the code looks for the id '${id}'. add(tag, props) takes a tag first: add('div', { id: '${id}' }).`);
    return null;
  };
  Element.focused = null;
  const document = {
    body, documentElement: root,
    get activeElement() { return Element.focused ?? body; },   // read-only, as in a browser: assigning it throws
    createElement: (tag) => new Element(tag),
    getElementById: (id) => root.querySelector('#' + id) ?? misnamed(id),   // null for what nothing made, as in a browser
    querySelector: (selector) => root.querySelector(selector) ?? (/^#[\w-]+$/.test(selector) ? misnamed(selector.slice(1)) : null),
    querySelectorAll: (selector) => root.querySelectorAll(selector),
    addEventListener: (type, fn) => root.addEventListener(type, fn),
    removeEventListener: (type, fn) => root.removeEventListener(type, fn),
    // Runs the listeners of `type` on the document, given an event with the fields of `extra`; an element has its own dispatch.
    dispatch: (type, extra) => root.dispatch(type, extra),
  };
  return { document, add, ...createWindow(document) };
}
