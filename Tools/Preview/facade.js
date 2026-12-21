// Static capture host. All layout, selectors and node ownership stay with RmlUi.
((op, models, width, height, inputDevice, debug, locale, [left=0,top=0,right=0,bottom=0]) => {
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
        getBoundingClientRect() {
            const [x,y,width,height] = op(this.key, 'rect') ?? [0,0,0,0];
            return {x, y, left:x, top:y, width, height, right:x+width, bottom:y+height};
        }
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
    const modelListeners = new Map();
    function lookup(source, path) {
        return path.replace(/\[(\d+)\]/g, '.$1').split('.').reduce((value, key) => {
            if (Array.isArray(value) && key === 'size') return value.length;
            return value != null && Object.hasOwn(value, key) ? value[key] : null;
        },source) ?? null;
    }
    Object.assign(globalThis, {
        document, window: globalThis,
        console: {log:debug?(...s)=>op(1,'log','log',s.join(' ')):empty,
            info:debug?(...s)=>op(1,'log','info',s.join(' ')):empty,
            debug:debug?(...s)=>op(1,'log','debug',s.join(' ')):empty,
            trace:debug?(...s)=>op(1,'log','trace',s.join(' ')+'\n'+new Error().stack):empty,warn:(...s)=>op(1,'warn',s.join(' ')),error:(...s)=>op(1,'error',s.join(' '))},
        vacuus: {
            view:{width,height,safeArea:{left,top,right,bottom}}, emit:debug?(name)=>op(1,'log','emit',String(name)):empty,
            meshTurntable:true,
            materials: () => op(1,'materials'),
            setMaterialScalar: (...args) => op(1,'setMaterialScalar',...args),
            setMaterialVector: (...args) => op(1,'setMaterialVector',...args),
            inputDevice:() => inputDevice,
            onInputDeviceChange:fn => {deviceListeners.add(fn); return () => deviceListeners.delete(fn);},
            onModelChange:(name, fn) => {
                if (!modelListeners.has(name)) modelListeners.set(name, new Set());
                const listeners = modelListeners.get(name);
                listeners.add(fn);
                return () => listeners.delete(fn);
            },
            model: name => ({ get: path => lookup(models[name],path) }),
            translate: (key, values) => (Object.hasOwn(locale.strings || {},key) ? locale.strings[key] : key).replace(/\{([^{}]+)\}/g, (s,k)=>values?.[k] ?? s)
        },
        performance:{now:()=>time},
        requestAnimationFrame: fn => {frames.set(++serial,fn); return serial;},
        cancelAnimationFrame: id => frames.delete(id),
        setTimeout: (fn, delay, ...args) => timer(fn,delay,false,args),
        setInterval: (fn, delay, ...args) => timer(fn,delay,true,args),
        clearTimeout: id => timers.delete(id), clearInterval: id => timers.delete(id),
        __model: patches => {
            const changed = new Set();
            for (const {name, values} of patches) {
                for (const [field, value] of Object.entries(values)) models[name][field] = value;
                changed.add(name);
            }
            for (const name of changed) for (const fn of [...(modelListeners.get(name) || [])]) fn();
        },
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
        __dispatch: (key,type,target,params) => {
            const node=wrap(key);
            let stop=0;
            const event={type,target:wrap(target),currentTarget:node,params,
                preventDefault(){stop ||= 1;},stopPropagation(){stop ||= 1;},stopImmediatePropagation(){stop=2;}};
            for(const [name,alias] of Object.entries({mouse_x:'mouseX',mouse_y:'mouseY',button:'button',
                key_identifier:'keyIdentifier',text:'text',shift_key:'shiftKey',ctrl_key:'ctrlKey',alt_key:'altKey',meta_key:'metaKey'}))
                if (name in params) event[alias]=name.endsWith('_key') ? !!params[name] : params[name];
            for (const fn of [...(node.listeners.get(type) || [])]) {
                fn.call(node,event);
                if (stop===2) break;
            }
            return stop;
        }
    });
})
