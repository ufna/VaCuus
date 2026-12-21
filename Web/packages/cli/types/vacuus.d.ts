/*
 * vacuus.d.ts — the HAND-WRITTEN typed surface of the VaCuus JS facade
 * (the M5 research decision: hand-written over generated, because the facade is
 * ~50 members whose semantics need prose, not a mechanical mirror of thunks).
 *
 * THIS FILE IS LOAD-BEARING FOR A TEST. `vacuus manifest` extracts every name
 * declared here into Content/DevUI/Tests/vacuus-api-manifest.json (committed),
 * and the in-engine conformance test (VaCuus.Js.Preact.Conformance) walks the
 * REAL prototypes and globals against that manifest BOTH WAYS: a name typed here
 * but absent in the engine fails, and a name present in the engine but not typed
 * here fails. Editing this file without re-running `vacuus manifest` fails the
 * node-side staleness check (`vacuus manifest --check`, run by Web/smoke.mjs).
 *
 * EXTRACTION CONTRACT (lib/manifest.mjs): interface names map to manifest
 * groups — VaCuusElement -> element, VaCuusDocument (own members) -> document,
 * VaCuusEvent -> eventPrototype (methods) / eventInstance (required props) /
 * eventAliases (OPTIONAL props — excluded from the walk: they exist per dispatch
 * only when the RmlUi event carried the parameter, VaCuusJsEvents.cpp:258-284),
 * VaCuusClassList -> classList, VaCuusHost -> vacuus, VaCuusConsole -> console,
 * `declare var|function` statements -> globals. VaCuusStyle is deliberately NOT
 * walked: `style` mints a fresh JS Proxy per access whose own-key enumeration is
 * trap-defined, not prototype truth.
 */

/**
 * One RmlUi element (or text node, or the document — nodeType discriminates).
 * Wrappers are identity-cached: two lookups of the same live element are `===`.
 * THE NEVER-THROW CONTRACT: a dead wrapper (its element was destroyed — an
 * innerRML write on an ancestor, C++ tree surgery, document close) answers null/
 * undefined/false from every member instead of throwing; tree ops on it no-op.
 */
