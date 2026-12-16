// Static capture host. All layout, selectors and node ownership stay with RmlUi.
((op, models, width, height, inputDevice) => {
    const cache = new Map();
    const wrap = id => id ? (cache.get(id) || cache.set(id, new Element(id)).get(id)) : null;
    const kebab = name => name.replace(/[A-Z]/g, c => '-' + c.toLowerCase());
    class Element {
        constructor(key) {
            this.key = key;
            this.listeners = new Map();
            const style = {
                setProperty: (name, value) => op(key, 'style', name, String(value)),
                removeProperty: name => op(key, 'style', name, '')
            };
            this.style = new Proxy(style, {
                get: (s, name) => s[name] ?? op(key, 'getStyle', kebab(name)),
                set: (s, name, value) => { s.setProperty(kebab(name), value ?? ''); return true; }
            });
            this.classList = {
                contains: name => op(key, 'hasClass', name),
                add: (...names) => names.forEach(name => op(key, 'addClass', name)),
                remove: (...names) => names.forEach(name => op(key, 'removeClass', name)),
                toggle: (name, active = !this.classList.contains(name)) => {
                    op(key, active ? 'addClass' : 'removeClass', name); return active;
                }
            };
        }
        get id() { return this.getAttribute('id') || ''; }
        set id(value) { this.setAttribute('id', value); }
        get tagName() { return op(this.key, 'tag'); }
        get localName() { return this.tagName; }
        get nodeType() { return this.key === 1 ? 9 : this.tagName === '#text' ? 3 : 1; }
        get parentNode() { return this.key === 1 ? null : wrap(op(this.key, 'parent')); }
        get firstChild() { return wrap(op(this.key, 'first')); }
        get lastChild() { return wrap(op(this.key, 'last')); }
        get nextSibling() { return wrap(op(this.key, 'next')); }
        get previousSibling() { return wrap(op(this.key, 'prev')); }
        get childNodes() { return op(this.key, 'children').map(wrap); }
        get children() { return this.childNodes.filter(e => e.nodeType !== 3); }
        get attributes() { return op(this.key, 'attributes'); }
        get innerRML() { return op(this.key, 'html'); }
        set innerRML(v) { op(this.key, 'html', String(v)); }
        get data() { return op(this.key, 'text'); }
        set data(v) { op(this.key, 'text', String(v)); }
        get nodeValue() { return this.data; }
        set nodeValue(v) { this.data = v; }
        getAttribute(k) { return op(this.key, 'attr', k); }
        setAttribute(k,v) { op(this.key, 'attr', k, String(v)); }
        removeAttribute(k) { op(this.key, 'del', k); }
        insertBefore(e,ref) { return wrap(op(this.key, 'insert', e.key, ref?.key || 0)); }
        appendChild(e) { return this.insertBefore(e,null); }
        removeChild(e) { return wrap(op(this.key, 'detach', e.key)); }
        remove() { this.parentNode?.removeChild(this); }
        querySelector(s) { return wrap(op(this.key, 'select', s)); }
        querySelectorAll(s) { return op(this.key, 'selectAll', s).map(wrap); }
        focus(options) { return op(this.key, 'focus', options?.focusVisible ? '1' : '0'); }
        addEventListener(type, cb) {
            if (!this.listeners.has(type)) {
                op(this.key, 'listen', type);
                this.listeners.set(type, new Set());
            }
            this.listeners.get(type).add(cb);
        }
        removeEventListener(type, cb) { this.listeners.get(type)?.delete(cb); }
    }
    for (const name of ['clientWidth','clientHeight','offsetWidth','offsetHeight','offsetLeft','offsetTop',
                         'scrollWidth','scrollHeight','scrollLeft','scrollTop']) {
        Object.defineProperty(Element.prototype, name, {
            get() { return op(this.key, name); },
            set(v) { op(this.key, name, String(v)); }
        });
    }
    const document = wrap(1);
    document.createElement = tag => wrap(op(1,'create',tag));
    document.createElementNS = (_,tag) => document.createElement(tag);
    document.createTextNode = text => wrap(op(1,'newText',String(text)));
    document.getElementById = id => wrap(op(1,'byId',id));
    const timers = new Map(), frames = new Map();
    let serial = 0, time = 0;
    function timer(fn, delay, repeat, args) {
        const d = Math.max(0,Number(delay)||0);
        timers.set(++serial, {fn, at:time+d, delay:d, repeat, args});
        return serial;
    }
    const empty = () => {};
    const deviceListeners = new Set();
    function lookup(source, path) {
        return path.replace(/\[(\d+)\]/g, '.$1').split('.').reduce((value, key) => {
            if (Array.isArray(value) && key === 'size') return value.length;
            return value != null && Object.hasOwn(value, key) ? value[key] : null;
        },source) ?? null;
    }
    Object.assign(globalThis, {
        document, window: globalThis,
        console: {log:empty,info:empty,debug:empty,warn:(...s)=>op(1,'warn',s.join(' ')),error:(...s)=>op(1,'error',s.join(' '))},
        vacuus: {
            view:{width,height}, emit:empty,
            inputDevice:() => inputDevice,
            onInputDeviceChange:fn => {deviceListeners.add(fn); return () => deviceListeners.delete(fn);},
            onModelChange:() => empty,
            model: name => ({ get: path => lookup(models[name],path) }),
            translate: (key, values) => key.replace(/\{([^{}]+)\}/g, (s,k)=>values?.[k] ?? s)
        },
        performance:{now:()=>time},
        requestAnimationFrame: fn => {frames.set(++serial,fn); return serial;},
        cancelAnimationFrame: id => frames.delete(id),
        setTimeout: (fn, delay, ...args) => timer(fn,delay,false,args),
        setInterval: (fn, delay, ...args) => timer(fn,delay,true,args),
        clearTimeout: id => timers.delete(id), clearInterval: id => timers.delete(id),
        __device: next => {
            if (inputDevice === next) return;
            inputDevice = next;
            for (const fn of [...deviceListeners]) fn(next);
        },
        __step: ms => {
            time = ms;
            const pending = [...frames];
            for (const [id,t] of [...timers]) {
                if (t.at > time || !timers.has(id)) continue;
                if (t.repeat) t.at = time + t.delay; else timers.delete(id);
                t.fn(...t.args);
            }
            for (const [id,fn] of pending) if (frames.delete(id)) fn(time);
        },
        __dispatch: (key,type,target) => {
            const node=wrap(key);
            const event={type,target:wrap(target),currentTarget:node,params:{}};
            for (const fn of node.listeners.get(type) || []) fn.call(node,event);
        }
    });
})