interface VaCuusElement {
	/** Returns the appended child, or null (cycle, cross-context, dead handle). */
	appendChild(child: VaCuusElement): VaCuusElement | null;
	/** Null/dead/absent ref appends (DOM semantics for null; a non-child ref appends where DOM throws). */
	insertBefore(child: VaCuusElement, ref: VaCuusElement | null): VaCuusElement | null;
	/** The removed child stays alive detached, identity preserved. */
	removeChild(child: VaCuusElement): VaCuusElement | null;
	/** Destroys this element and its subtree; every wrapper into it goes dead. */
	remove(): void;
	/** Deviation from DOM: self never matches. */
	querySelector(selector: string): VaCuusElement | null;
	querySelectorAll(selector: string): VaCuusElement[];
	/** Deviation from DOM: starts at the parent, so self never matches. */
	closest(selector: string): VaCuusElement | null;
	getAttribute(name: string): string | null;
	/** Synchronous: `setAttribute("class", …)` restyles immediately. */
	setAttribute(name: string, value: string | number | boolean): void;
	removeAttribute(name: string): void;
	id: string;
	/** LOWERCASE (RmlUi's GetTagName), i.e. DOM localName semantics — not DOM's uppercase tagName. */
	readonly tagName: string;
	/** RmlUi markup in/out. SET DESTROYS ALL CHILDREN synchronously — their wrappers go dead. */
	innerRML: string;
	readonly parentNode: VaCuusElement | null;
	/** DOM children only — #text children filtered out (that IS the DOM contract for children). */
	readonly children: VaCuusElement[];
	/** Unfiltered: #text children included. Fresh snapshot array per read. */
	readonly childNodes: VaCuusElement[];
	readonly firstChild: VaCuusElement | null;
	readonly lastChild: VaCuusElement | null;
	readonly nextSibling: VaCuusElement | null;
	readonly previousSibling: VaCuusElement | null;
	/** 1 element, 3 text, 9 document. */
	readonly nodeType: number;
	/** Alias of tagName (which already carries localName semantics). */
	readonly localName: string;
	/** Fresh {name, value} snapshot array per read (preact's adoption path walks it). */
	readonly attributes: { name: string; value: string }[];
	/**
	 * Text nodes only: the text, set through ElementText::SetText — NEVER an RML
	 * parse, so `{{…}}` in user data renders literally (the brace-injection
	 * bypass). Reads null on non-text elements; writes no-op there.
	 */
	nodeValue: string | null;
	/** Alias of nodeValue — preact's text-update write (`dom.data = value`). */
	data: string | null;
	/**
	 * Fresh object per access (`el.classList !== el.classList`). Backed by
	 * SetClass/IsClassSet, NEVER the class attribute: getAttribute("class") does
	 * not see classList writes. Under preact, class is preact's — drive it
	 * through props, not classList, on preact-owned nodes.
	 */
	readonly classList: VaCuusClassList;
	/** Fresh Proxy per access; camelCase maps to kebab-case; see VaCuusStyle. */
	readonly style: VaCuusStyle;
	/**
	 * Moves RmlUi focus to this element for a keyboard or gamepad highlight.
	 * Uses current computed styles: the element and its ancestors must be
	 * visible, its `focus` must allow focus, and its `tab-index` must be `auto`.
	 * Returns whether RmlUi accepted focus; refusal leaves the current focus
	 * unchanged. A dead handle returns false, including when an options getter
	 * destroys the receiver.
	 * The boolean lets a caller find a focusable row above a label:
	 * `while (el && !el.focus()) el = el.parentNode;`.
	 * `{focusVisible: true}` also sets `:focus-visible` when focus moves.
	 * The default is false. Re-focusing the current element leaves its existing
	 * pseudo classes unchanged because RmlUi dispatches no new focus event.
	 * Releasing focus remains the host's NavigateBack operation.
	 */
	focus(options?: VaCuusFocusOptions): boolean;
	/**
	 * Scrolls every ancestor scroll container so this element is visible, DOM
	 * defaults included: no argument means `{block: "start", inline: "nearest",
	 * behavior: "auto"}`, and `scrollIntoView(false)` aligns with the bottom edge.
	 * Deviation from DOM: a keyword outside the enumeration falls back to the
	 * default instead of throwing TypeError (the never-throw contract). RmlUi's
	 * own fifth alignment, `adaptive`, has no DOM spelling and is not exposed.
	 * Deviation from DOM, and the one you will SEE: the default `behavior:
	 * "auto"` animates here, where a browser jumps. `auto` defers to the
	 * context's configured scroll behavior, which is smooth unless the host
	 * calls `Context::SetDefaultScrollBehavior(Instant)`; the DOM's `auto`
	 * instead defers to the scrolling box's `scroll-behavior`, whose initial
	 * value is instant, and RCSS has no such property to set. Pass
	 * `behavior: "instant"` for browser parity.
	 */
	scrollIntoView(options?: boolean | VaCuusScrollIntoViewOptions): void;
	/**
	 * The vertical scroll offset in px. A write rounds to a whole pixel and
	 * clamps to [0, scroll height - client height]; NaN and ±Infinity write 0,
	 * the CSSOM rule. Reads null on a dead handle.
	 * Deviations from DOM, all three RmlUi's own behaviour:
	 * - the clamp uses the CURRENT layout. Nothing is laid out first the way a
	 *   browser flushes layout, so a write in the same frame as a content change
	 *   clamps against the old content. Writing 0 is always exact;
	 * - `scroll` is dispatched synchronously, inside the assignment, and only
	 *   when the offset moved -- not on the next frame;
	 * - a write does not cancel a smooth scroll already running on the element:
	 *   RmlUi goes on adding the rest of its distance to the new offset.
	 */
	scrollTop: number;
	/** The horizontal scroll offset in px; scrollTop's rules, on the other axis. */
	scrollLeft: number;
	/**
	 * The border box against the context's top-left, in px. Geometry reads
	 * update layout as needed, so a class toggled or a :hover gained this
	 * frame can be measured. Deviation: a
	 * `transform` is not applied -- a transformed element reports its
	 * untransformed box. A dead handle measures as zeros, and so does an
	 * element out of the tree (removed, or inside a removed subtree), as a
	 * browser's detached element does. Deviation: an element hidden with
	 * `display: none` in the tree keeps the box of its last layout.
	 * A read can run script: the flush advances animations and dispatches
	 * any `transitionend` / `animationend` that completed, so a listener may
	 * change the document before the read returns. Inside callbacks during
	 * an active tree update, geometry uses the last laid-out boxes.
	 */
	getBoundingClientRect(): { x: number; y: number; left: number; top: number; right: number; bottom: number; width: number; height: number };
	/**
	 * The element offsets are measured from (an absolute box's containing block). Null on a dead handle, before
	 * any layout has placed the element, and once it is out of the tree. Deviation: an element hidden with
	 * `display: none` in the tree answers the parent of its last layout, where a browser answers null, and a
	 * `position: fixed` box answers its containing block: RmlUi places it as it places an absolute box.
	 */
	readonly offsetParent: VaCuusElement | null;
	/**
	 * Border box against offsetParent's border box, in px. Null on a dead handle, 0 out of the tree; the four offset*
	 * and four client* read the same way. Deviation: all eight are fractional px (RmlUi's own floats), where a browser
	 * rounds them to integers.
	 */
	readonly offsetLeft: number | null;
	readonly offsetTop: number | null;
	/** The border box's size, in px. */
	readonly offsetWidth: number | null;
	readonly offsetHeight: number | null;
	/** The left and top border widths, in px: the padding box starts this far inside the border box. */
	readonly clientLeft: number | null;
	readonly clientTop: number | null;
	/** The padding box less any scrollbar, in px. */
	readonly clientWidth: number | null;
	readonly clientHeight: number | null;
	/** DOM duplicate rule; options object honored for `capture` only. Non-function listener throws TypeError. */
	addEventListener(type: string, listener: (ev: VaCuusEvent) => void, options?: boolean | { capture?: boolean }): void;
	removeEventListener(type: string, listener: (ev: VaCuusEvent) => void, options?: boolean | { capture?: boolean }): void;
	/** params values cross as bool/number/string only. Returns DOM's "false if canceled". */
	dispatchEvent(type: string, params?: Record<string, boolean | number | string>): boolean;
}

/**
 * The document wrapper — RmlUi's ElementDocument IS the body element, so this
 * interface EXTENDS the element surface and `document.body === document`.
 */
interface VaCuusDocument extends VaCuusElement {
	/** Tag is lowercased. `createElement("#text")` mints a text node (prefer createTextNode). */
	createElement(tag: string): VaCuusElement | null;
	/** Preact's ONLY element-creation call (E-P1); the namespace is ignored — RmlUi has none. */
	createElementNS(namespace: string | null, tag: string): VaCuusElement | null;
	/** Verbatim text, scanner-bypassed (see nodeValue). Numbers coerce to string. */
	createTextNode(text: string | number): VaCuusElement | null;
	getElementById(id: string): VaCuusElement | null;
	/** `document.body === document` — feature-test with nodeType 9, not identity. */
	readonly body: VaCuusDocument;
}

/**
 * The event object a listener receives — a FRESH object per invocation (no
 * identity across listeners of one dispatch; stashing one past the dispatch
 * leaves it dead-not-dangling). Inside a handler `this` is the currentTarget.
 * The OPTIONAL members exist only when the RmlUi event carried the matching
 * parameter (mouse events carry mouse_x, key events key_identifier, …).
 */
interface VaCuusEvent {
	/** DEVIATION: maps to StopPropagation — RmlUi has no separate default-action veto, so this also stops bubbling. */
	preventDefault(): void;
	stopPropagation(): void;
	stopImmediatePropagation(): void;
	readonly type: string;
	/** Identity-cached: `ev.target === document.getElementById(…)` holds. */
	readonly target: VaCuusElement | null;
	readonly currentTarget: VaCuusElement | null;
	/** DOM numbering: 1 capture, 2 at-target, 3 bubble. */
	readonly eventPhase: number;
	/** Every convertible RmlUi parameter, verbatim keys. */
	readonly params: Record<string, boolean | number | string>;
	readonly mouseX?: number;
	readonly mouseY?: number;
	readonly button?: number;
	readonly keyIdentifier?: number;
	readonly text?: string;
	readonly ctrlKey?: boolean;
	readonly shiftKey?: boolean;
	readonly altKey?: boolean;
	readonly metaKey?: boolean;
}

/** One token per call — no variadic add/remove (DOM allows several; the facade does not). */
interface VaCuusClassList {
	add(token: string): void;
	remove(token: string): void;
	toggle(token: string): boolean;
	contains(token: string): boolean;
}

/**
 * The style proxy (fresh per `.style` access). Property names map camelCase ->
 * kebab-case on get, set AND delete (`--custom` keys pass verbatim); values are
 * RmlUi property strings. BARE NUMBERS ARE REFUSED by RmlUi's parser with its
 * own warning — the facade appends no unit because preact appends `px` itself
 * (props.js:23); hand-written JS must write "100px", not 100.
 * NOT part of the conformance walk (see the header).
 */
interface VaCuusStyle {
	setProperty(name: string, value: string): boolean;
	removeProperty(name: string): void;
	[property: string]: any;
}

/**
 * scrollIntoView's options dictionary. `behavior: "auto"` defers to the
 * context's configured scrolling (Context::SetDefaultScrollBehavior), which is
 * smooth unless the host changed it. An argument type, not a facade object:
 * NOT part of the conformance walk (see the header).
 */
interface VaCuusScrollIntoViewOptions {
	block?: 'start' | 'center' | 'end' | 'nearest';
	inline?: 'start' | 'center' | 'end' | 'nearest';
	behavior?: 'auto' | 'instant' | 'smooth';
}

/**
 * focus() options. `focusVisible` sets `:focus-visible` alongside `:focus`,
 * for a highlight the player drove from a key or a pad rather than a press.
 * An argument type, not a facade object: NOT part of the conformance walk.
 */
interface VaCuusFocusOptions {
	focusVisible?: boolean;
}

/** console.* — each argument stringified, joined by spaces, to LogVaCuusJS. */
interface VaCuusConsole {
	log(...args: any[]): void;
	info(...args: any[]): void;
	warn(...args: any[]): void;
	error(...args: any[]): void;
}

/** Data that can cross a live edit. Scripts must exclude secrets and validate incoming state. */
type VaCuusReloadValue = string | number | boolean | null | readonly VaCuusReloadValue[] | { readonly [name: string]: VaCuusReloadValue };

/** Parameter values are registration defaults. Color components are linear RGBA. */
type VaCuusMaterialParameter = { description: string } & (
	{ type: 'scalar'; default: number } |
	{ type: 'vector'; default: [number, number, number, number] }
);

interface VaCuusMaterialCatalog {
	version: 1;
	materials: Record<string, {
		description: string;
		asset: string;
		static: boolean;
		parameters: Record<string, VaCuusMaterialParameter>;
		preview?: { effect?: string; color?: string };
	}>;
}

/** The `vacuus` host object (M4 spec 3.11 + the M5 localization hook). */
interface VaCuusHost {
	/** Last intentional input in this view. Keyboard includes the mouse. */
	inputDevice(): 'keyboard' | 'gamepad' | 'touch';
	/** Subscribes to actual transitions. The returned function unsubscribes safely even during dispatch. */
	onInputDeviceChange(callback: (device: 'keyboard' | 'gamepad' | 'touch') => void): () => void;
	/**
	 * Fire-and-forget to the game thread (UVaCuusView::OnJsEvent). Payload: own
	 * enumerable string properties, flat; bool/number/string values cross,
	 * everything else is SKIPPED (not stringified). Returns false when dropped
	 * (queue full / no UI thread) — backpressure is observable where it happens.
	 */
	emit(name: string, payload?: Record<string, boolean | number | string>): boolean;
	/**
	 * Mints a FRESH {name, get} per call (`vacuus.model('hud') !==
	 * vacuus.model('hud')`); existence does not validate the name. get(path)
	 * reads the UI shadow ("Health", "Killfeed[0].Killer", "Rows.size"); an
	 * unbound name/path reads null with one Warning per (model, path).
	 */
	model(name: string): { readonly name: string; get(path: string): boolean | number | string | null };
	/** Called after this view applies a model update. Read current values with model(name).get(path). */
	onModelChange(name: string, callback: () => void): () => void;
	/** Fresh copy of the active UI material catalog. */
	materials(): VaCuusMaterialCatalog;
	/** True when the write entered the queue. Writes target one registration, shared by its owner’s views. */
	setMaterialScalar(key: string, parameter: string, value: number): boolean;
	/** Like setMaterialScalar, with four finite linear RGBA components. */
	setMaterialVector(key: string, parameter: string, r: number, g: number, b: number, a: number): boolean;
	/** Process-wide UI-frame figures from the always-on last-sample store; zeros until the scopes have run. */
	stats(): { updateMs: number; renderMs: number; fps: number };
	/**
	 * Resident UI textures, process-wide (VaCuus-dqs.1). SEPARATE FROM stats() on purpose:
	 * that one is per-frame wall clock, this only moves when a document loads or drops an
	 * image, and a per-frame reader should not mistake one for the other.
	 *
	 * `bytes` IS WHAT THE PLATFORM ACTUALLY RESERVES whenever it can be asked, and
	 * `bytesAreAllocated` is true then. Where no RHI can answer — a NullRHI run — it falls back
	 * to the logical extent × block-bytes figure and the flag is false. THE TWO DIFFER BY ~46%
	 * ON ICON-SIZED ART (a 213×276 RGBA8 reserves 344,064 B against 235,152 logical, because
	 * padding is per row and a narrow texture wastes a larger fraction of every one), so a
	 * script that reports `bytes` without the flag is reporting a number whose meaning depends
	 * on how the process was launched.
	 *
	 * A PUBLISHED SNAPSHOT, so it can be one frame stale: the truth lives in the render
	 * thread's texture maps and reading them synchronously would stall the UI thread on the
	 * renderer once per call. Textures are shared by SOURCE, so N elements with one `src` count
	 * once — and RmlUi never evicts a file texture on its own, so a number that only grows is
	 * the documented behaviour rather than a leak.
	 */
	textureStats(): { count: number; bytes: number; bytesAreAllocated: boolean };
	/**
	 * Drop this view's cached copy of one file texture, keyed by the VFS source an `<img src>`
	 * was written with (VaCuus-dqs.2). Answers whether anything was actually cached under it —
	 * a mistyped source is the likeliest bug here, and false is how you find out.
	 *
	 * THE REASON THIS EXISTS: RmlUi's texture cache has NO EVICTION. Closing a document does
	 * not drop its images, so a catalogue screen holds every icon it has ever shown for the
	 * life of the UI thread. `vacuus.onUnload` is the natural place to call this.
	 *
	 * SAFE ON AN IMAGE STILL ON SCREEN — it reloads on next use, because elements hold an
	 * index rather than a handle. Releasing too eagerly costs a decode (a hitch), never a blank
	 * element. Per view by construction; a script cannot reach another view's cache.
	 *
	 * Throws TypeError on a non-string, and on '' — use releaseTextures() to mean all of them.
	 */
	releaseTexture(source: string): boolean;
	/** Every cached file texture in THIS view. See releaseTexture. */
	releaseTextures(): void;
	/** Getter, computed per read: width/height track the context through resizes. 0x0 before a document binds. */
	readonly view: { id: number; width: number; height: number; safeArea: { left: number; top: number; right: number; bottom: number } };
	/**
	 * Assign a function; invoked at document close/replace/view removal, before
	 * the tree dies — the place to serialize transient state via emit. Null until
	 * assigned (feature-testable, like `document`).
	 */
	onUnload: (() => void) | null;
	/** Editor only. Null until assigned, undefined in games. Called before unload on a preserved edit. */
	saveReloadState: (() => VaCuusReloadValue | undefined) | null | undefined;
	/** Available before the first script on a preserved edit. Undefined on a cold start or in games. */
	readonly reloadState: VaCuusReloadValue | undefined;
	/**
	 * Assign a function; invoked after the game publishes a new translation table, once per
	 * view. `tag` is whatever the pusher labelled it with ("ru", a culture name, anything) —
	 * the plugin never interprets it. Null until assigned, like `onUnload`.
	 *
	 * ORDERING IS GUARANTEED: the new table is already installed when this runs, so
	 * `vacuus.translate` inside the handler answers in the NEW language.
	 *
	 * You need this only for strings JS builds itself. Markup written `{{ t.key }}` inside a
	 * data model re-translates on its own, with no reload and no callback.
	 */
	onLanguageChanged: ((tag: string) => void) | null;
	/** console.log under the host name — the same thunk, so the two cannot drift. */
	log(...args: any[]): void;
	/**
	 * THE LOCALIZATION HOOK (M5 spec §2(l)). Synchronous lookup in the last
	 * translation table the game published (UVaCuusSubsystem::SetTranslationTable
	 * — publish-by-replacement snapshots; there is no per-call game callback,
	 * because this answers DURING JS execution on the UI thread). Identity on any
	 * miss; no table ever published logs one Verbose per context. Then `{name}`
	 * tokens are replaced from params (bool/number/string; integral numbers print
	 * without a decimal tail). Single braces render literally in RmlUi — only
	 * `{{` is a data expression — so an unsubstituted token is visible, not live.
	 */
	translate(key: string, params?: Record<string, boolean | number | string>): string;
}

/** NULL until a document is ready (feature-test `document === null`), then the document wrapper. */
declare var document: VaCuusDocument | null;
declare var console: VaCuusConsole;
declare var vacuus: VaCuusHost;

/** No extra-argument forwarding (browser setTimeout(fn, ms, a, b) drops a, b here). Ids are per-context, from 1. */
declare function setTimeout(callback: () => void, delayMs?: number): number;
declare function setInterval(callback: () => void, delayMs?: number): number;
/** One operation under both names; unknown ids (including 0) are no-ops. */
declare function clearTimeout(id: number): void;
declare function clearInterval(id: number): void;
/** Fires at the NEXT UI frame's pump top with the frame clock in MILLISECONDS (browser convention). Handles are their own namespace — cancelAnimationFrame(timerId) cancels nothing. */
declare function requestAnimationFrame(callback: (timestampMs: number) => void): number;
declare function cancelAnimationFrame(handle: number): void;
