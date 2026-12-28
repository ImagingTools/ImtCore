// The item tree: Item, Rectangle, Text, Canvas, MouseArea, GridLayout, ListView, FontLoader, Timer.
//
// The properties of an item are accessors, so scripts read and write them as plain JavaScript
// properties. Everything that is not a QML property starts with `$` (internal state and methods).
// Geometry follows the model of the C++ viewer: `$resolve()` applies anchors, `$arrange()` lets a
// layout item position its children, `$render()` draws through the renderer with a matrix stack.

import { CanvasContext, commandsExceed, replayCommands } from './canvas.js';
import { fonts } from './fonts.js';
import { layoutRichText, linkAtPoint, mightBeRichText, paintRichText, parseRichText } from './richtext.js';
import { KEY, MODIFIERS, parseKeySequence, pointerState, qtKeyToDom, STANDARD_KEYS } from './keys.js';
import { QmlError } from './lexer.js';
import { colorToString, parseColor, toColor, toFloat } from './util.js';

// Text.TextFormat, numbers as in Qt, so that an int property holds them. A name assigned by a script is read as its number.
export const TEXT_FORMAT = Object.freeze({ PlainText: 0, RichText: 1, AutoText: 2, MarkdownText: 3, StyledText: 4 });
const toTextFormat = (value) => TEXT_FORMAT[value] ?? (Number(value) || 0);

// ----- Hooks the engine fills in -----

export const hooks = {
	// Called when `Qt.binding(fn)` is assigned to a property: path is e.g. ['anchors', 'margins'].
	installBinding(item, path, fn) {
		throw new QmlError('Qt.binding is not available');
	},
	report(error, where) {
		console.error(`QML error: ${where}: ${error.message}`);
	},
	loadFont(loader, source) {
		loader.$name = '';
		loader.$status = 'Error';
	},
	// (image item, source) => void: the engine resolves the path and calls image.$setImage(img, status).
	loadImage(image, source) {
		image.$setImage(null, 3);
	},
	// (item, name, args) => boolean: true if the signal emission was postponed.
	defer: null,
	// (model) => void: a ListModel changed while Component.onCompleted is running.
	syncModel: null,
	// (repeater) => void: its delegate component was replaced and the items must exist before the next line.
	syncRepeater: null,
	// (area) => void: a MouseArea waits for pressAndHold; () => seconds: the time of the engine.
	watchHold: null,
	// (flickable) => void: a Flickable runs on after the release (the engine calls its $flickTick with every frame).
	watchFlick: null,
	now: () => 0,
	// (item) => void: a Binding or Connections item changed and must apply before the next statement.
	syncBinding: null,
	syncConnection: null,
	// () => boolean: true while Component.onCompleted handlers run.
	completing: null,
	// (item, name) => void: a custom property that has `onNameChanged` handlers got a new value.
	changed: null,
	// (type, parent) => item: an object of a type of the engine that has no QML file (BaseModel); (url) => Component: Qt.createComponent.
	instantiateType: null,
	createComponent: null,
	// (item) => void: the x, y, width or height of an item that has change handlers got another value.
	geometry: null,
	changeSignal: null,
	initializeProperty: null,
	release: null,
	// > 0 while the engine itself writes a value (a binding result, an initial value): such writes keep the binding.
	engineWrite: 0,
	// > 0 while the engine runs an animation or a timer of a hidden item (Engine.setTime): what a hidden item asks for is
	// remembered in `quietDirty` instead of requesting a frame, the engine repaints later in one go.
	quiet: 0,
	quietDirty: false,
	// The binding whose function is running, or null. Getters subscribe it to the property they return.
	reading: null,
	// (item, name) => void. Null until the engine connects them.
	depend: null,
	notify: null,
	// (item, name) => void: readers of a property whose value the layout changed are marked to run again.
	dirty: null,
	// (loader) => void: source, sourceComponent or active changed after construction.
	reloadLoader: null,
	// (item, name) => void: a script assigned a value over a bound property, which removes the binding.
	breakBinding: null,
	breakUnrun: null,
	// (text, html) => void / () => { text, html }: the clipboard of the page.
	clipboardWrite() {},
	clipboardRead() {
		return { text: '', html: '' };
	},
	// A model changed: a new frame is needed.
	touch() {},
	// (item) => void: an editor got the focus and its text cursor has to blink.
	caret() {},
	// () => Item|null: the QML document host. `mapToItem(null)` / `mapFromItem(null)` use its
	// origin so coordinates match the window content item (not viewer chrome above the host).
	mapOrigin: null,
};

// The result of Qt.binding(function): assigning it to a property creates a binding.
export class BindingValue {
	constructor(fn) {
		this.fn = fn;
	}
}

const WHITE = parseColor('#ffffff');
const BLACK = parseColor('#000000');
// Item.TransformOrigin: an int enum like in Qt, so `property int o: Item.Center` is valid.
export const TRANSFORM_ORIGIN = Object.freeze({
	TopLeft: 0, Top: 1, TopRight: 2, Left: 3, Center: 4, Right: 5, BottomLeft: 6, Bottom: 7, BottomRight: 8,
});
const ORIGIN_FRACTIONS = [[0, 0], [0.5, 0], [1, 0], [0, 0.5], [0.5, 0.5], [1, 0.5], [0, 1], [0.5, 1], [1, 1]];

const same = (a, b) => a === b || (a !== a && b !== b);

// Intermediate results of coordinate mapping (avoids allocations).
let hitX = 0;
let hitY = 0;

let destroyObserver = null;
export function setDestroyObserver(callback) {
	destroyObserver = callback;
}

// The destroyed items wait for the end of the running script, then let go of what they hold (Item.$sever).
let severQueue = null;
function severLater(item) {
	if (severQueue === null) {
		severQueue = [];
		queueMicrotask(() => {
			const list = severQueue;
			severQueue = null;
			for (const dead of list) dead.$sever();
		});
	}
	severQueue.push(item);
}

// ----- Keyboard focus -----

// One focused child per focus scope. The root (and every FocusScope) is a scope.
// `activeFocus` is that chain only after the window has been shown: during the
// first Component.onCompleted the offscreen window is not active yet.
let activeLeaf = null;
let chainLeaf = null;
let sceneActive = false;
let activeSet = new Set();

export function getFocusItem() {
	return activeLeaf !== null ? activeLeaf : chainLeaf;
}

// Non-zero while the pointer press or click of the user is handled: forceActiveFocus() there is what the user asked for (a click on a row
// of a list that is not active gives the row the active focus, so the keys go to it).
let userGesture = 0;

export function userGestureScope(fn) {
	userGesture++;
	try {
		return fn();
	} finally {
		userGesture--;
	}
}

export function resetFocus() {
	activeLeaf = null;
	chainLeaf = null;
	sceneActive = false;
	activeSet = new Set();
	focusQueue = [];
	forceGen = 0;
}

export function setSceneActive(active) {
	sceneActive = Boolean(active);
}

// Drop the focus held by an item that is going away.
export function setFocusItem(item) {
	if (item !== null && item !== undefined) {
		item.forceActiveFocus();
		return;
	}
	activeLeaf = null;
	chainLeaf = null;
	refreshActive();
	hooks.touch();
}

function nearestScope(item) {
	let scope = item.$parent;
	while (scope !== null && !scope.$isFocusScope) scope = scope.$parent;
	return scope;
}

function emitFocus(item) {
	if (item.$focusBusy) return;
	item.$focusBusy = true;
	try {
		noteWrite(item, 'focus');
		if (item.$sigs !== null && item.$sigs.has('focusChanged')) item.$emit('focusChanged', []);
	} finally {
		item.$focusBusy = false;
	}
}

function emitActive(item) {
	noteWrite(item, 'activeFocus');
	if (item.$sigs !== null && item.$sigs.has('activeFocusChanged')) item.$emit('activeFocusChanged', []);
}

function focusLeaf(item) {
	let cur = item;
	const seen = new Set();
	while (cur !== null && cur.$isFocusScope && cur.$scopeFocus !== null && !seen.has(cur)) {
		seen.add(cur);
		cur = cur.$scopeFocus;
	}
	return cur;
}

function enclosingListView(item) {
	for (let p = item.$parent; p !== null; p = p.$parent) {
		if (p instanceof ListView) return p;
	}
	return null;
}

// True when `leaf` is the list or an ancestor of it (host FocusScope already owns this subtree).
function focusHostOwnsList(list, leaf) {
	for (let p = list; p !== null; p = p.$parent) {
		if (p === leaf) return true;
	}
	return false;
}

function updateChain(item) {
	let root = item;
	while (root.$parent !== null) root = root.$parent;
	chainLeaf = root.$isFocusScope && root.$scopeFocus !== null ? focusLeaf(root) : null;
}

function canBeActive(item) {
	for (let it = item; it !== null; it = it.$parent) {
		if (!it.$visible || it.$enabled === false) return false;
	}
	return true;
}

function refreshActive() {
	const next = new Set();
	if (sceneActive && activeLeaf !== null && activeLeaf.$destroyed !== true && canBeActive(activeLeaf)) {
		next.add(activeLeaf);
		for (let p = activeLeaf.$parent; p !== null; p = p.$parent) {
			if (p.$isFocusScope) next.add(p);
		}
	}
	const lost = [];
	const gained = [];
	for (const it of activeSet) if (!next.has(it)) lost.push(it);
	for (const it of next) if (!activeSet.has(it)) gained.push(it);
	activeSet = next;
	for (const it of lost) emitActive(it);
	for (const it of gained) emitActive(it);
}

// The first `focus: true` in a scope wins. Later siblings are cleared once their
// onFocusChanged handler is connected. Parents are settled before their children.
let focusQueue = [];
let forceGen = 0;

export function queueDeclarativeFocus(item) {
	focusQueue.push(item);
}

export function flushDeclarativeFocus() {
	const batch = focusQueue;
	if (batch.length === 0) return;
	focusQueue = [];
	const declined = [];
	for (const item of batch) {
		const lost = settleDeclarativeFocus(item);
		if (lost !== null) declined.push(lost);
	}
	// A nested item is cleared before its ancestor, so the deepest loss is logged first.
	// Siblings keep their source order.
	declined.sort((a, b) => {
		if (isFocusAncestor(a, b)) return 1;
		if (isFocusAncestor(b, a)) return -1;
		return 0;
	});
	for (const item of declined) emitFocus(item);
}

function isFocusAncestor(ancestor, item) {
	for (let p = item.$parent; p !== null; p = p.$parent) if (p === ancestor) return true;
	return false;
}

export function settleDeclarativeFocus(item) {
	if (!item.$focus) return null;
	const scope = nearestScope(item);
	if (scope === null) return null;
	if (scope.$scopeFocus === null || scope.$scopeFocus === item) {
		scope.$scopeFocus = item;
		updateChain(item);
		return null;
	}
	item.$focus = false;
	item.$focusDeclined = true;
	return item;
}

function setItemFocus(item, value, gen) {
	const fromForce = Boolean(gen);
	const next = Boolean(value);
	const scope = nearestScope(item);
	const already = item.$focus === next && (!next || scope === null || scope.$scopeFocus === item);
	if (already) {
		if (fromForce && next) emitFocus(item);
		return;
	}
	if (next) {
		const prev = scope === null ? null : scope.$scopeFocus;
		const declined = item.$focusDeclined === true;
		item.$focus = true;
		item.$focusDeclined = false;
		if (scope !== null) scope.$scopeFocus = item;
		if (fromForce) {
			item.$forceGen = gen;
			item.$forceOnce = prev === null || prev === item;
		}
		// A child that took an empty scope is notified again when its scope gains focus.
		if (fromForce && item.$isFocusScope && item.$scopeFocus !== null && item.$scopeFocus !== item && item.$scopeFocus.$forceGen === gen && item.$scopeFocus.$forceOnce === true) emitFocus(item.$scopeFocus);
		emitFocus(item);
		if (prev !== null && prev !== item && prev.$focus) {
			prev.$focus = false;
			emitFocus(prev);
		}
		// A scope assignment notifies twice. An item that was not turned down at creation
		// notifies again after the previous owner loses focus.
		if ((!fromForce && item.$isFocusScope) || (prev !== null && prev !== item && !declined)) emitFocus(item);
	} else if (item.$focus) {
		if (scope !== null && scope.$scopeFocus === item) scope.$scopeFocus = null;
		item.$focus = false;
		emitFocus(item);
		if (!fromForce && item.$isFocusScope) emitFocus(item);
	}
	updateChain(item);
}

function itemEnabled(item) {
	for (let it = item; it !== null; it = it.$parent) {
		if (it.$enabled === false) return false;
	}
	return true;
}

function takesTabFocus(item) {
	if (item.$tabFocus === true) return true;
	const policy = item.focusPolicy;
	return typeof policy === 'number' && (policy & 1) !== 0;
}

// ----- Property helpers -----

// A script writing a property that has a binding replaces the binding, as in Qt.
function scriptWrite(item, name) {
	const stack = hooks.changeStack;
	if (stack !== undefined) {
		for (let i = stack.length - 1; i >= 0; i--) {
			if (stack[i][0] === item && stack[i][1] === name) return;
		}
	}
	if (hooks.engineWrite === 0 && item.$bindings !== null && hooks.breakBinding !== null) hooks.breakBinding(item, name);
}

// While `fn` runs, a script write of this property does not remove its binding.
export function duringChange(item, name, fn) {
	if (hooks.changeStack === undefined) hooks.changeStack = [];
	hooks.changeStack.push([item, name]);
	try {
		fn();
	} finally {
		hooks.changeStack.pop();
	}
}

// While a binding function runs, the read subscribes that binding to the property. `trusted` says that every change of
// the value is announced with noteWrite or markReaders; a binding that read anything else is re-run on every pass.
function noteRead(item, name, trusted = false) {
	if (hooks.reading !== null && item !== null && item !== undefined) hooks.depend(item, name, trusted);
}

// The running binding read something whose changes are not announced (a model's rows, the scene position of an item).
export function readUntracked(what = 'untracked') {
	const binding = hooks.reading;
	if (binding !== null) {
		binding.volatileNow = true;
		// The rows of a model change by a script's doing, the other things (a position, a content size) with the layout.
		if (what !== 'rows') binding.layoutNow = true;
		if (binding.why === null) binding.why = what;
	}
}

// Announces that the layout or the tree changed a value that bindings read. Readers are only marked: the layout is running.
function markReaders(item, name) {
	if (hooks.dirty !== null) hooks.dirty(item, name);
}

// The tree above `item` changed: what depends on its parent, on it being visible or on it being enabled is read again
// (the readers below it follow the item's own `visible` and `enabled`).
function markReparented(item) {
	markReaders(item, 'parent');
	markReaders(item, 'visible');
	markReaders(item, 'enabled');
}

// A new value: bindings that read the property run before the setter returns.
function noteWrite(item, name) {
	if (item !== null && item !== undefined && hooks.notify !== null) hooks.notify(item, name);
}

// The geometry of an item changed: the engine polls the `onWidthChanged` handlers (and the like) of the items that it was told of.
function noteGeometry(item) {
	if (hooks.geometry !== null && item.$chg !== undefined) hooks.geometry(item);
}

// A script write (and a binding it updates inside onCompleted) reports onXChanged before the next line.
// Binding updates during a normal sweep stay with the polled pass, so width still runs before height.
function notifyGeometry(item, name) {
	noteGeometry(item);
	if (hooks.changed === null) return;
	if (hooks.engineWrite > 0 && (hooks.completing === null || !hooks.completing())) return;
	hooks.changed(item, name);
}

let layingOut = false;

// True while the scene runs its layout and binding passes: only there a geometry read may take the frame request.
let frameLoop = false;

// The number of the frame that is being drawn: the work that a list defers is limited per frame.
let frameNumber = 0;
// How many rows of the cache buffer a list builds in a frame (the bindings of a row run at the end of the frame, so the time of the
// building itself says little about what a row costs).
const LAZY_BUILD_ROWS = 2;

// The rows of a model that can be told apart by their data, or undefined
function rowsOf(model) {
	if (Array.isArray(model)) return model;
	if (model instanceof ListModel || (model instanceof TreeItemModel && model.$wrapped !== true)) return model.$rows;
	return undefined;
}

// The data of a row as text, equal for two rows that show the same: values, SDL objects (their properties) and lists
function rowSignature(value, depth) {
	if (value === null || typeof value !== 'object') return typeof value === 'function' ? '' : String(JSON.stringify(value));
	if (depth > 4) return '';
	if (value.$rows !== undefined) return `[${value.$rows.map((row) => rowSignature(row, depth + 1))}]`;
	const store = value.$custom !== undefined && value.$custom !== null ? value.$custom : value;
	let text = '{';
	for (const key of Object.keys(store)) {
		if (key[0] === '$' || key === 'owner' || key === 'parent' || key === '_internal') continue;
		text += `${key}:${rowSignature(store[key], depth + 1)},`;
	}
	return `${text}}`;
}

// The lists that have rows of their cache buffer left to build: they ask for the next frame when the frame is done.
const lazyViews = new Set();

export function flushLazyViews() {
	for (const view of lazyViews) view.$update();
	lazyViews.clear();
}

// The value of a property as it is now, without a layout that a read would ask for (the start value of a change handler)
let unlaidReads = 0;
export function readUnlaid(item, name) {
	unlaidReads++;
	try {
		return item[name];
	} finally {
		unlaidReads--;
	}
}

export function setFrameLoop(on) {
	frameLoop = on;
	if (on) frameNumber++;
}

// Bumped by every $update(): an item that found the layout current at this value still finds it so.
// The accessor pair of a QML property, shared by every object that declares one of that name, type and access: objects with the same
// functions keep the same hidden class, and nothing is allocated for them. The value is in `$custom` of the object.
const customDescriptors = new Map();
export function customDescriptor(name, coerce, readonly) {
	let byCoerce = customDescriptors.get(coerce);
	if (byCoerce === undefined) customDescriptors.set(coerce, (byCoerce = new Map()));
	const key = readonly ? `!${name}` : name;
	let descriptor = byCoerce.get(key);
	if (descriptor !== undefined) return descriptor;
	descriptor = {
			get() {
				if (this.$unrun && !this.$constructing && hooks.initializeProperty !== null) hooks.initializeProperty(this, name);
				noteRead(this, name, true);
				return this.$custom[name];
			},
			set(value) {
				if (value instanceof BindingValue) {
					if (readonly) throw new QmlError(`Cannot assign a binding to read-only property '${name}'`);
					hooks.installBinding(this, [name], value.fn);
					return;
				}
				// The declaration's own initializer and its binding updates are engine writes. A script assignment is not.
				if (readonly && hooks.engineWrite === 0) throw new QmlError(`Cannot assign to read-only property '${name}'`);
				if (coerce !== null) value = coerce(value);
				scriptWrite(this, name);
				if (!same(this.$custom[name], value)) {
					this.$custom[name] = value;
					this.$update();
					if (hooks.changed !== null && this.$chg !== undefined) hooks.changed(this, name);
					// BaseClass: the properties of an SDL object report their changes to its owner.
					if (this.$watch !== undefined) this.$watch(name);
					noteWrite(this, name);
				}
				// A Binding or Connections item has to publish the new value before the statement that caused it returns.
				if (this.$syncing === true) return;
				if (this.$bind !== undefined && (name === 'target' || name === 'property' || name === 'value' || name === 'when') && hooks.syncBinding !== null) {
					this.$syncing = true;
					try {
						hooks.syncBinding(this);
					} finally {
						this.$syncing = false;
					}
				} else if (this.$conn !== undefined && name === 'target' && hooks.syncConnection !== null) {
					this.$syncing = true;
					try {
						hooks.syncConnection(this);
					} finally {
						this.$syncing = false;
					}
				}
			},
		enumerable: true,
		configurable: true,
	};
	byCoerce.set(key, descriptor);
	return descriptor;
}

// The values of the declared properties of an item that has no layer for them: not made by Object.create(null), which V8 keeps as a
// dictionary (see storeFor of the engine).
function CustomStore() {}
CustomStore.prototype = Object.freeze(Object.create(null));

// A signal object is made when something first reads it: most signals of a delegate are never connected by name.
const signalDescriptors = new Map();
export function signalDescriptor(name) {
	let descriptor = signalDescriptors.get(name);
	if (descriptor !== undefined) return descriptor;
	descriptor = {
		get() {
			const signal = this.$signal(name);
			if (signal !== undefined && signal.emit !== undefined) return signal.emit;
			const emit = (...args) => this.$emit(name, args);
			// signal.connect(fn) / signal.disconnect(fn)
			emit.connect = (fn) => {
				if (typeof fn !== 'function') return;
				signal.handlers.push(fn);
				linkToOwner(this, fn, () => emit.disconnect(fn));
			};
			emit.disconnect = (fn) => {
				const at = signal.handlers.indexOf(fn);
				if (at >= 0) signal.handlers.splice(at, 1);
			};
			// kept with the signal, not as a property of the item: an item that got a property of its own after it was made is slower
			if (signal !== undefined) signal.emit = emit;
			return emit;
		},
		set(value) {
			const signal = this.$signal(name);
			if (signal !== undefined) signal.emit = value;
			else Object.defineProperty(this, name, { value, enumerable: true, configurable: true, writable: true });
		},
		enumerable: true,
		configurable: true,
	};
	signalDescriptors.set(name, descriptor);
	return descriptor;
}

let layoutEpoch = 0;
// A layout that a script's read of a size asked for (see $ensureGeometry), not the one of a frame.
let forcedLayout = false;

// A view lays out from its model, which changes without calling $update on the view: the model reaches the
// views that last arranged from it.
function watchModel(view) {
	const model = view.$model;
	if (!(model instanceof ListModel || model instanceof TreeItemModel)) return;
	if (model.$views === undefined) model.$views = new Set();
	model.$views.add(view);
}

function notifyViews(model) {
	if (model.$views === undefined) return;
	for (const view of model.$views) {
		if (view.$destroyed || view.$model !== model) model.$views.delete(view);
		else {
			view.$update();
			view.$announceCount();
		}
	}
}

// A function of a QML object connected to a signal of another object is disconnected when its object is destroyed, and when the
// object with the signal is destroyed (Qt drops the connection with either end). Both objects know the link: the owner to undo it,
// the source to let the owner forget it. Without the second, an object that stays holds the undo function of a connection to an item of
// a closed page, and the undo function holds that item.
export function linkToOwner(source, fn, undo) {
	const owner = fn.$owner;
	if (owner === undefined || owner === source) return;
	undo.$owner = owner;
	undo.$source = source;
	if (owner.$links === undefined) owner.$links = [];
	owner.$links.push(undo);
	if (source.$linksIn === undefined) source.$linksIn = new Set();
	source.$linksIn.add(undo);
}

// Script assignment replaces a binding on these Item properties (Qt). `visible` must be
// included: CustomTooltip.open sets `backgroundItem.visible = false` over
// `visible: modalDialogs.visible`; without dropping that binding the overlay MouseArea
// stays hit-testable, steals hover from the button, and the tooltip open/close flickers.
const BREAKS_BINDING = new Set(['x', 'y', 'width', 'height', 'visible', 'opacity', 'enabled']);

function defineNotifySignal(proto, name) {
	const signalName = name + 'Changed';
	if (signalName in proto) return;
	Object.defineProperty(proto, signalName, {
		get() {
			return hooks.changeSignal(this, name);
		},
		configurable: true,
	});
}

function defineProp(proto, name, get, set, trusted = false) {
	defineNotifySignal(proto, name);
	Object.defineProperty(proto, name, {
		get() {
			noteRead(this, name, trusted);
			return get.call(this);
		},
		set(value) {
			if (value instanceof BindingValue) {
				hooks.installBinding(this, [name], value.fn);
				return;
			}
			scriptWrite(this, name);
			set.call(this, value);
			noteWrite(this, name);
		},
		enumerable: true,
		configurable: true,
	});
}

function defineReadOnly(proto, name, get, message = `Cannot assign to read-only property '${name}'`, trusted = false) {
	defineNotifySignal(proto, name);
	Object.defineProperty(proto, name, {
		get() {
			noteRead(this, name, trusted);
			return get.call(this);
		},
		set() {
			throw new QmlError(message);
		},
		enumerable: true,
		configurable: true,
	});
}

// A property backed by `field`; `coerce` converts the assigned value. Only its setter changes the field.
// Moves on every change of a list of children or of a z: the order of the children by z that an item keeps is checked against it.
let zEpoch = 0;
// The number of the culling of a view: a delegate culled by it has it in $culledAt (see ListView.$renderContent).
let cullStamp = 0;

function sortByZ(children) {
	const ordered = children.map((child, index) => ({ child, index }));
	ordered.sort((l, rr) => l.child.$z - rr.child.$z || l.index - rr.index);
	return ordered.map((entry) => entry.child);
}

function defineField(proto, name, field, coerce) {
	defineProp(
		proto,
		name,
		function () {
			return this[field];
		},
		function (value) {
			const v = coerce(value);
			if (!same(this[field], v)) {
				this[field] = v;
				this.$update();
			}
		},
		true,
	);
}

// A property of a group object (anchors, border, font) owned by an item.
function defineGroupProp(proto, group, name, get, set) {
	const key = `${group}.${name}`;
	Object.defineProperty(proto, name, {
		get() {
			noteRead(this.$owner, key, true);
			return get.call(this);
		},
		set(value) {
			if (value instanceof BindingValue) {
				hooks.installBinding(this.$owner, [group, name], value.fn);
				return;
			}
			set.call(this, value);
			noteWrite(this.$owner, key);
		},
		enumerable: true,
		configurable: true,
	});
}

function defineGroupField(proto, group, name, field, coerce) {
	defineGroupProp(
		proto,
		group,
		name,
		function () {
			return this[field];
		},
		function (value) {
			const v = coerce(value);
			if (!same(this[field], v)) {
				this[field] = v;
				this.$owner.$update();
			}
		},
	);
}

const toBool = (v) => Boolean(v);
const toStr = (v) => String(v);

// The int of Item.TransformOrigin; the name is accepted too (`transformOrigin: "Center"`, as QML allows for enums).
function toTransformOrigin(value) {
	if (typeof value === 'number' && Number.isInteger(value) && value >= 0 && value < ORIGIN_FRACTIONS.length) return value;
	if (typeof value === 'string' && Object.prototype.hasOwnProperty.call(TRANSFORM_ORIGIN, value)) return TRANSFORM_ORIGIN[value];
	throw new QmlError(
		'transformOrigin must be one of Item.TopLeft, Item.Top, Item.TopRight, Item.Left, Item.Center, Item.Right, Item.BottomLeft, Item.Bottom, Item.BottomRight',
	);
}

// Pixels per wheel notch: what Qt scrolls a view for one notch of a mouse wheel (3 lines of 24 pixels). The page reports a pixel
// wheel delta as delta / 100 notches, so a mouse notch (100 pixels) scrolls as Qt does.
const WHEEL_NOTCH_PX = 72;

// Scrolls one axis of a view by the wheel and tells whether the view took the event. Qt hands the event on, whole, to the item
// below when the view could not move the whole step (it cannot scroll this way, or the end of its range is nearer than the step);
// a step that ends exactly at the end is the view's. `notches` > 0 scrolls towards the start.
function wheelAxis(view, property, current, max, notches) {
	if (notches === 0 || max <= 0) return false;
	const wanted = current - notches * WHEEL_NOTCH_PX;
	const target = clamp(wanted, 0, max);
	if (target !== current) view[property] = target;
	return target === wanted;
}

// ----- Anchors -----

export class AnchorLine {
	constructor(item, edge) {
		this.item = item;
		this.edge = edge; // 0 left, 1 right, 2 top, 3 bottom, 4 horizontal center, 5 vertical center
	}
}

const sameLine = (a, b) => (a === null && b === null) || (a !== null && b !== null && a.item === b.item && a.edge === b.edge);

function toAnchorLine(value) {
	if (value === undefined || value === null) return null;
	if (value instanceof AnchorLine) return value;
	throw new QmlError('An anchor must be set to an item edge such as parent.left');
}

function toItem(value) {
	if (value === undefined || value === null) return null;
	if (value instanceof Item) return value;
	throw new QmlError('An item is expected');
}

class Anchors {
	constructor(owner) {
		this.$owner = owner;
		this.$left = null;
		this.$right = null;
		this.$top = null;
		this.$bottom = null;
		this.$hcenter = null;
		this.$vcenter = null;
		this.$fill = null;
		this.$centerIn = null;
		this.$lm = 0;
		this.$rm = 0;
		this.$tm = 0;
		this.$bm = 0;
		this.$hco = 0;
		this.$vco = 0;
	}

	get $affectsX() {
		return this.$fill !== null || this.$centerIn !== null || this.$left !== null || this.$right !== null || this.$hcenter !== null;
	}

	get $affectsY() {
		return this.$fill !== null || this.$centerIn !== null || this.$top !== null || this.$bottom !== null || this.$vcenter !== null;
	}

	get $affectsWidth() {
		return this.$fill !== null || (this.$left !== null && this.$right !== null);
	}

	get $affectsHeight() {
		return this.$fill !== null || (this.$top !== null && this.$bottom !== null);
	}

	get $active() {
		return this.$affectsX || this.$affectsY;
	}
}

function defineAnchorLine(name, field) {
	defineGroupProp(
		Anchors.prototype,
		'anchors',
		name,
		function () {
			return this[field];
		},
		function (value) {
			const line = toAnchorLine(value);
			if (!sameLine(this[field], line)) {
				this[field] = line;
				this.$owner.$update();
			}
		},
	);
}

defineAnchorLine('left', '$left');
defineAnchorLine('right', '$right');
defineAnchorLine('top', '$top');
defineAnchorLine('bottom', '$bottom');
defineAnchorLine('horizontalCenter', '$hcenter');
defineAnchorLine('verticalCenter', '$vcenter');
defineGroupField(Anchors.prototype, 'anchors', 'fill', '$fill', toItem);
defineGroupField(Anchors.prototype, 'anchors', 'centerIn', '$centerIn', toItem);
defineGroupField(Anchors.prototype, 'anchors', 'leftMargin', '$lm', toFloat);
defineGroupField(Anchors.prototype, 'anchors', 'rightMargin', '$rm', toFloat);
defineGroupField(Anchors.prototype, 'anchors', 'topMargin', '$tm', toFloat);
defineGroupField(Anchors.prototype, 'anchors', 'bottomMargin', '$bm', toFloat);
defineGroupField(Anchors.prototype, 'anchors', 'horizontalCenterOffset', '$hco', toFloat);
defineGroupField(Anchors.prototype, 'anchors', 'verticalCenterOffset', '$vco', toFloat);
defineGroupProp(
	Anchors.prototype,
	'anchors',
	'margins',
	function () {
		return this.$lm;
	},
	function (value) {
		const v = toFloat(value);
		if (this.$lm !== v || this.$rm !== v || this.$tm !== v || this.$bm !== v) {
			this.$lm = this.$rm = this.$tm = this.$bm = v;
			this.$owner.$update();
			// The four margins share this write; readers of each one are subscribed under their own name.
			noteWrite(this.$owner, 'anchors.leftMargin');
			noteWrite(this.$owner, 'anchors.rightMargin');
			noteWrite(this.$owner, 'anchors.topMargin');
			noteWrite(this.$owner, 'anchors.bottomMargin');
		}
	},
);

// ----- Item -----

const OBJECT_NAMES_UNSCOPABLE = [
	'constructor', 'hasOwnProperty', 'isPrototypeOf', 'propertyIsEnumerable', 'toLocaleString', 'toString', 'valueOf',
	'__defineGetter__', '__defineSetter__', '__lookupGetter__', '__lookupSetter__', '__proto__',
];

export const COMPONENT_ENUM_VALUE = Object.freeze({ Null: 0, Ready: 1, Loading: 2, Error: 3, PreferSynchronous: 0, Asynchronous: 1 });

export class Item {
	constructor() {
		this.$typeName = 'Item';
		this.$parent = null;
		this.$children = [];
		this.$x = 0;
		this.$y = 0;
		this.$w = 0;
		this.$h = 0;
		this.$fromLayout = false; // its size was written by a layout, so a read has to wait for it
		this.$z = 0;
		this.$zEpoch = -1; // the order of the children by z, and when it was made (see $hasZOrder)
		this.$zOf = null;
		this.$zSorted = null;
		this.$culledAt = 0;
		this.$opacity = 1;
		this.$rotation = 0;
		this.$scale = 1;
		this.$origin = TRANSFORM_ORIGIN.Center;
		this.$visible = true;
		this.$clip = false;
		this.$focus = false;
		this.$isFocusScope = false;
		this.$scopeFocus = null;
		this.$enabled = true;
		this.$objectName = '';
		this.$tabFocus = false;
		this.$iw = NaN; // implicitWidth / implicitHeight assigned by a script; NaN: the natural size of the type
		this.$ih = NaN;
		this.$anchors = null;
		this.$ax = 0;
		this.$ay = 0;
		this.$aw = 0;
		this.$ah = 0;
		this.$gx = NaN; // the geometry the readers of x, y, width and height were last told about
		this.$gy = NaN;
		this.$gw = NaN;
		this.$gh = NaN;
		this.$state = 0; // 0 pending, 1 resolving x, 4 x resolved, 3 resolving y, 2 resolved (see $resolve)
		this.$updateRequested = true;
		this.$layoutNeeded = true;
		this.$cleanEpoch = -1;
		// Incremental layout: $pass asks for a pass over the children, $dirtyKids lists the children (queued) that have a
		// pending pass somewhere below them, $lw..$lsy are the geometry the children were last laid out for.
		this.$pass = true;
		this.$dirtyKids = null;
		this.$queued = false;
		this.$lw = NaN;
		this.$lh = NaN;
		this.$lsx = NaN;
		this.$nonVisual = false;
		this.$open = false; // lenient mode: unknown properties become plain custom properties

		// Set by the engine.
		this.$id = '';
		this.$scope = null;
		this.$directory = '';
		this.$sigs = null;
		this.$bindings = null;
		this.$bindingByKey = null; // the bindings by key, for an item that has many (see Engine.bindingOf)
		this.$unrun = false; // some binding of the item has not run yet: a read of a property may have to run it first
		this.$ownerIndex = -1;
		this.$constructing = false;
		this.$custom = null;
		this.$functions = null;
		this.$pendingAliasWrites = null;
		this.$completed = null;
		this.$chgSigs = null; // the `nameChanged` signals of declared properties that were asked for (Engine.makeChangeSignal)
		this.$fns = null; // the functions of QML that the item was asked for (see methodDescriptor of the engine)
		this.$scopes = null; // the scopes of the levels of the chain of definitions, when there are several
	}

	// ----- tree -----

	$adopt(child) {
		child.$parent = this;
		markReparented(child);
		if (this.$children.indexOf(child) < 0) this.$children.push(child);
		zEpoch++;
		this.$update();
	}

	$clearChildren() {
		for (const child of this.$children) child.$destroy();
		this.$children = [];
		this.$update();
	}

	$removeChild(child) {
		// A list is mostly emptied from its end or from its start: those two places are looked at before the whole array is
		const children = this.$children;
		const last = children.length - 1;
		const index = children[last] === child ? last : children[0] === child ? 0 : children.indexOf(child);
		if (index >= 0) {
			if (index === last) children.pop();
			else children.splice(index, 1);
			zEpoch++;
			child.$destroy();
			this.$update();
		}
	}

	// destroy() of many children: one by one each of them is searched for and moves the rest of the array
	$destroyChildren(dead) {
		if (hooks.release !== null) for (const child of dead) hooks.release(child);
		this.$children = this.$children.filter((child) => !dead.has(child));
		zEpoch++;
		for (const child of dead) child.$destroy();
		this.$update();
	}

	// QML `item.destroy()`: releases the item's bindings and handlers and removes it from its parent.
	destroy() {
		if (this.$destroyed) return;
		if (hooks.release !== null) hooks.release(this);
		if (this.$parent !== null) this.$parent.$removeChild(this);
		else this.$destroy();
	}

	$destroy() {
		for (const child of this.$children) child.$destroy();
		if (this.$owned !== undefined) for (const owned of this.$owned) owned.$destroy();
		this.$destroyed = true;
		if (destroyObserver !== null) destroyObserver(this);
		severLater(this);
	}

	// What is left of a destroyed item holds nothing of the tree around it. In Qt a reference to a deleted object reads as null and the
	// object is freed; here a script variable (a `property var` or `property Item` of an item that stays) can keep the husk alive, and
	// through its parent, its scope and its properties the whole page it was in. It runs after the script that called destroy() has
	// returned (QObject::deleteLater), so that script can still read the item.
	$sever() {
		const parent = this.$parent;
		if (parent !== null) {
			if (this.$queued && parent.$dirtyKids !== null) {
				const index = parent.$dirtyKids.indexOf(this);
				if (index >= 0) parent.$dirtyKids.splice(index, 1);
			}
			this.$parent = null;
		}
		this.$children = [];
		this.$zOf = null;
		this.$zSorted = null;
		this.$dirtyKids = null;
		this.$scope = null;
		this.$scopes = null;
		this.$chgSigs = null;
		this.$anchors = null;
		if (this.$tFns !== undefined) for (const name of this.$tFns) this[name] = undefined;
		if (this.$fnNames !== undefined) for (const name of this.$fnNames) this[name] = undefined; // the functions of the item hold its scope; a script that still has the item tests `item.fn !== undefined` (CustomTooltip.hide), and null would pass that test and then fail to be called
		if (this.$sigs !== null) for (const signal of this.$sigs.values()) signal.handlers = [];
		this.$owned = undefined;
		if (this.$defScope !== undefined) this.$defScope = null; // a Component: the scope it was written in
		if (this.$custom !== null) for (const name in this.$custom) this.$custom[name] = null;
	}

	// Requests a new layout and repaint. This item needs a pass over its children, and so does its parent (it has to
	// place this item again); a Stack or Loader parent may itself change size, so its parent is asked too. The chain up
	// to the root is queued, so the next layout finds this item without walking the whole tree.
	$update() {
		layoutEpoch++;
		this.$pass = true;
		let item = this;
		let placeAgain = true;
		while (item.$parent !== null) {
			const parent = item.$parent;
			if (placeAgain) {
				parent.$pass = true;
				placeAgain = parent.$contentSized;
			}
			if (!item.$queued) {
				item.$queued = true;
				if (parent.$dirtyKids === null) parent.$dirtyKids = [item];
				else parent.$dirtyKids.push(item);
			}
			item = parent;
		}
		item.$layoutNeeded = true;
		if (hooks.quiet > 0 && this.visible === false) {
			hooks.quietDirty = true;
			return;
		}
		item.$updateRequested = true;
	}

	// A script that changes geometry and then reads it must see the new anchors. One layout at a time.
	$ensureGeometry() {
		if (layingOut || this.$cleanEpoch === layoutEpoch) return;
		// The layout of an item, of its children and of the items above it place this item; work queued anywhere else (a cell of
		// another row that was just made) does not move it. `$pass` is set on the parent of every item that changed, and up through
		// the items that take their size from their children (see $update).
		let stale = this.$pass;
		let root = this;
		while (root.$parent !== null) {
			// Rebinding a pooled ListView delegate must not nest a full layout mid-$arrange
			// (that duplicated children and stacked rows on scroll).
			if (root.$arranging === true) return;
			root = root.$parent;
			if (root.$pass) stale = true;
		}
		if (root.$arranging === true) return;
		if (root.$constructing || unlaidReads > 0) return;
		if (!root.$layoutNeeded) {
			this.$cleanEpoch = layoutEpoch;
			return;
		}
		if (!stale) return;
		// A read in a script must not swallow the frame that still has to evaluate the bindings.
		if (frameLoop) root.$updateRequested = false;
		const epoch = layoutEpoch;
		const outer = forcedLayout;
		forcedLayout = true;
		try {
			root.$layout();
		} finally {
			forcedLayout = outer;
		}
		if (layoutEpoch === epoch) this.$cleanEpoch = epoch;
	}

	// A loaded item grew: the Loader follows on the axes it does not size itself, and the item's own handler runs after that.
	$notifyLoaderSize(name) {
		const parent = this.$parent;
		if (parent === null || parent.$typeName !== 'Loader' || parent.$sizing === true) return;
		parent.$adoptItemSize();
		if (hooks.changed !== null) hooks.changed(this, name);
	}

	$takeUpdateRequest() {
		const requested = this.$updateRequested;
		this.$updateRequested = false;
		return requested;
	}

	// ----- signals -----

	// `onPrototype`: the accessor of the signal is already on the prototype of the item (Engine.layer)
	$declareSignal(name, params, onPrototype = false) {
		if (this.$sigs === null) this.$sigs = new Map();
		let signal = this.$sigs.get(name);
		if (signal === undefined) {
			signal = { params, handlers: [], emit: undefined };
			this.$sigs.set(name, signal);
		} else {
			signal.params = params;
		}
		if (onPrototype && !Object.prototype.hasOwnProperty.call(this, name)) return signal;
		// A property of the same name (MouseArea.pressed) stays a property.
		if (!(name in this) || (name.endsWith('Changed') && !Object.prototype.hasOwnProperty.call(this, name))) {
			Object.defineProperty(this, name, signalDescriptor(name));
		}
		return signal;
	}

	// The signal of that name; the two that every item has are made when something first asks for them, most items never are asked
	$signal(name) {
		const signals = this.$sigs;
		const found = signals === null ? undefined : signals.get(name);
		if (found !== undefined || (name !== 'focusChanged' && name !== 'activeFocusChanged')) return found;
		return this.$declareSignal(name, [], true);
	}

	$connect(name, handler) {
		const signal = this.$signal(name);
		if (signal === undefined) return false;
		signal.handlers.push(handler);
		return true;
	}

	$emit(name, args = []) {
		const signal = this.$signal(name);
		if (signal === undefined || signal.handlers.length === 0 || this.$blocked) return;
		if (hooks.defer !== null && hooks.defer(this, name, args)) return;
		// A handler is a script even when the signal comes out of a value the engine is writing: what it assigns
		// replaces bindings (a cell resized by `widthRecalc` must not be reset by its own old binding).
		const engineWrite = hooks.engineWrite;
		hooks.engineWrite = 0;
		try {
			const handlers = signal.handlers;
			if (handlers.length === 1) {
				const handler = handlers[0];
				if (handler.$run !== undefined) handler.$run(args);
				else handler(...args);
			} else {
				for (const handler of handlers.slice()) {
					if (handler.$run !== undefined) handler.$run(args);
					else handler(...args);
				}
			}
		} finally {
			hooks.engineWrite = engineWrite;
		}
	}

	// QObject::blockSignals: returns the previous state.
	blockSignals(block) {
		const previous = this.$blocked === true;
		this.$blocked = Boolean(block);
		return previous;
	}

	signalsBlocked() {
		return this.$blocked === true;
	}

	// ----- custom properties -----

	$defineCustom(name, initial, coerce = null, readonly = false) {
		const store = this.$custom === null ? (this.$custom = new CustomStore()) : this.$custom;
		store[name] = initial;
		Object.defineProperty(this, name, customDescriptor(name, coerce, readonly));
	}

	// ----- geometry -----

	get anchors() {
		return this.$anchors !== null ? this.$anchors : (this.$anchors = new Anchors(this));
	}

	// Attached `Layout.*` (preferred size, fill, alignment). Created on first use.
	get Layout() {
		return this.$lay !== undefined ? this.$lay : (this.$lay = new LayoutAttached(this));
	}

	get $implicitWidth() {
		return 0;
	}

	get $implicitHeight() {
		return 0;
	}

	// The implicit size in use: the assigned one, else the natural one.
	get $effW() {
		return this.$iw === this.$iw ? this.$iw : this.$implicitWidth;
	}

	get $effH() {
		return this.$ih === this.$ih ? this.$ih : this.$implicitHeight;
	}

	// Geometry of the root of a layout pass: the position and size properties.
	$layout() {
		if (layingOut) return;
		layingOut = true;
		this.$layoutNeeded = false;
		try {
			this.$ax = this.$x;
			this.$ay = this.$y;
			this.$aw = this.$w;
			this.$ah = this.$h;
			this.$state = 2;
			this.$commitGeometry();
			this.$visit();
		} finally {
			layingOut = false;
		}
	}

	// The bindings that read x, y, width or height of this item run again when the laid-out value differs from the one
	// they were last told. The shadow fields are always updated, or a later reader would miss a change back.
	$commitGeometry() {
		if (!Object.is(this.$ax, this.$gx)) {
			this.$gx = this.$ax;
			markReaders(this, 'x');
			noteGeometry(this);
		}
		if (!Object.is(this.$ay, this.$gy)) {
			this.$gy = this.$ay;
			markReaders(this, 'y');
			noteGeometry(this);
		}
		if (!Object.is(this.$aw, this.$gw)) {
			this.$gw = this.$aw;
			markReaders(this, 'width');
			noteGeometry(this);
		}
		if (!Object.is(this.$ah, this.$gh)) {
			this.$gh = this.$ah;
			markReaders(this, 'height');
			noteGeometry(this);
		}
	}

	// Brings the geometry below this (resolved) item up to date. A part that did not change, keeps its size and
	// position and has nothing queued below it is skipped.
	$visit() {
		if (this.$destroyed) return;
		if (this.$pass || this.$aw !== this.$lw || this.$ah !== this.$lh || this.$lsx !== this.$lsx) {
			this.$layoutChildren();
			return;
		}
		const kids = this.$dirtyKids;
		if (kids === null || kids.length === 0) return;
		// Kids queued while these are visited wait for the next layout.
		const count = kids.length;
		for (let i = 0; i < count; i++) {
			const kid = kids[i];
			kid.$queued = false;
			kid.$visit();
		}
		kids.splice(0, count);
	}

	// The position of the item in the scene: worked out from the laid-out positions of the item and of the items above it when it is
	// asked for (hit testing passes it down instead). An item that only moved (a row that is scrolled) costs nothing in the layout.
	get $sx() {
		let x = this.$ax;
		for (let item = this.$parent; item !== null; item = item.$parent) x += item.$ax - item.$ox;
		return x;
	}

	get $sy() {
		let y = this.$ay;
		for (let item = this.$parent; item !== null; item = item.$parent) y += item.$ay - item.$oy;
		return y;
	}

	$layoutChildren() {
		this.$pass = false;
		this.$lw = this.$aw;
		this.$lh = this.$ah;
		this.$lsx = 0; // laid out once
		const kids = this.$dirtyKids;
		if (kids !== null && kids.length > 0) {
			for (let i = 0; i < kids.length; i++) kids[i].$queued = false;
			kids.length = 0;
		}
		// What the parent resolved this item with; if the children change it, the parent has to resolve it again.
		const sized = this.$contentSized;
		const w0 = sized ? this.$effW : 0;
		const h0 = sized ? this.$effH : 0;
		const children = this.$children;
		for (let i = 0; i < children.length; i++) children[i].$state = 0;
		for (let i = 0; i < children.length; i++) children[i].$resolve();
		this.$arrange();
		const list = this.$children;
		for (let i = 0; i < list.length; i++) {
			const child = list[i];
			child.$commitGeometry();
			child.$visit();
		}
		if (sized && (this.$effW !== w0 || this.$effH !== h0)) this.$update();
	}

	// Scroll offset of the children (Flickable).
	get $ox() {
		return 0;
	}

	get $oy() {
		return 0;
	}

	$arrange() {}

	// Applies anchors to the position and size of this item, in the coordinates of its parent. As in Qt the two axes are resolved
	// apart: an anchor line across reads only that axis of its target, so a sibling that anchors this item's y to its own and its own x
	// to this item (a battery beside an icon) is not a loop. $state: 0 pending, 1 resolving x, 4 x resolved, 3 resolving y, 2 resolved.
	$resolve() {
		if (this.$state === 0) this.$resolveH();
		if (this.$state !== 4) return;
		this.$state = 3;

		const an = this.$anchors;
		// `height: 0` (and `width: 0`) that a script or a binding wrote is a size of 0 (a hidden header that is `visible ? implicitHeight : 0`), not "no size".
		// The height of a text that wraps is the height at the width just resolved.
		let h = this.$h > 0 ? this.$h : this.$h === 0 && this.$hSet === true ? 0 : this.$effH;
		let y = this.$y;

		if (an !== null && an.$active) {
			let vs = NaN;
			let ve = NaN;
			let vc = NaN;
			if (an.$fill !== null) {
				vs = this.$lineValue(an.$fill, 2);
				ve = this.$lineValue(an.$fill, 3);
			} else {
				if (an.$top !== null) vs = this.$lineValue(an.$top.item, an.$top.edge);
				if (an.$bottom !== null) ve = this.$lineValue(an.$bottom.item, an.$bottom.edge);
			}
			if (an.$centerIn !== null) vc = this.$lineValue(an.$centerIn, 5);
			else if (an.$vcenter !== null) vc = this.$lineValue(an.$vcenter.item, an.$vcenter.edge);

			if (vs === vs && ve === ve) {
				y = vs + an.$tm;
				h = Math.max(0, ve - an.$bm - y);
			} else if (vs === vs) {
				y = vs + an.$tm;
			} else if (ve === ve) {
				y = ve - an.$bm - h;
			} else if (vc === vc) {
				y = vc - h / 2 + an.$vco;
			}
		}

		this.$ay = y;
		this.$ah = h;
		this.$state = 2;
	}

	// The x and the width of this item (see $resolve).
	$resolveH() {
		if (this.$state !== 0) return;
		this.$state = 1;

		const an = this.$anchors;
		let w = this.$w > 0 ? this.$w : this.$w === 0 && this.$wSet === true ? 0 : this.$effW;
		let x = this.$x;

		if (an !== null && an.$active) {
			let hs = NaN;
			let he = NaN;
			let hc = NaN;
			if (an.$fill !== null) {
				hs = this.$lineValue(an.$fill, 0);
				he = this.$lineValue(an.$fill, 1);
			} else {
				if (an.$left !== null) hs = this.$lineValue(an.$left.item, an.$left.edge);
				if (an.$right !== null) he = this.$lineValue(an.$right.item, an.$right.edge);
			}
			if (an.$centerIn !== null) hc = this.$lineValue(an.$centerIn, 4);
			else if (an.$hcenter !== null) hc = this.$lineValue(an.$hcenter.item, an.$hcenter.edge);

			if (hs === hs && he === he) {
				x = hs + an.$lm;
				w = Math.max(0, he - an.$rm - x);
			} else if (hs === hs) {
				x = hs + an.$lm;
			} else if (he === he) {
				x = he - an.$rm - w;
			} else if (hc === hc) {
				x = hc - w / 2 + an.$hco;
			}
		}

		this.$ax = x;
		this.$aw = w;
		this.$state = 4;
	}

	// An anchor line of the parent or of a sibling in the coordinates of the parent; NaN if invalid.
	$lineValue(target, edge) {
		const parent = this.$parent;
		if (target instanceof ViewContent && target.$view === parent) target = parent;
		if (target === null || parent === null) return NaN;
		let tx = 0;
		let ty = 0;
		let tw = 0;
		let th = 0;
		if (target === parent) {
			tw = target.$aw;
			th = target.$ah;
		} else if (target.$parent === parent && target !== this) {
			if (edge === 0 || edge === 1 || edge === 4) target.$resolveH();
			else target.$resolve();
			tx = target.$ax;
			ty = target.$ay;
			tw = target.$aw;
			th = target.$ah;
		} else {
			return NaN;
		}
		switch (edge) {
			case 0: return tx;
			case 1: return tx + tw;
			case 2: return ty;
			case 3: return ty + th;
			case 4: return tx + tw / 2;
			default: return ty + th / 2;
		}
	}

	// ----- drawing -----

	$render(r, parentOpacity) {
		if (!this.$visible) return;
		const opacity = parentOpacity * this.$opacity;
		const a = r.ma, b = r.mb, c = r.mc, d = r.md, e = r.me, f = r.mf;
		r.translate(this.$ax, this.$ay);
		if (this.$rotation !== 0 || this.$scale !== 1) {
			if (this.$scale !== 0) {
				const fraction = ORIGIN_FRACTIONS[this.$origin];
				const radians = (this.$rotation * Math.PI) / 180;
				r.rotateScaleAround(fraction[0] * this.$aw, fraction[1] * this.$ah, Math.cos(radians), Math.sin(radians), this.$scale);
				this.$renderContent(r, opacity);
			}
		} else {
			this.$renderContent(r, opacity);
		}
		r.setMatrix(a, b, c, d, e, f);
	}

	$renderContent(r, opacity) {
		this.$paint(r, opacity);

		let clipToken = null;
		if (this.$clip) {
			clipToken = r.beginClip(this.$aw, this.$ah);
			if (clipToken === null) return; // nothing of the subtree can be visible
		}

		const children = this.$childrenByZ();
		for (let i = 0; i < children.length; i++) children[i].$render(r, opacity);
		this.$paintOverlay(r, opacity);

		if (clipToken !== null) r.endClip(clipToken);
	}

	$paint(r, opacity) {}

	$paintOverlay(r, opacity) {}

	// Sorting is only needed when some child has a non-default z. The answer and the order are kept until a child or a z changes
	// anywhere (zEpoch) or the list of children is another one.
	$hasZOrder() {
		const children = this.$children;
		if (this.$zEpoch === zEpoch && this.$zOf === children) return this.$zSorted !== null;
		let found = false;
		for (let i = 0; i < children.length; i++) {
			if (children[i].$z !== 0) {
				found = true;
				break;
			}
		}
		this.$zEpoch = zEpoch;
		this.$zOf = children;
		this.$zSorted = found ? sortByZ(children) : null;
		return found;
	}

	$childrenByZ() {
		return this.$hasZOrder() ? this.$zSorted : this.$children;
	}

	// ----- input -----

	// The topmost visible item that accepts mouse (or wheel) input at a scene position. `button` is the pressed one
	// (0 left, 2 right); -1 is a pointer that only moves.
	// `sx`, `sy`: the position of the item in the scene, when the caller knows it.
	$itemAt(px, py, wheel = false, button = -1, sx = this.$sx, sy = this.$sy) {
		if (!this.$visible) return null;

		if (this.$rotation !== 0 || this.$scale !== 1) {
			if (this.$scale === 0) return null;
			const fraction = ORIGIN_FRACTIONS[this.$origin];
			const ox = sx + fraction[0] * this.$aw;
			const oy = sy + fraction[1] * this.$ah;
			const radians = (this.$rotation * Math.PI) / 180;
			const cos = Math.cos(radians);
			const sin = Math.sin(radians);
			const dx = px - ox;
			const dy = py - oy;
			px = ox + (dx * cos + dy * sin) / this.$scale;
			py = oy + (-dx * sin + dy * cos) / this.$scale;
		}

		const inside = px >= sx && py >= sy && px < sx + this.$aw && py < sy + this.$ah;
		if (this.$clip && !inside) return null;

		const children = this.$childrenByZ();
		const cx = sx - this.$ox;
		const cy = sy - this.$oy;
		for (let i = children.length - 1; i >= 0; i--) {
			const child = children[i];
			const hit = child.$itemAt(px, py, wheel, button, cx + child.$ax, cy + child.$ay);
			if (hit !== null) return hit;
		}
		return (wheel ? this.$acceptsWheel : this.$acceptsButton(button)) && inside ? this : null;
	}

	get $acceptsMouse() {
		return false;
	}

	$acceptsButton(button) {
		return button <= 0 && this.$acceptsMouse;
	}

	get $acceptsWheel() {
		return false;
	}

	$mouseWheel(notches) {}

	forceActiveFocus() {
		const gen = ++forceGen;
		setItemFocus(this, true, gen);
		// Qt: ListView is a FocusScope and may set `focus: true` on the current row without
		// giving that row activeFocus until the view itself is in the active chain. A later
		// forceActiveFocus on that row (e.g. control chrome rebuild) must not climb out of the
		// still-inactive view — that would activate the row when the dialog/popup takes focus.
		const list = enclosingListView(this);
		const scopedListCurrent =
			userGesture === 0 &&
			list !== null && list.$scopeFocus === this && !list.$focus && (activeLeaf === null || !focusHostOwnsList(list, activeLeaf));
		if (!scopedListCurrent) {
			let parent = this.$parent;
			while (parent !== null) {
				if (parent.$isFocusScope && nearestScope(parent) !== null) setItemFocus(parent, true, gen);
				parent = parent.$parent;
			}
		}
		// A handler may already have moved the focus to another item.
		if (!sceneActive || !this.$focus) return;
		if (scopedListCurrent) return;
		activeLeaf = focusLeaf(this);
		refreshActive();
	}

	// Tab order: enabled, effectively visible items that take the focus by Tab (activeFocusOnTab, or a `focusPolicy` with
	// Qt.TabFocus), depth-first, wrapping.
	nextItemInFocusChain(forward = true) {
		let root = this;
		while (root.$parent !== null) root = root.$parent;
		const order = [];
		const walk = (item) => {
			order.push(item);
			for (const child of item.$children) walk(child);
		};
		walk(root);
		const chain = order.filter((item) => takesTabFocus(item) && item.visible && itemEnabled(item));
		if (chain.length === 0) return null;
		const at = order.indexOf(this);
		if (forward !== false) {
			for (let i = at + 1; i < order.length; i++) if (chain.includes(order[i])) return order[i];
			return chain[0];
		}
		for (let i = at - 1; i >= 0; i--) if (chain.includes(order[i])) return order[i];
		return chain[chain.length - 1];
	}

	// The JQML runtime hook of a finished item: nothing to do here.
	$complete() {}

	// As in Qt an object has its properties, methods and signals as its own, though the engine keeps them on the prototype of its
	// type: a Loader sets those of its item after `item.hasOwnProperty(name)`. The fields of the engine ($...) are not among them.
	hasOwnProperty(name) {
		if (typeof name !== 'string') return Object.prototype.hasOwnProperty.call(this, name);
		if (name.charCodeAt(0) === 36 || OBJECT_NAMES_UNSCOPABLE.includes(name)) return false;
		return name in this;
	}

	mapToItem(item, x, y) {
		readUntracked('mapToItem()');
		const target = item || null;
		this.$ensureGeometry();
		if (target !== null) target.$ensureGeometry();
		let ox = 0;
		let oy = 0;
		if (target !== null) {
			ox = target.$sx;
			oy = target.$sy;
		} else {
			// Qt: null maps into the root QML / window content item, not chrome above it.
			const origin = hooks.mapOrigin !== null ? hooks.mapOrigin() : null;
			if (origin !== null && origin !== undefined) {
				ox = origin.$sx;
				oy = origin.$sy;
			}
		}
		return { x: this.$sx + x - ox, y: this.$sy + y - oy };
	}

	mapFromItem(item, x, y) {
		readUntracked('mapFromItem()');
		const source = item || null;
		this.$ensureGeometry();
		if (source !== null) source.$ensureGeometry();
		let ox = 0;
		let oy = 0;
		if (source !== null) {
			ox = source.$sx;
			oy = source.$sy;
		} else {
			const origin = hooks.mapOrigin !== null ? hooks.mapOrigin() : null;
			if (origin !== null && origin !== undefined) {
				ox = origin.$sx;
				oy = origin.$sy;
			}
		}
		return { x: ox + x - this.$sx, y: oy + y - this.$sy };
	}

	mapToGlobal(x, y) {
		readUntracked('mapToGlobal()');
		this.$ensureGeometry();
		return { x: this.$sx + x, y: this.$sy + y };
	}

	$mousePressAt(sceneX, sceneY) {}

	$mouseMoveAt(sceneX, sceneY) {}

	$hoverChanged(hovered) {}

	$pressChanged(pressed) {}

	$mouseClicked() {}

	// The enabled handlers of a kind (WheelHandler, DragHandler) among the children.
	$handlers(kind) {
		const found = [];
		for (const child of this.$children) {
			if (child instanceof kind && child.$enabled) found.push(child);
		}
		return found;
	}

	// The items under a scene position that have an enabled handler of the kind, deepest first.
	$handlerItems(px, py, kind, found, sx = this.$sx, sy = this.$sy) {
		if (!this.$visible) return;
		if (this.$rotation !== 0 || this.$scale !== 1) {
			if (this.$scale === 0) return;
			const fraction = ORIGIN_FRACTIONS[this.$origin];
			const ox = sx + fraction[0] * this.$aw;
			const oy = sy + fraction[1] * this.$ah;
			const radians = (this.$rotation * Math.PI) / 180;
			const cos = Math.cos(radians);
			const sin = Math.sin(radians);
			const dx = px - ox;
			const dy = py - oy;
			px = ox + (dx * cos + dy * sin) / this.$scale;
			py = oy + (-dx * sin + dy * cos) / this.$scale;
		}
		const inside = px >= sx && py >= sy && px < sx + this.$aw && py < sy + this.$ah;
		if (this.$clip && !inside) return;
		const children = this.$childrenByZ();
		const cx = sx - this.$ox;
		const cy = sy - this.$oy;
		for (let i = children.length - 1; i >= 0; i--) {
			const child = children[i];
			child.$handlerItems(px, py, kind, found, cx + child.$ax, cy + child.$ay);
		}
		if (inside && this.$handlers(kind).length > 0) found.push(this);
	}
}

// Types whose own size follows their children: a change below them changes how their parent places them.
Item.prototype.$contentSized = false;

// The type name of an item where it is used, when it is a component (see Engine.createItem); the tests look items up by it.
Item.prototype.$qmlType = '';

// The signals of every item: their accessors are on the prototype, the signal itself is made by $signal()
Object.defineProperty(Item.prototype, 'focusChanged', signalDescriptor('focusChanged'));
Object.defineProperty(Item.prototype, 'activeFocusChanged', signalDescriptor('activeFocusChanged'));
Object.defineProperty(Item.prototype, Symbol.unscopables, {
	value: Object.fromEntries(OBJECT_NAMES_UNSCOPABLE.map((name) => [name, true])),
});

Object.defineProperty(Item.prototype, 'Component', {
	get() {
		if (this.$component === undefined) {
			this.$component = new QtObject();
			Object.assign(this.$component, COMPONENT_ENUM_VALUE);
			this.$component.$declareSignal('destruction', []);
		}
		return this.$component;
	},
	configurable: true,
});

defineProp(
	Item.prototype,
	'x',
	function () {
		this.$ensureGeometry();
		return this.$anchors !== null && this.$anchors.$affectsX ? this.$ax : this.$x;
	},
	function (v) {
		v = toFloat(v);
		if (this.$x !== v) {
			this.$x = v;
			this.$update();
			notifyGeometry(this, 'x');
		}
	},
	true,
);
defineProp(
	Item.prototype,
	'y',
	function () {
		this.$ensureGeometry();
		return this.$anchors !== null && this.$anchors.$affectsY ? this.$ay : this.$y;
	},
	function (v) {
		v = toFloat(v);
		if (this.$y !== v) {
			this.$y = v;
			this.$update();
			notifyGeometry(this, 'y');
		}
	},
	true,
);
defineProp(
	Item.prototype,
	'width',
	function () {
		// A `width` that is a binding is worked out when another binding reads it (`Math.max(a.width, b.width)` of items made
		// after the reader): its first value is not 0 for them.
		if (this.$unrun && !this.$constructing && hooks.initializeProperty !== null) hooks.initializeProperty(this, 'width');
		// A size that was written and that no anchors or layout give is what it is, whatever the layout will do
		if (this.$w > 0 && this.$wSet === true && (this.$anchors === null || !this.$anchors.$affectsWidth) && this.$fromLayout !== true) return this.$w;
		this.$ensureGeometry();
		// `$w === 0` means unset (use the laid-out `$aw`). An explicit negative width must be
		// readable as-is: ButtonDecorator cancels contentSpacing with `width: -Style.marginM`.
		if (this.$anchors !== null && this.$anchors.$affectsWidth) return this.$aw;
		if (this.$w < 0) return this.$w;
		if (this.$w === 0 && this.$wSet === true) return 0;
		return this.$w <= 0 ? this.$aw : this.$w;
	},
	function (v) {
		v = toFloat(v);
		this.$wSet = true;
		if (this.$w !== v) {
			this.$w = v;
			this.$update();
			this.$notifyLoaderSize('width');
			notifyGeometry(this, 'width');
		}
	},
	true,
);
defineProp(
	Item.prototype,
	'height',
	function () {
		if (this.$unrun && !this.$constructing && hooks.initializeProperty !== null) hooks.initializeProperty(this, 'height');
		if (this.$h > 0 && this.$hSet === true && (this.$anchors === null || !this.$anchors.$affectsHeight) && this.$fromLayout !== true) return this.$h;
		this.$ensureGeometry();
		if (this.$anchors !== null && this.$anchors.$affectsHeight) return this.$ah;
		if (this.$h < 0) return this.$h;
		if (this.$h === 0 && this.$hSet === true) return 0;
		return this.$h <= 0 ? this.$ah : this.$h;
	},
	function (v) {
		v = toFloat(v);
		this.$hSet = true;
		if (this.$h !== v) {
			this.$h = v;
			this.$update();
			this.$notifyLoaderSize('height');
			notifyGeometry(this, 'height');
		}
	},
	true,
);
defineProp(
	Item.prototype,
	'z',
	function () {
		return this.$z;
	},
	function (value) {
		const v = toFloat(value);
		if (!same(this.$z, v)) {
			this.$z = v;
			zEpoch++;
			this.$update();
		}
	},
	true,
);
defineField(Item.prototype, 'opacity', '$opacity', toFloat);
defineField(Item.prototype, 'rotation', '$rotation', toFloat);
defineField(Item.prototype, 'scale', '$scale', toFloat);
defineField(Item.prototype, 'transformOrigin', '$origin', toTransformOrigin);
// `visible` is the effective value: an item is hidden when it or any ancestor is hidden.
defineProp(
	Item.prototype,
	'visible',
	function () {
		for (let item = this; item !== null; item = item.$parent) {
			// The reader follows the `visible` of every ancestor it looked at.
			if (item !== this) noteRead(item, 'visible', true);
			if (!item.$visible) return false;
		}
		return true;
	},
	function (value) {
		const v = toBool(value);
		if (this.$visible !== v) {
			this.$visible = v;
			// Showing or hiding is always seen, also when a hidden animation's handler does it.
			const quiet = hooks.quiet;
			hooks.quiet = 0;
			try {
				this.$update();
			} finally {
				hooks.quiet = quiet;
			}
		}
	},
	true,
);
defineField(Item.prototype, 'clip', '$clip', toBool);
for (const [name, field, natural] of [['implicitWidth', '$iw', '$effW'], ['implicitHeight', '$ih', '$effH']]) {
	defineProp(
		Item.prototype,
		name,
		function () {
			return this[natural];
		},
		function (value) {
			const v = Number(value);
			if (!same(this[field], v)) {
				this[field] = v;
				this.$update();
			}
		},
	);
}
// `focus` is the focused child of the enclosing focus scope. The first declarative
// `focus: true` wins; a later assignment takes it. forceActiveFocus() also focuses ancestor scopes.
defineProp(
	Item.prototype,
	'focus',
	function () {
		return this.$focus;
	},
	function (value) {
		const v = toBool(value);
		if (this.$constructing) {
			this.$focus = v;
			return;
		}
		setItemFocus(this, v, false);
	},
	true,
);
defineReadOnly(
	Item.prototype,
	'activeFocus',
	function () {
		return activeSet.has(this);
	},
	undefined,
	true,
);
defineProp(
	Item.prototype,
	'enabled',
	function () {
		for (let item = this; item !== null; item = item.$parent) {
			if (item !== this) noteRead(item, 'enabled', true);
			if (item.$enabled === false) return false;
		}
		return true;
	},
	function (value) {
		const v = toBool(value);
		if (this.$enabled !== v) {
			this.$enabled = v;
			if (!v && activeLeaf !== null) refreshActive();
		}
	},
	true,
);
defineProp(
	Item.prototype,
	'objectName',
	function () {
		return this.$objectName;
	},
	function (value) {
		this.$objectName = value === undefined || value === null ? '' : String(value);
	},
);
defineProp(
	Item.prototype,
	'activeFocusOnTab',
	function () {
		return this.$tabFocus;
	},
	function (value) {
		this.$tabFocus = toBool(value);
	},
);

// KeyNavigation holds item references; the engine moves the focus to them when a key reaches the item.
class KeyNavGroup {
	constructor(item) {
		this.$owner = item;
		this.tab = null;
		this.backtab = null;
		this.left = null;
		this.right = null;
		this.up = null;
		this.down = null;
	}
}
Object.defineProperty(Item.prototype, 'KeyNavigation', {
	get() {
		if (this.$keyNav === undefined) this.$keyNav = new KeyNavGroup(this);
		return this.$keyNav;
	},
	enumerable: true,
	configurable: true,
});
// A child that `children` leaves out: a non-visual one (a Timer). A Repeater is a visual item in Qt, one of the children, though it
// is not drawn, positioned or laid out here.
function unlistedChild(child) {
	return child.$nonVisual && !(child instanceof Repeater);
}

// Assigning a list reparents the items: the listed items become the children, the others are detached.
defineProp(
	Item.prototype,
	'children',
	function () {
		if (!this.$children.some(unlistedChild)) return this.$children;
		// The list without the non-visual children (a Timer) is the same list while the children are the same: `onChildrenChanged` is
		// polled by comparing what `children` gives, and a new list on every read made it run on every pass.
		const list = this.$children.filter((child) => !unlistedChild(child));
		const last = this.$visibleChildren;
		if (last !== undefined && last.length === list.length && last.every((child, i) => child === list[i])) return last;
		this.$visibleChildren = list;
		return list;
	},
	function (list) {
		const items = Array.from(list || []).filter((item) => item instanceof Item && item !== this);
		for (const child of this.$children) {
			if (!unlistedChild(child) && !items.includes(child)) {
				child.$parent = null;
				markReparented(child);
			}
		}
		for (const item of items) {
			if (item.$parent !== null && item.$parent !== this) {
				const siblings = item.$parent.$children;
				const at = siblings.indexOf(item);
				if (at >= 0) siblings.splice(at, 1);
				item.$parent.$update();
			}
			item.$parent = this;
			markReparented(item);
		}
		this.$children = items.concat(this.$children.filter((child) => unlistedChild(child) && !items.includes(child)));
		this.$update();
	},
);
// Item's default property. One object is parented here; a list replaces the direct children.
defineProp(
	Item.prototype,
	'data',
	function () {
		return this.children;
	},
	function (value) {
		if (Array.isArray(value)) {
			this.children = value;
			return;
		}
		if (value instanceof Item) value.parent = this;
	},
);
// Assigning the parent moves the item below another item (or detaches it).
defineProp(
	Item.prototype,
	'parent',
	function () {
		const parent = this.$parent;
		return parent instanceof ListView && !(this instanceof ViewContent) && !(this instanceof ScrollBar && this.$attachedTo === parent) ? parent.contentItem : parent;
	},
	function (value) {
		const target = value instanceof Item && value !== this ? value : null;
		if (target === this.$parent) return;
		const old = this.$parent;
		if (old !== null) {
			const at = old.$children.indexOf(this);
			if (at >= 0) old.$children.splice(at, 1);
			zEpoch++;
			old.$update();
		}
		this.$parent = null;
		if (target !== null) target.$adopt(this, true);
		this.$update();
	},
	true,
);
for (const [name, edge] of [['left', 0], ['right', 1], ['top', 2], ['bottom', 3], ['horizontalCenter', 4], ['verticalCenter', 5]]) {
	defineReadOnly(
		Item.prototype,
		name,
		function () {
			return new AnchorLine(this, edge);
		},
		undefined,
		true,
	);
}

// ----- Rectangle -----

class BorderGroup {
	constructor(owner) {
		this.$owner = owner;
	}
}
BorderGroup.prototype.$group = 'border';

defineGroupProp(
	BorderGroup.prototype,
	'border',
	'color',
	function () {
		return colorToString(this.$owner.$borderColor);
	},
	function (v) {
		this.$owner.$borderColor = toColor(v);
		this.$owner.$penValid = this.$owner.$borderColor.a > 0;
		this.$owner.$update();
	},
);
defineGroupProp(
	BorderGroup.prototype,
	'border',
	'width',
	function () {
		return this.$owner.$borderWidth;
	},
	function (v) {
		v = toFloat(v);
		const owner = this.$owner;
		owner.$penValid = owner.$borderColor.a > 0 && Math.round(v) >= 1;
		if (owner.$borderWidth !== v) owner.$borderWidth = v;
		owner.$update();
	},
);

const ROUND_SEGMENTS = 8;
// The points of the four corners of a rounded rectangle on the unit circle: the same for every outline, and every frame builds them
const CORNER_ANGLES = Array.from({ length: 4 * (ROUND_SEGMENTS + 1) }, (_, at) => ((-90 + Math.floor(at / (ROUND_SEGMENTS + 1)) * 90) * Math.PI) / 180 + ((Math.PI / 2) * (at % (ROUND_SEGMENTS + 1))) / ROUND_SEGMENTS);
const CORNER_COS = CORNER_ANGLES.map((angle) => Math.cos(angle));
const CORNER_SIN = CORNER_ANGLES.map((angle) => Math.sin(angle));

// The radius of a rectangle: one number for every corner, or [topLeft, topRight, bottomRight, bottomLeft]
// (Rectangle.topLeftRadius and the others). These helpers take either.
function radiusAt(radius, corner) {
	return typeof radius === 'number' ? radius : radius[corner];
}

function hasRadius(radius) {
	if (typeof radius === 'number') return radius > 0;
	return radius[0] > 0 || radius[1] > 0 || radius[2] > 0 || radius[3] > 0;
}

// Each corner limited to [0, limit] (Qt keeps every corner within half of the shorter side).
function clampRadius(radius, limit) {
	if (typeof radius === 'number') return Math.min(Math.max(radius, 0), limit);
	return radius.map((value) => Math.min(Math.max(value, 0), limit));
}

// The radius of the outline `inset` inside: each corner smaller by it.
function insetRadius(radius, inset) {
	if (typeof radius === 'number') return Math.max(radius - inset, 0);
	return radius.map((value) => Math.max(value - inset, 0));
}

// The corners of an outline in drawing order (top right, bottom right, bottom left, top left) and their centers.
const OUTLINE_CORNERS = [1, 2, 3, 0];
function cornerCenters(x, y, w, h, radius) {
	const tr = radiusAt(radius, 1);
	const br = radiusAt(radius, 2);
	const bl = radiusAt(radius, 3);
	const tl = radiusAt(radius, 0);
	return [
		[x + w - tr, y + tr],
		[x + w - br, y + h - br],
		[x + bl, y + h - bl],
		[x + tl, y + tl],
	];
}

function roundedOutline(x, y, w, h, radius) {
	const points = [];
	const centers = cornerCenters(x, y, w, h, radius);
	for (let corner = 0; corner < 4; corner++) {
		const cr = radiusAt(radius, OUTLINE_CORNERS[corner]);
		for (let s = 0; s <= ROUND_SEGMENTS; s++) {
			const at = corner * (ROUND_SEGMENTS + 1) + s;
			const px = centers[corner][0] + cr * CORNER_COS[at];
			const py = centers[corner][1] + cr * CORNER_SIN[at];
			const n = points.length;
			if (n === 0 || (px - points[n - 2]) ** 2 + (py - points[n - 1]) ** 2 > 1e-8) {
				points.push(px, py);
			}
		}
	}
	const n = points.length;
	if (n > 2 && (points[0] - points[n - 2]) ** 2 + (points[1] - points[n - 1]) ** 2 <= 1e-8) {
		points.length = n - 2;
	}
	return points;
}

function fillRounded(r, color, x, y, w, h, radius, aa) {
	if (w <= 0 || h <= 0) return;
	radius = clampRadius(radius, Math.min(w, h) / 2);
	if (!hasRadius(radius)) {
		r.fillQuad(x, y, w, h, color);
		return;
	}
	r.fillPolygon(roundedOutline(x, y, w, h, radius), color, aa);
}

// Keeps the part of a convex polygon (flat x, y list) whose gradient coordinate t = (c - origin) * inv is
// above (or below) `limit`.
function clipConvex(points, horizontal, origin, inv, limit, keepAbove) {
	const out = [];
	const n = points.length / 2;
	for (let i = 0; i < n; i++) {
		const j = (i + 1) % n;
		const ax = points[2 * i];
		const ay = points[2 * i + 1];
		const bx = points[2 * j];
		const by = points[2 * j + 1];
		const ta = ((horizontal ? ax : ay) - origin) * inv;
		const tb = ((horizontal ? bx : by) - origin) * inv;
		const ina = keepAbove ? ta >= limit : ta <= limit;
		const inb = keepAbove ? tb >= limit : tb <= limit;
		if (ina) out.push(ax, ay);
		if (ina !== inb) {
			const s = (limit - ta) / (tb - ta);
			out.push(ax + (bx - ax) * s, ay + (by - ay) * s);
		}
	}
	return out;
}

function mixColors(a, b, f) {
	return { R: Math.round(a.R + (b.R - a.R) * f), G: Math.round(a.G + (b.G - a.G) * f), B: Math.round(a.B + (b.B - a.B) * f), a: a.a + (b.a - a.a) * f };
}

// The border of a rectangle as a ring (the fill is drawn separately, so a see-through fill shows what is behind).
function fillRing(r, color, x, y, w, h, radius, border, aa) {
	if (!hasRadius(radius)) {
		const quad = aa ? (qx, qy, qw, qh) => r.fillQuadAA(qx, qy, qw, qh, color) : (qx, qy, qw, qh) => r.fillQuad(qx, qy, qw, qh, color);
		quad(x, y, w, border);
		quad(x, y + h - border, w, border);
		quad(x, y + border, border, h - 2 * border);
		quad(x + w - border, y + border, border, h - 2 * border);
		return;
	}
	const centers = cornerCenters(x, y, w, h, radius);
	const outerPoints = [];
	const innerPoints = [];
	for (let corner = 0; corner < 4; corner++) {
		const cr = radiusAt(radius, OUTLINE_CORNERS[corner]);
		// A square corner of the ring: its inner edge is the corner of the inner rectangle.
		const sx = corner === 0 || corner === 1 ? -1 : 1;
		const sy = corner === 1 || corner === 2 ? -1 : 1;
		const inner = Math.max(cr - border, 0);
		const icx = cr - border >= 0 ? centers[corner][0] : centers[corner][0] + sx * (border - cr);
		const icy = cr - border >= 0 ? centers[corner][1] : centers[corner][1] + sy * (border - cr);
		const start = ((-90 + corner * 90) * Math.PI) / 180;
		for (let s = 0; s <= ROUND_SEGMENTS; s++) {
			const angle = start + ((Math.PI / 2) * s) / ROUND_SEGMENTS;
			const cos = Math.cos(angle);
			const sin = Math.sin(angle);
			outerPoints.push([centers[corner][0] + cr * cos, centers[corner][1] + cr * sin]);
			innerPoints.push([icx + inner * cos, icy + inner * sin]);
		}
	}
	const n = outerPoints.length;
	for (let i = 0; i < n; i++) {
		const j = i + 1 === n ? 0 : i + 1;
		r.fillPolygon([...outerPoints[i], ...outerPoints[j], ...innerPoints[j], ...innerPoints[i]], color, aa);
	}
}

export function drawRectangle(r, colorRgba, borderRgba, borderWidth, radius, aa, x, y, w, h) {
	const border = Math.min(borderWidth, w / 2, h / 2);
	if (border > 0 && colorRgba >>> 24 < 255) {
		fillRing(r, borderRgba, x, y, w, h, clampRadius(radius, Math.min(w, h) / 2), border, aa);
		if (colorRgba >>> 24 !== 0) {
			const ix = x + border;
			const iy = y + border;
			const iw = w - 2 * border;
			const ih = h - 2 * border;
			if (hasRadius(radius)) fillRounded(r, colorRgba, ix, iy, iw, ih, insetRadius(radius, border), aa);
			else if (aa) r.fillQuadAA(ix, iy, iw, ih, colorRgba);
			else r.fillQuad(ix, iy, iw, ih, colorRgba);
		}
		return;
	}
	if (hasRadius(radius)) {
		fillRounded(r, border > 0 ? borderRgba : colorRgba, x, y, w, h, radius, aa);
		if (border > 0) {
			fillRounded(r, colorRgba, x + border, y + border, w - 2 * border, h - 2 * border, insetRadius(radius, border), aa);
		}
		return;
	}
	if (aa) {
		if (border > 0) {
			r.fillQuadAA(x, y, w, h, borderRgba);
			r.fillQuad(x + border, y + border, w - 2 * border, h - 2 * border, colorRgba);
		} else {
			r.fillQuadAA(x, y, w, h, colorRgba);
		}
		return;
	}
	r.fillQuad(x, y, w, h, colorRgba);
	if (border > 0) {
		r.fillQuad(x, y, w, border, borderRgba);
		r.fillQuad(x, y + h - border, w, border, borderRgba);
		r.fillQuad(x, y + border, border, h - 2 * border, borderRgba);
		r.fillQuad(x + w - border, y + border, border, h - 2 * border, borderRgba);
	}
}

export class Rectangle extends Item {
	constructor() {
		super();
		this.$typeName = 'Rectangle';
		this.$color = WHITE;
		this.$borderColor = BLACK;
		this.$borderWidth = 1;
		this.$penValid = false; // the border is drawn once a visible color or a width of 1 or more has been set, as in Qt
		this.$radius = 0;
		this.$corners = null; // [topLeft, topRight, bottomRight, bottomLeft]; NaN: the corner follows `radius`
		this.$aaSpecified = false;
		this.$aaValue = false;
		this.$border = null;
		this.$gradient = null;
	}

	get border() {
		return this.$border !== null ? this.$border : (this.$border = new BorderGroup(this));
	}

	get $drawnBorder() {
		return this.$penValid ? this.$borderWidth : 0;
	}

	// The radius to draw with: `radius`, or one per corner once a corner radius is set.
	get $radii() {
		const corners = this.$corners;
		if (corners === null) return this.$radius;
		const radius = this.$radius;
		return corners.map((value) => (Number.isNaN(value) ? radius : value));
	}

	get $antialiasing() {
		return this.$aaSpecified ? this.$aaValue : hasRadius(this.$radii);
	}

	// A gradient fills the rectangle slice by slice (one slice between two stops, clipped to the outline).
	$paintGradient(r, opacity, stops) {
		const horizontal = this.$gradient.$orientation === 'Horizontal';
		const bw = Math.min(this.$drawnBorder, this.$aw / 2, this.$ah / 2);
		const radii = this.$radii;
		if (bw > 0) fillRounded(r, r.pack(this.$borderColor, opacity), 0, 0, this.$aw, this.$ah, radii, this.$antialiasing);
		const x = bw;
		const y = bw;
		const w = this.$aw - 2 * bw;
		const h = this.$ah - 2 * bw;
		if (w <= 0 || h <= 0) return;
		const radius = clampRadius(insetRadius(radii, bw), Math.min(w, h) / 2);
		const outline = hasRadius(radius) ? roundedOutline(x, y, w, h, radius) : [x, y, x + w, y, x + w, y + h, x, y + h];
		const origin = horizontal ? x : y;
		const inv = 1 / (horizontal ? w : h);

		const slices = [];
		const first = stops[0];
		const last = stops[stops.length - 1];
		if (first.p > 0) slices.push({ lo: 0, hi: first.p, a: first.color, b: first.color });
		for (let i = 0; i + 1 < stops.length; i++) {
			if (stops[i + 1].p > stops[i].p) slices.push({ lo: stops[i].p, hi: stops[i + 1].p, a: stops[i].color, b: stops[i + 1].color });
		}
		if (last.p < 1) slices.push({ lo: last.p, hi: 1, a: last.color, b: last.color });

		for (const slice of slices) {
			let piece = clipConvex(outline, horizontal, origin, inv, slice.lo, true);
			piece = clipConvex(piece, horizontal, origin, inv, slice.hi, false);
			const n = piece.length / 2;
			if (n < 3) continue;
			const colors = [];
			for (let i = 0; i < n; i++) {
				const t = ((horizontal ? piece[2 * i] : piece[2 * i + 1]) - origin) * inv;
				const f = Math.min(Math.max((t - slice.lo) / (slice.hi - slice.lo), 0), 1);
				colors.push(r.pack(mixColors(slice.a, slice.b, f), opacity));
			}
			r.fillFan(piece, colors);
		}
	}

	$paint(r, opacity) {
		if (this.$gradient !== null) {
			const stops = this.$gradient.$stops;
			if (stops.length >= 2) {
				this.$paintGradient(r, opacity, stops);
				return;
			}
			if (stops.length === 1) {
				drawRectangle(r, r.pack(stops[0].color, opacity), r.pack(this.$borderColor, opacity), this.$drawnBorder, this.$radii, this.$antialiasing, 0, 0, this.$aw, this.$ah);
				return;
			}
		}
		drawRectangle(
			r,
			r.pack(this.$color, opacity),
			r.pack(this.$borderColor, opacity),
			this.$drawnBorder,
			this.$radii,
			this.$antialiasing,
			0,
			0,
			this.$aw,
			this.$ah,
		);
	}
}

defineProp(
	Rectangle.prototype,
	'color',
	function () {
		return colorToString(this.$color);
	},
	function (v) {
		this.$color = toColor(v);
		this.$update();
	},
	true,
);
defineField(Rectangle.prototype, 'radius', '$radius', (v) => Math.max(0, toFloat(v)));
// topLeftRadius, topRightRadius, bottomRightRadius, bottomLeftRadius (Qt 6.7): a corner that is not set follows `radius`.
for (const [index, name] of ['topLeftRadius', 'topRightRadius', 'bottomRightRadius', 'bottomLeftRadius'].entries()) {
	defineProp(
		Rectangle.prototype,
		name,
		function () {
			const corners = this.$corners;
			return corners === null || Number.isNaN(corners[index]) ? this.$radius : corners[index];
		},
		function (v) {
			const value = Math.max(0, toFloat(v));
			if (this.$corners === null) this.$corners = [NaN, NaN, NaN, NaN];
			if (this.$corners[index] === value) return;
			this.$corners[index] = value;
			this.$update();
		},
	);
}
defineProp(
	Rectangle.prototype,
	'gradient',
	function () {
		return this.$gradient;
	},
	function (v) {
		const gradient = v instanceof Gradient ? v : null;
		if (gradient !== this.$gradient) {
			this.$gradient = gradient;
			this.$update();
		}
	},
);
defineProp(
	Rectangle.prototype,
	'antialiasing',
	function () {
		return this.$antialiasing;
	},
	function (v) {
		v = toBool(v);
		const changed = this.$antialiasing !== v;
		this.$aaSpecified = true;
		this.$aaValue = v;
		if (changed) this.$update();
	},
);

// ----- Text -----

// Rich text keeps explicit breaks (`<br>`, `</p>`) and turns other whitespace, including a raw newline, into a single space.
function richPlain(text) {
	const mark = '\u0000';
	const stripped = text.replace(/<br\s*\/?>/gi, mark).replace(/<\/p>/gi, mark).replace(/<[^>]*>/g, '');
	const decoded = stripped.replace(/&nbsp;/g, ' ').replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&amp;/g, '&');
	return decoded
		.split(mark)
		.map((part) => part.replace(/\s+/g, ' ').replace(/^ | $/g, ''))
		.join('\n');
}

function textWidth(info, text) {
	let width = 0;
	for (const ch of text) width += info.advance(ch);
	return width;
}

// The lines of a paragraph in a width, broken as in Qt (measured) by the kind of wrapMode (wrapKind): 'word' at the spaces only, a word
// wider than the line goes out of it; 'boundary' at the spaces, and a word wider than the line from a line of its own between its
// characters; 'anywhere' every line is filled up to the width, between the characters of a word too. The space of a break is in no line.
function wrapParagraphLines(info, para, limit, mode = 'word') {
	if (para === '') return [''];
	const space = info.advance(' ');
	const words = para.split(' ');
	const lines = [];
	let current = '';
	let line = 0;
	for (const word of words) {
		const wordWidth = textWidth(info, word);
		if (current !== '' && line + space + wordWidth <= limit) {
			current += ` ${word}`;
			line += space + wordWidth;
			continue;
		}
		if (mode === 'word' || (mode === 'boundary' && wordWidth <= limit)) {
			if (current !== '') lines.push(current);
			current = word;
			line = wordWidth;
			continue;
		}
		// The word is broken between its characters: on the same line after the space (anywhere) or from the next line (boundary)
		let gap = current !== '' && mode === 'anywhere';
		if (current !== '' && !gap) {
			lines.push(current);
			current = '';
			line = 0;
		}
		for (const ch of word) {
			const width = info.advance(ch);
			if (current !== '' && line + (gap ? space : 0) + width > limit) {
				lines.push(current);
				current = '';
				line = 0;
			} else if (gap) {
				current += ' ';
				line += space;
			}
			gap = false;
			current += ch;
			line += width;
		}
	}
	if (current !== '' || lines.length === 0) lines.push(current);
	return lines;
}

function wrapParagraph(info, para, limit) {
	return wrapParagraphLines(info, para, limit).map((line) => textWidth(info, line));
}

// wrap: the kind of wrapMode (wrapKind)
function blockLines(info, text, wrap, limit) {
	const paras = text.split('\n');
	const lines = [];
	for (const para of paras) {
		if (wrap === 'none') lines.push(para);
		else lines.push(...wrapParagraphLines(info, para, limit, wrap));
	}
	return lines.length > 0 ? lines : [''];
}

function blockMetrics(info, text, wrap, limit) {
	const lines = blockLines(info, text, wrap, limit);
	let max = 0;
	for (const line of lines) max = Math.max(max, textWidth(info, line));
	return { max, count: lines.length === 0 ? 1 : lines.length, lines };
}

// Qt measures a line with the advances of the font rounded to whole pixels, the engine with the real ones: a bold figure in a box that
// was measured with the regular font differs by a fraction of a pixel. A line that is no more than a pixel too wide is not cut.
const ELIDE_SLACK = 1;

// The text of a line that does not fit: the characters that stay and the ellipsis, as Qt's elidedText cuts them
// (0 the start, 1 the end, 2 the middle). The characters are counted once, from the side that stays, while they are strictly narrower than
// the limit with the ellipsis; the middle takes one of the start and one of the end at a time. The ellipsis alone stays while it is not
// wider than the limit.
function elidedText(info, text, limit, mode) {
	let width = info.advance('…');
	if (!(width <= limit)) return '';
	const chars = Array.from(text);
	const sides = mode === 2 ? 2 : 1;
	let kept = 0;
	while ((kept + 1) * sides <= chars.length) {
		let next = width + info.advance(chars[mode === 0 ? chars.length - 1 - kept : kept]);
		if (mode === 2) next += info.advance(chars[chars.length - 1 - kept]);
		if (!(next < limit)) break;
		width = next;
		kept++;
	}
	const head = mode === 0 ? '' : chars.slice(0, kept).join('');
	const tail = mode === 1 ? '' : chars.slice(chars.length - kept).join('');
	return `${head}…${tail}`;
}

// The line `index` of blockLines: the text of its paragraph from the start of the line, and `soft` when the wrapping goes on after it
// (false: the line ends its paragraph).
function lineRest(info, text, wrap, limit, index) {
	let before = 0;
	for (const para of text.split('\n')) {
		const lines = wrap === 'none' ? [para] : wrapParagraphLines(info, para, limit, wrap);
		if (index < before + lines.length) {
			const own = index - before;
			let start = 0;
			for (let i = 0; i < own; i++) start = para.indexOf(lines[i], start) + lines[i].length;
			return { rest: para.slice(para.indexOf(lines[own], start)), soft: own < lines.length - 1 };
		}
		before += lines.length;
	}
	return { rest: '', soft: false };
}

function wraps(mode) {
	if (typeof mode === 'number') return mode === 1 || mode === 3 || mode === 4;
	return mode === 'WordWrap' || mode === 'Wrap' || mode === 'WrapAnywhere' || mode === 'WrapAtWordBoundaryOrAnywhere';
}

// How a wrapMode breaks the lines of a plain text: 'none', 'word' (WordWrap), 'anywhere' (WrapAnywhere) or 'boundary' (Wrap).
function wrapKind(mode) {
	if (!wraps(mode)) return 'none';
	if (mode === 1 || mode === 'WordWrap') return 'word';
	return mode === 3 || mode === 'WrapAnywhere' ? 'anywhere' : 'boundary';
}

class FontGroup {
	constructor(owner) {
		this.$owner = owner;
	}
}
FontGroup.prototype.$group = 'font';

function defineFontField(name, field, coerce) {
	defineGroupProp(
		FontGroup.prototype,
		'font',
		name,
		function () {
			return this.$owner[field];
		},
		function (value) {
			const v = coerce(value);
			// pixelSize was written: as in Qt, a pointSize written after it is ignored. Kept on the item: the group is replaced
			if (field === '$pixelSize') this.$owner.$pixelSet = true;
			if (!same(this.$owner[field], v)) {
				this.$owner[field] = v;
				if (this.$owner.$fontChanged !== undefined) this.$owner.$fontChanged();
				else this.$owner.$lay = null;
				this.$owner.$update();
				// a new object for `font`: a binding to it (`font: other.font`) sees another value and copies again
				this.$owner.$font = new FontGroup(this.$owner);
				noteWrite(this.$owner, 'font');
			}
		},
	);
}

// The fields of `font` that can have a binding of their own
export const FONT_FIELDS = ['family', 'pixelSize', 'pointSize', 'bold', 'italic', 'underline', 'strikeout'];

function readFont(item) {
	noteRead(item, 'font', true);
	return item.$font !== null ? item.$font : (item.$font = new FontGroup(item));
}

// `font: other.font` (or an object of font fields) copies the values: the item keeps a font of its own.
function writeFont(item, value) {
	if (value instanceof BindingValue) {
		hooks.installBinding(item, ['font'], value.fn);
		return;
	}
	scriptWrite(item, 'font');
	for (const name of FONT_FIELDS) scriptWrite(item, `font.${name}`);
	if (value === null || typeof value !== 'object') return;
	const font = item.font;
	for (const name of ['family', 'pixelSize', 'bold', 'italic', 'underline', 'strikeout']) {
		if (value[name] !== undefined) font[name] = value[name];
	}
	if (value.pixelSize === undefined && value.pointSize !== undefined) {
		// a whole new font: a pixelSize written before does not outrank its pointSize
		item.$pixelSet = false;
		font.pointSize = value.pointSize;
	}
	// a copy of a font is sized as its source is: by pixelSize, or still open to a pointSize
	if (value instanceof FontGroup) item.$pixelSet = value.$owner.$pixelSet === true;
}

defineFontField('pixelSize', '$pixelSize', toFloat);
// `font.pointSize` at 96 dpi: a point is 4/3 of a pixel.
defineGroupProp(
	FontGroup.prototype,
	'font',
	'pointSize',
	function () {
		return (this.$owner.$pixelSize * 3) / 4;
	},
	function (value) {
		if (this.$owner.$pixelSet) return;
		this.pixelSize = (toFloat(value) * 4) / 3;
		this.$owner.$pixelSet = false;
	},
);
defineFontField('family', '$family', toStr);
defineFontField('bold', '$bold', toBool);
defineFontField('italic', '$italic', toBool);
defineFontField('underline', '$underline', toBool);
defineFontField('strikeout', '$strikeout', toBool);

// `DropShadow` of Qt5Compat.GraphicalEffects: the outline of its `source` (a Rectangle, with its radius), moved by the offsets,
// with a soft edge of `radius` pixels. The soft edge is a few outlines that are one inside the other, each one a little more opaque.
export class DropShadow extends Item {
	constructor() {
		super();
		this.$typeName = 'DropShadow';
		this.$source = null;
		this.$hOffset = 0;
		this.$vOffset = 0;
		this.$blur = 4;
		this.$spread = 0;
		this.$color = BLACK;
	}

	$paint(r, opacity) {
		const color = this.$color;
		if (color.a === 0 || this.$aw <= 0 || this.$ah <= 0) return;
		const source = this.$source;
		const corner = source instanceof Rectangle ? source.$radius : 0;
		const blur = Math.max(this.$blur, 0);
		const spread = Math.min(Math.max(this.$spread, 0), 1) * blur;
		const steps = Math.max(1, Math.min(Math.ceil(blur), 12));
		const aa = corner > 0 || blur > 0;
		let covered = 0;
		for (let step = 1; step <= steps; step++) {
			// From the outermost outline (blur away from the edge) to the innermost (blur inside of it): the opacity of a point
			// goes up like a smooth step.
			const grow = blur * (1 - (2 * (step - 1)) / steps) + spread;
			const t = step / steps;
			const target = t * t * (3 - 2 * t);
			const alpha = (target - covered) / (1 - covered);
			covered = target;
			if (alpha <= 0) continue;
			const x = this.$hOffset - grow;
			const y = this.$vOffset - grow;
			fillRounded(r, r.pack(color, opacity * alpha), x, y, this.$aw + 2 * grow, this.$ah + 2 * grow, Math.max(corner + grow, 0), aa);
		}
		// The effect shows its source over the shadow: the inside of the outline is the source, not the shadow. A source that
		// covers the same box (`anchors.fill: source`) is painted again here, with what is inside of it (a button of a panel).
		if (
			source instanceof Rectangle &&
			source.$parent === this.$parent &&
			Math.abs(source.$ax - this.$ax) < 0.5 &&
			Math.abs(source.$ay - this.$ay) < 0.5 &&
			Math.abs(source.$aw - this.$aw) < 0.5 &&
			Math.abs(source.$ah - this.$ah) < 0.5
		) {
			source.$renderContent(r, opacity * source.$opacity);
		}
	}
}

defineProp(
	DropShadow.prototype,
	'color',
	function () {
		return colorToString(this.$color);
	},
	function (v) {
		this.$color = toColor(v);
		this.$update();
	},
	true,
);
defineProp(
	DropShadow.prototype,
	'source',
	function () {
		return this.$source;
	},
	function (v) {
		const source = v === undefined ? null : v;
		if (this.$source !== source) {
			this.$source = source;
			this.$update();
		}
	},
	true,
);
for (const [name, field] of [['horizontalOffset', '$hOffset'], ['verticalOffset', '$vOffset'], ['radius', '$blur'], ['spread', '$spread']]) {
	defineField(DropShadow.prototype, name, field, toFloat);
}
for (const name of ['samples', 'cached', 'fast', 'transparentBorder']) {
	defineField(DropShadow.prototype, name, `$${name}`, (v) => v);
}

export class Text extends Item {
	constructor() {
		super();
		this.$typeName = 'Text';
		this.$text = '';
		this.$color = BLACK;
		this.$pixelSize = 12; // Qt's default font is 9pt, 12px at 96 dpi. Without fonts that is also the box-font cell.
		this.$family = '';
		this.$bold = false;
		this.$italic = false;
		this.$underline = false;
		this.$strikeout = false;
		this.$wrap = 0;
		this.$elide = 3;
		// maximumLineCount, Qt's default
		this.$maxLines = 2147483647;
		this.$hAlign = 1;
		this.$vAlign = 0x20; // AlignTop
		this.$format = TEXT_FORMAT.PlainText;
		this.$lineHeight = 1;
		this.$font = null;
		this.$lay = null;
		this.$linkColor = colorToString(toColor('#0000ff'));
		this.$hoveredLink = '';
		this.$pressedLink = '';
		this.$richState = { docKey: null, doc: null, key: null, layout: null };
		// `padding` and the padding of each side; a side without its own (null) has `padding`
		this.$pad = 0;
		this.$padL = null;
		this.$padR = null;
		this.$padT = null;
		this.$padB = null;
		this.$mc = null; // the sizes of plain text and what they were measured for (see $metrics)
		this.$declareSignal('linkActivated', ['link']);
		this.$declareSignal('linkHovered', ['link']);
	}

	get font() {
		return readFont(this);
	}

	set font(value) {
		writeFont(this, value);
	}

	$padding(field) {
		const own = this[field];
		return own === null ? this.$pad : own;
	}

	// The width the text is laid out in: the width of the item without its left and right padding (0: none).
	$layoutWidth() {
		const width = this.$w > 0 ? this.$w : this.$aw > 0 ? this.$aw : 0;
		return width > 0 ? Math.max(0, width - this.$padding('$padL') - this.$padding('$padR')) : 0;
	}

	// The height that limits the lines (Infinity: none). As in Qt only ElideRight cuts at the height, and only a text that has both its
	// width and its height set.
	$heightLimit() {
		if (this.$elide !== 1 || !(this.$layoutWidth() > 0)) return Infinity;
		const anchored = this.$anchors !== null && this.$anchors.$affectsHeight;
		const height = anchored ? this.$ah : this.$h;
		return height > 0 ? Math.max(0, height - this.$padding('$padT') - this.$padding('$padB')) : Infinity;
	}

	$maximumLines() {
		return this.$maxLines > 0 ? this.$maxLines : Infinity;
	}

	// Measured text: the font, the lines and their widths. Honours wrapMode once a width is known.
	$measure() {
		let lay = this.$lay;
		const family = this.$family !== '' ? this.$family : fonts.defaultFamily();
		const rich = false;
		const source = this.$text;
		const explicit = this.$layoutWidth();
		const wrap = explicit > 0 ? wrapKind(this.$wrap) : 'none';
		const limit = wrap !== 'none' ? explicit : Infinity;
		const elide = !rich && this.$elides() ? this.$elide : 3;
		const elideLimit = elide !== 3 ? explicit : 0;
		const maxLines = this.$maximumLines();
		const heightLimit = this.$heightLimit();
		if (
			lay !== null &&
			lay.version === fonts.version &&
			lay.family === family &&
			lay.source === source &&
			lay.wrap === wrap &&
			lay.limit === limit &&
			lay.elideLimit === elideLimit &&
			lay.elide === elide &&
			lay.maxLines === maxLines &&
			lay.heightLimit === heightLimit
		) {
			return lay;
		}
		const info = fonts.get(family, this.$pixelSize, this.$bold, this.$italic);
		const lines = blockLines(info, source, wrap, limit);
		const total = lines.length;
		// The lines that the height holds, the first one always
		const step = info.lineHeight * (this.$lineHeight > 0 ? this.$lineHeight : 1);
		const fit = heightLimit === Infinity || !(step > 0) ? Infinity : Math.max(1, Math.floor(heightLimit / step + 1e-6));
		const keep = Math.min(maxLines, fit);
		const last = keep - 1;
		let truncated = total > keep;
		if (truncated) lines.length = keep;
		const tooWide = (line) => textWidth(info, line) > elideLimit + ELIDE_SLACK;
		// What the height cuts off still counts in the content width of Qt
		let uncut = 0;
		if (elideLimit > 0 && total === 1 && tooWide(lines[0])) {
			// As in Qt, a text that is one line is cut in every mode: without wrapping, or a word that WordWrap cannot break
			lines[0] = elidedText(info, lines[0], elideLimit, elide);
			truncated = true;
		} else if (elideLimit > 0 && elide === 1 && total > 1 && maxLines <= fit && total >= maxLines) {
			// The last line of maximumLineCount goes on with the text that wrapped from it
			const { rest, soft } = lineRest(info, source, wrap, limit, last);
			if (soft || tooWide(lines[last])) {
				lines[last] = elidedText(info, soft ? rest : lines[last], elideLimit, elide);
				truncated = true;
			}
		} else if (elideLimit > 0 && total > fit && fit < maxLines) {
			// The last line that the height holds gets the ellipsis, unless it ends its paragraph
			const { soft } = lineRest(info, source, wrap, limit, last);
			uncut = textWidth(info, lines[last]);
			if (soft) {
				const marked = `${lines[last]}…`;
				lines[last] = textWidth(info, marked) < elideLimit ? marked : elidedText(info, marked, elideLimit, elide);
			} else if (tooWide(lines[last])) lines[last] = elidedText(info, lines[last], elideLimit, elide);
		}
		// The spaces at the end of the last line that is left are no part of the content
		if (total > keep) lines[last] = lines[last].replace(/ +$/, '');
		const widths = new Array(lines.length);
		let width = 0;
		for (let i = 0; i < lines.length; i++) {
			widths[i] = textWidth(info, lines[i]);
			width = Math.max(width, widths[i]);
		}
		const contentWidth = Math.max(width, uncut);
		lay = { version: fonts.version, family, info, source, wrap, limit, elide, elideLimit, maxLines, heightLimit, lines, widths, width, contentWidth, truncated };
		this.$lay = lay;
		return lay;
	}

	// True for ElideLeft, ElideRight and ElideMiddle
	$elides() {
		return this.$elide === 0 || this.$elide === 1 || this.$elide === 2;
	}

	// How the text is read: 'plain', 'rich' (RichText: the HTML of QTextDocument) or 'styled' (StyledText, and AutoText that found markup).
	$kind() {
		const format = this.$format;
		if (format === TEXT_FORMAT.RichText) return 'rich';
		if (format === TEXT_FORMAT.StyledText) return 'styled';
		if (format === TEXT_FORMAT.AutoText) return mightBeRichText(this.$text) ? 'styled' : 'plain';
		return 'plain';
	}

	// The layout of the marked up text for a width (0: none), kept while nothing it depends on changes.
	$richLayout(width) {
		const kind = this.$kind();
		const family = this.$family !== '' ? this.$family : fonts.defaultFamily();
		const size = this.$pixelSize > 0 ? this.$pixelSize : 12;
		const wrap = !wraps(this.$wrap) ? 'none' : this.$wrap === 1 || this.$wrap === 'WordWrap' ? 'word' : 'anywhere';
		const key = [kind, family, size, this.$bold, this.$italic, width, wrap, this.$lineHeight, this.$hAlign, fonts.version].join('|');
		const state = this.$richState;
		const docKey = `${kind}\n${this.$text}`;
		if (state.key === key && state.docKey === docKey) return state.layout;
		if (state.docKey !== docKey) {
			state.doc = parseRichText(this.$text, kind === 'styled');
			state.docKey = docKey;
		}
		const layout = layoutRichText(state.doc, { fonts, family, size, bold: this.$bold, italic: this.$italic, width, wrap, styled: kind === 'styled', lineHeightFactor: this.$lineHeight, align: this.$hAlign });
		state.key = key;
		state.layout = layout;
		return layout;
	}

	$richMetrics() {
		const kind = this.$kind();
		const explicit = this.$layoutWidth();
		const lay = this.$richLayout(explicit);
		const factor = this.$lineHeight > 0 ? this.$lineHeight : 1;
		const contentWidth = kind === 'rich' && explicit > 0 ? Math.max(explicit, lay.contentWidth) : lay.contentWidth;
		const implicitHeight = kind === 'rich' && explicit > 0 && factor !== 1 ? lay.implicitHeight - Math.floor(this.$pixelSize * (factor - 1)) : lay.implicitHeight;
		return { implicitWidth: lay.naturalWidth, implicitHeight, contentWidth, contentHeight: lay.contentHeight };
	}

	$paintRich(r, opacity) {
		const layout = this.$richLayout(this.$layoutWidth());
		const family = this.$family !== '' ? this.$family : fonts.defaultFamily();
		paintRichText(r, layout, {
			fonts,
			family,
			size: this.$pixelSize > 0 ? this.$pixelSize : 12,
			bold: this.$bold,
			italic: this.$italic,
			width: this.$layoutWidth(),
			pack: (color) => r.pack(toColor(color), opacity),
			baseColor: layout.baseColor !== null ? r.pack(toColor(layout.baseColor), opacity) : r.pack(this.$color, opacity),
			linkColor: r.pack(toColor(this.$linkColor), opacity),
		});
	}

	// The link at a point of the text, or ''.
	linkAt(x, y) {
		if (this.$text === '' || this.$kind() === 'plain') return '';
		return linkAtPoint(this.$richLayout(this.$layoutWidth()), toFloat(x) - this.$padding('$padL'), toFloat(y) - this.$padding('$padT'));
	}

	// A text with links takes the pointer over a link only: the hand, the hovered link, and `linkActivated` for a click on it.
	$itemAt(px, py, wheel = false, button = -1, sx = this.$sx, sy = this.$sy) {
		if (wheel || !this.$visible || this.$text === '' || this.$kind() === 'plain' || !this.$text.includes('href')) return super.$itemAt(px, py, wheel, button, sx, sy);
		if (button > 0 || this.$rotation !== 0 || this.$scale !== 1) return null;
		const layout = this.$richLayout(this.$layoutWidth());
		if (layout.links.length === 0) return null;
		return this.$linkAtScene(px, py) !== '' ? this : null;
	}

	$linkAtScene(x, y) {
		return linkAtPoint(this.$richLayout(this.$layoutWidth()), x - this.$sx - this.$padding('$padL'), y - this.$sy - this.$padding('$padT'));
	}

	$setHoveredLink(link) {
		if (this.$hoveredLink === link) return;
		this.$hoveredLink = link;
		markReaders(this, 'hoveredLink');
		this.$emit('linkHovered', [link]);
	}

	$mouseMoveAt(sceneX, sceneY) {
		this.$setHoveredLink(this.$linkAtScene(sceneX, sceneY));
	}

	$hoverChanged(hovered) {
		if (!hovered) this.$setHoveredLink('');
	}

	$mousePressAt(sceneX, sceneY) {
		this.$pressedLink = this.$linkAtScene(sceneX, sceneY);
	}

	$mouseClicked() {
		const link = this.$pressedLink;
		this.$pressedLink = '';
		if (link !== '') this.$emit('linkActivated', [link]);
	}

	get $cursorShape() {
		return this.$hoveredLink !== '' ? 13 : 0; // Qt.PointingHandCursor
	}

	$fontInfo() {
		const family = this.$family !== '' ? this.$family : fonts.defaultFamily();
		return fonts.get(family, this.$pixelSize > 0 ? this.$pixelSize : 12, this.$bold, this.$italic);
	}

	// Laid-out size: the implicit size has the padding, the content size does not. Plain text uses the font height; rich text uses the
	// wider line spacing.
	// The sizes of plain text are kept while nothing they are made of changes: a frame paints every text, and its vertical alignment
	// and the bindings to its implicit size read them again and again. The object is shared: callers only read it.
	$metrics() {
		if (this.$text !== '' && this.$kind() !== 'plain') {
			const metrics = this.$richMetrics();
			metrics.implicitWidth += this.$padding('$padL') + this.$padding('$padR');
			metrics.implicitHeight += this.$padding('$padT') + this.$padding('$padB');
			return metrics;
		}
		const family = this.$family !== '' ? this.$family : fonts.defaultFamily();
		const explicit = this.$layoutWidth();
		const heightLimit = this.$heightLimit();
		const pl = this.$padding('$padL');
		const pr = this.$padding('$padR');
		const pt = this.$padding('$padT');
		const pb = this.$padding('$padB');
		const c = this.$mc;
		if (
			c !== null &&
			c.version === fonts.version &&
			c.text === this.$text &&
			c.family === family &&
			c.size === this.$pixelSize &&
			c.bold === this.$bold &&
			c.italic === this.$italic &&
			c.explicit === explicit &&
			c.heightLimit === heightLimit &&
			c.wrap === this.$wrap &&
			c.maxLines === this.$maxLines &&
			c.elide === this.$elide &&
			c.lineHeight === this.$lineHeight &&
			c.pl === pl &&
			c.pr === pr &&
			c.pt === pt &&
			c.pb === pb
		) {
			return c.metrics;
		}
		const metrics = this.$plainMetrics();
		metrics.implicitWidth += pl + pr;
		metrics.implicitHeight += pt + pb;
		this.$mc = {
			version: fonts.version,
			text: this.$text,
			family,
			size: this.$pixelSize,
			bold: this.$bold,
			italic: this.$italic,
			explicit,
			heightLimit,
			wrap: this.$wrap,
			maxLines: this.$maxLines,
			elide: this.$elide,
			lineHeight: this.$lineHeight,
			pl,
			pr,
			pt,
			pb,
			metrics,
		};
		return metrics;
	}

	// An explicit width makes rich text report that width, and a lineHeight other than 1 shortens the implicit height by the extra leading.
	$plainMetrics() {
		const info = this.$fontInfo();
		const rich = false;
		const source = this.$text;
		// The width that the anchors give (`anchors.left` and `anchors.right`) wraps the text like a `width` does.
		const explicit = this.$layoutWidth();
		const wrap = explicit > 0 && wraps(this.$wrap);
		const natural = blockMetrics(info, source, 'none', Infinity);
		const laid = wrap ? blockMetrics(info, source, wrapKind(this.$wrap), explicit) : natural;
		let contentWidth = laid.max;
		if (rich && explicit > 0) contentWidth = Math.max(explicit, laid.max);
		// maximumLineCount and the elision leave out lines or characters. The cut is the one of the layout, which is kept: reading the sizes
		// does not cut again.
		const maxLines = this.$maximumLines();
		let shown = laid.count;
		if (!rich && (laid.count > maxLines || (this.$elides() && explicit > 0 && (laid.count > 1 || laid.max > explicit + ELIDE_SLACK)))) {
			const lay = this.$measure();
			if (lay.truncated) {
				contentWidth = lay.contentWidth;
				shown = lay.lines.length;
			}
		}
		// The implicit size is that of the lines that maximumLineCount leaves, also when the height holds fewer
		let implicitWidth = natural.max;
		if (!wrap && natural.count > maxLines) implicitWidth = Math.max(...natural.lines.slice(0, maxLines).map((line) => textWidth(info, line)));
		const factor = this.$lineHeight > 0 ? this.$lineHeight : 1;
		const step = (rich ? info.lineSpacing : info.lineHeight) * factor;
		const contentHeight = (source === '' ? 1 : shown) * step;
		const allHeight = (source === '' ? 1 : Math.min(laid.count, maxLines)) * step;
		const implicitHeight = rich && explicit > 0 ? contentHeight - Math.floor(this.$pixelSize * (factor - 1)) : allHeight;
		return { implicitWidth, implicitHeight, contentWidth, contentHeight };
	}

	get $implicitWidth() {
		return this.$metrics().implicitWidth;
	}

	get $implicitHeight() {
		return this.$metrics().implicitHeight;
	}

	// The text is painted inside the padding.
	$paint(r, opacity) {
		if (this.$text.length === 0 || this.$pixelSize <= 0) return;
		const left = this.$padding('$padL');
		const top = this.$padding('$padT') + this.$verticalShift();
		r.translate(left, top);
		if (this.$kind() !== 'plain') this.$paintRich(r, opacity);
		else this.$paintPlain(r, opacity);
		r.translate(-left, -top);
	}

	// How far verticalAlignment moves the text down from the top padding: the room that the height leaves under the text, all of it
	// (AlignBottom) or half of it, half rounded up (AlignVCenter). The room is negative for a text higher than the item (measured in Qt).
	$verticalShift() {
		const align = this.$vAlign;
		if ((align & 0xc0) === 0) return 0;
		const free = this.$ah - this.$padding('$padT') - this.$padding('$padB') - this.$metrics().contentHeight;
		return (align & 0x40) !== 0 ? free : Math.floor(free / 2 + 0.5);
	}

	$paintPlain(r, opacity) {
		const lay = this.$measure();
		const info = lay.info;
		const color = r.pack(this.$color, opacity);
		const box = this.$aw > 0 ? Math.max(0, this.$aw - this.$padding('$padL') - this.$padding('$padR')) : lay.width;
		const align = this.$hAlign;
		for (let li = 0; li < lay.lines.length; li++) {
			const baseline = li * info.lineHeight + info.ascent;
			let pen = 0;
			if (align === 2 || align === 'AlignRight') pen = box - lay.widths[li];
			else if (align === 4 || align === 'AlignHCenter' || align === 132 || align === 'AlignCenter') pen = (box - lay.widths[li]) / 2;
			for (const ch of lay.lines[li]) {
				const glyph = info.glyph(ch);
				if (glyph !== null) r.glyph(glyph, pen, baseline, color);
				pen += info.advance(ch);
			}
			const decoX = align === 2 || align === 'AlignRight' ? box - lay.widths[li] : align === 4 || align === 'AlignHCenter' || align === 132 || align === 'AlignCenter' ? (box - lay.widths[li]) / 2 : 0;
			if (this.$underline) r.fillQuad(decoX, li * info.lineHeight + info.underlineY, lay.widths[li], info.lineWidth, color);
			if (this.$strikeout) r.fillQuad(decoX, li * info.lineHeight + info.strikeY, lay.widths[li], info.lineWidth, color);
		}
	}
}

defineProp(
	Text.prototype,
	'text',
	function () {
		return this.$text;
	},
	function (v) {
		v = toStr(v);
		if (this.$text !== v) {
			this.$text = v;
			this.$lay = null;
			this.$update();
		}
	},
	true,
);
defineProp(
	Text.prototype,
	'color',
	function () {
		return colorToString(this.$color);
	},
	function (v) {
		this.$color = toColor(v);
		this.$update();
	},
	true,
);
const WRAP_VALUE = {
	NoWrap: 0, WordWrap: 1, WrapAnywhere: 3, Wrap: 4, WrapAtWordBoundaryOrAnywhere: 4,
};
const ELIDE_VALUE = {
	ElideLeft: 0, ElideRight: 1, ElideMiddle: 2, ElideNone: 3,
};
const toWrapMode = (value) => {
	if (value === undefined || value === null) return 0;
	if (typeof value === 'number') return value;
	return Object.prototype.hasOwnProperty.call(WRAP_VALUE, value) ? WRAP_VALUE[value] : 0;
};
const toElideMode = (value) => {
	if (value === undefined || value === null) return 3;
	if (typeof value === 'number') return value;
	return Object.prototype.hasOwnProperty.call(ELIDE_VALUE, value) ? ELIDE_VALUE[value] : 3;
};
defineField(Text.prototype, 'wrapMode', '$wrap', toWrapMode);
defineField(Text.prototype, 'elide', '$elide', toElideMode);
defineField(Text.prototype, 'maximumLineCount', '$maxLines', (value) => (value === undefined || value === null ? 2147483647 : Math.floor(toFloat(value))));
defineField(Text.prototype, 'horizontalAlignment', '$hAlign', toFloat);
// Qt::Alignment: AlignTop 0x20, AlignBottom 0x40, AlignVCenter 0x80
const toVerticalAlign = (value) => {
	if (value === 'AlignBottom') return 0x40;
	if (value === 'AlignVCenter') return 0x80;
	if (value === 'AlignTop' || value === undefined || value === null) return 0x20;
	return toFloat(value);
};
defineField(Text.prototype, 'verticalAlignment', '$vAlign', toVerticalAlign);
defineField(Text.prototype, 'textFormat', '$format', toTextFormat);
defineField(Text.prototype, 'lineHeight', '$lineHeight', toFloat);
const TEXT_PADDING = [['leftPadding', '$padL'], ['rightPadding', '$padR'], ['topPadding', '$padT'], ['bottomPadding', '$padB']];
// `padding` is the padding of every side that has none of its own
defineProp(
	Text.prototype,
	'padding',
	function () {
		return this.$pad;
	},
	function (value) {
		const v = toFloat(value);
		if (same(this.$pad, v)) return;
		this.$pad = v;
		for (const [name, field] of TEXT_PADDING) {
			if (this[field] === null) markReaders(this, name);
		}
		this.$update();
	},
	true,
);
// The padding of a side; undefined gives it `padding` again (Qt's reset)
for (const [name, field] of TEXT_PADDING) {
	defineProp(
		Text.prototype,
		name,
		function () {
			return this.$padding(field);
		},
		function (value) {
			const v = value === undefined || value === null ? null : toFloat(value);
			if (same(this[field], v)) return;
			this[field] = v;
			this.$update();
		},
		true,
	);
}
// True when the elision or maximumLineCount left out a part of the text.
defineReadOnly(Text.prototype, 'truncated', function () {
	if (this.$text !== '' && this.$kind() !== 'plain') return false;
	const lay = this.$measure();
	return lay.truncated;
});
defineReadOnly(Text.prototype, 'contentWidth', function () {
	return this.$metrics().contentWidth;
});
defineReadOnly(Text.prototype, 'contentHeight', function () {
	return this.$metrics().contentHeight;
});
defineReadOnly(Text.prototype, 'lineCount', function () {
	const kind = this.$text === '' ? 'plain' : this.$kind();
	if (kind === 'rich') return 1; // Qt does not count the lines of a document
	if (kind === 'styled') {
		const lines = this.$richLayout(this.$layoutWidth()).lines;
		return Math.max(1, lines.filter((line) => !line.trailingSynthetic && !line.spacer).length);
	}
	return this.$measure().lines.length;
});
defineField(Text.prototype, 'linkColor', '$linkColor', (value) => colorToString(toColor(value === undefined || value === null ? '#0000ff' : value)));
defineReadOnly(Text.prototype, 'hoveredLink', function () {
	return this.$hoveredLink;
}, undefined, true);

// ----- Canvas -----

export class Canvas extends Item {
	constructor() {
		super();
		this.$typeName = 'Canvas';
		this.$aa = true;
		this.$cmds = [];
		this.$painted = false;
		this.$paintedWidth = -1;
		this.$paintedHeight = -1;
		this.$context = null;
		this.$measureContext = null;
		this.$images = new Map(); // address -> 'loading', 'ready' or 'error'
		this.$pictures = new Map();
		this.$drawWaits = new Set(); // addresses drawImage waits for
		this.$announced = new Set(); // addresses loadImage() was called with: imageLoaded is sent for them
		this.$renderTarget = 0; // Canvas.Image
		this.$renderStrategy = 0; // Canvas.Immediate
		this.$declareSignal('paint', []);
		this.$declareSignal('painted', []);
		this.$declareSignal('imageLoaded', []);
	}

	// The first paint happens while the image is still loading, then imageLoaded is delivered. That is the order Qt logs.
	// The picture is kept for `createPattern(url, ...)`; the engine finds it from the address like the one of an Image.
	loadImage(src) {
		const url = toStr(src);
		const state = this.$images.get(url);
		if (state !== 'ready') this.$announced.add(url);
		if (state === 'ready' || state === 'loading') return;
		this.$images.set(url, 'loading');
		this.$painted = false;
		this.$ensurePainted();
		this.$requestPicture(url);
	}

	// drawImage() of an address that is not loaded: as in Qt the picture shows without a loadImage() call, here one paint later.
	$drawRequest(url) {
		const state = this.$images.get(url);
		if (state === 'ready' || state === 'error') return;
		this.$drawWaits.add(url);
		if (state === 'loading') return;
		this.$images.set(url, 'loading');
		this.$requestPicture(url);
	}

	$requestPicture(url) {
		const canvas = this;
		hooks.loadImage(
			{
				$source: url,
				$directory: canvas.$directory,
				get $destroyed() {
					return canvas.$destroyed === true;
				},
				$setImage(picture, status) {
					if (canvas.$images.get(url) !== 'loading') return;
					if (status === 3) {
						canvas.$images.set(url, 'error');
						canvas.$drawWaits.delete(url);
						return;
					}
					if (picture !== null) canvas.$pictures.set(url, picture);
					canvas.$images.set(url, 'ready');
					if (canvas.$drawWaits.delete(url)) canvas.requestPaint();
					if (canvas.$announced.delete(url)) canvas.$emit('imageLoaded');
				},
			},
			url,
		);
	}

	unloadImage(src) {
		this.$images.delete(toStr(src));
		this.$pictures.delete(toStr(src));
	}

	isImageLoaded(src) {
		return this.$images.get(toStr(src)) === 'ready';
	}

	isImageLoading(src) {
		return this.$images.get(toStr(src)) === 'loading';
	}

	// Inside onPaint this is the recording context. Outside of it (e.g. a hidden canvas used only
	// to measure text) it is a persistent context that draws nothing.
	getContext() {
		if (this.$context !== null) return this.$context;
		if (this.$measureContext === null) this.$measureContext = new CanvasContext(1, 1, null);
		return this.$measureContext;
	}

	requestPaint() {
		this.$painted = false;
		this.$update();
	}

	$ensurePainted() {
		if (this.$painted && this.$paintedWidth === this.$aw && this.$paintedHeight === this.$ah) return;
		this.$painted = true;
		this.$paintedWidth = this.$aw;
		this.$paintedHeight = this.$ah;
		// The textures of the pictures that putImageData drew are not needed any more.
		for (const old of this.$cmds) if (old.k === 'bitmap' && old.page !== null) (this.$stalePages ??= []).push(old.page);
		this.$cmds = [];
		const signal = this.$sigs.get('paint');
		if (signal.handlers.length > 0) {
			this.$context = new CanvasContext(this.$aw, this.$ah, this.$cmds, this.$pictures, (url) => this.$drawRequest(url));
			try {
				this.$emit('paint');
			} finally {
				this.$context.$finish();
				this.$context = null;
			}
		}
	}

	$paint(r, opacity) {
		this.$ensurePainted();
		if (this.$stalePages !== undefined) {
			for (const page of this.$stalePages) r.dropPage(page);
			this.$stalePages = undefined;
		}
		if (this.$cmds.length === 0) return;
		if (this.$cmdsChecked !== this.$cmds) {
			this.$cmdsChecked = this.$cmds;
			this.$exceeds = commandsExceed(this.$cmds, this.$aw, this.$ah);
		}
		// What was drawn beyond the canvas is not shown.
		const token = this.$exceeds ? r.beginClip(this.$aw, this.$ah) : undefined;
		if (token === null) return;
		replayCommands(r, this.$cmds, opacity, this.$aa);
		if (token !== undefined) r.endClip(token);
	}
}

// Canvas.RenderTarget / Canvas.RenderStrategy: an int, or the name as QML allows for enums.
const CANVAS_ENUM_VALUE = { Image: 0, FramebufferObject: 1, Immediate: 0, Threaded: 1, Cooperative: 2 };
function toCanvasEnum(value) {
	if (typeof value === 'number' && Number.isInteger(value) && value >= 0 && value <= 2) return value;
	if (typeof value === 'string' && Object.prototype.hasOwnProperty.call(CANVAS_ENUM_VALUE, value)) return CANVAS_ENUM_VALUE[value];
	throw new QmlError('Cannot assign ' + String(value) + ' to a Canvas enum property');
}

defineField(Canvas.prototype, 'antialiasing', '$aa', toBool);
// Accepted for compatibility: every Canvas renders the same way here.
defineField(Canvas.prototype, 'renderTarget', '$renderTarget', toCanvasEnum);
defineField(Canvas.prototype, 'renderStrategy', '$renderStrategy', toCanvasEnum);
defineReadOnly(Canvas.prototype, 'available', function () {
	return this.$context !== null;
});
defineReadOnly(Canvas.prototype, 'canvasSize', function () {
	const width = this.width;
	const height = this.height;
	return { width, height, toString() { return `QSizeF(${width}, ${height})`; } };
});

// ----- MouseArea -----

export class MouseArea extends Item {
	constructor() {
		super();
		this.$typeName = 'MouseArea';
		this.$containsMouse = false;
		this.$pressed = false;
		this.$hoverEnabled = false;
		this.$preventStealing = false;
		this.$cursorShape = 0; // Qt.ArrowCursor
		this.$buttons = 1;
		this.$acceptedValue = 'LeftButton';
		this.$pressButton = 0;
		this.$mouseX = 0;
		this.$mouseY = 0;
		this.$sceneX = NaN;
		this.$sceneY = NaN;
		this.$mouseDrag = new MouseDrag(this);
		this.$dragFrom = null; // where the button went down, while it is down
		this.$dragStart = null; // where the target was when the drag began
		this.$dragRef = null; // where the pointer was when it went farther than the threshold
		this.$dragged = false;
		this.$holdInterval = 800;
		this.$holdDeadline = 0; // seconds of the engine time at which pressAndHold is sent; 0 when it is not awaited
		this.$held = false;
		this.$wheelPassed = false; // true while a wheel event it did not accept looks for the item below it
		this.$pressRejected = false; // set by $mousePressAt when onPressed left `mouse.accepted` false
		this.$pressPassed = false; // true while a press it rejected looks for the item below it
		this.$declareSignal('clicked', ['mouse']);
		this.$declareSignal('pressed', ['mouse']);
		this.$declareSignal('released', ['mouse']);
		this.$declareSignal('doubleClicked', ['mouse']);
		this.$declareSignal('positionChanged', ['mouse']);
		this.$declareSignal('entered', []);
		this.$declareSignal('exited', []);
		this.$declareSignal('wheel', ['wheel']);
		this.$declareSignal('pressAndHold', ['mouse']);
		this.$declareSignal('canceled', []);
	}

	$mouseEvent() {
		const button = this.$pressButton === 2 ? 'RightButton' : 'LeftButton';
		return { x: this.$mouseX, y: this.$mouseY, button, buttons: button, modifiers: pointerState.modifiers, accepted: true, wasHeld: this.$held, isClick: true };
	}

	get $acceptsMouse() {
		return true;
	}

	$acceptsButton(button) {
		if (this.$pressPassed && button >= 0) return false;
		return button < 0 || (this.$buttons & (button === 2 ? 2 : button === 1 ? 4 : 1)) !== 0;
	}

	// The press was rejected in onPressed: the area is no longer pressed, without `released` or `canceled`.
	$rejectPress() {
		this.$pressRejected = false;
		this.$dragFrom = null;
		if (!this.$pressed) return;
		this.$pressed = false;
		markReaders(this, 'pressed');
		markReaders(this, 'containsPress');
		if (!this.$hoverEnabled && this.$containsMouse) {
			this.$containsMouse = false;
			markReaders(this, 'containsMouse');
			this.$emit('exited', []);
		}
		this.$update();
	}

	// As in Qt the area takes the wheel only when something listens to `wheel`.
	get $acceptsWheel() {
		if (this.$wheelPassed || this.$sigs === null || !itemEnabled(this)) return false;
		const signal = this.$sigs.get('wheel');
		return signal !== undefined && signal.handlers.length > 0;
	}

	// True when a handler left the event accepted.
	$mouseWheel(notches, x, y, horizontalNotches = 0) {
		if (!this.$acceptsWheel) return false;
		const event = { x: x - this.$sx, y: y - this.$sy, angleDelta: { x: horizontalNotches * 120, y: notches * 120 }, pixelDelta: { x: 0, y: 0 }, buttons: 0, modifiers: pointerState.modifiers, inverted: false, accepted: true };
		this.$emit('wheel', [event]);
		return event.accepted;
	}

	$mousePressAt(sceneX, sceneY) {
		this.$trackMouse(sceneX, sceneY, false);
		this.$dragFrom = { x: sceneX, y: sceneY };
		this.$dragStart = null;
		this.$dragRef = null;
		this.$dragged = false;
		this.$held = false;
		this.$holdDeadline = 0;
		const event = this.$mouseEvent();
		this.$emit('pressed', [event]);
		// Qt: `mouse.accepted = false` in onPressed hands the press to the item below (see Scene.pointerDown).
		if (event.accepted === false) {
			this.$pressRejected = true;
			return;
		}
		// As in Qt the wait for a hold starts only when something listens to pressAndHold (and then a hold is no click).
		const hold = this.$sigs === null ? undefined : this.$sigs.get('pressAndHold');
		if (hold !== undefined && hold.handlers.length > 0 && this.$pressed && hooks.watchHold !== null) {
			this.$holdDeadline = hooks.now() + this.$holdInterval / 1000;
			hooks.watchHold(this);
		}
	}

	// The engine calls it when the button has been held for pressAndHoldInterval.
	// Qt (measured): the time runs while the button is down wherever the pointer goes; the hold is sent only if the pointer is in the area then.
	$fireHold() {
		if (!this.$pressed || this.$holdDeadline === 0) return;
		this.$holdDeadline = 0;
		if (this.$mouseX < 0 || this.$mouseY < 0 || this.$mouseX >= this.$aw || this.$mouseY >= this.$ah) return;
		this.$held = true;
		this.$emit('pressAndHold', [this.$mouseEvent()]);
	}

	// True when the press can no longer go on: the area or one of its parents was hidden while the button is down. A disabled area keeps the
	// press and gets its release and click (measured in Qt with QtTest).
	$pressLost() {
		if (!this.$pressed) return false;
		for (let item = this; item !== null; item = item.$parent) {
			if (!item.$visible) return true;
		}
		return false;
	}

	// An area that moves a target by the drag keeps the drag of the pointer: a Flickable below it does not take it (Qt, measured).
	get $dragsTarget() {
		return this.$mouseDrag.$target !== null;
	}

	// The press is taken away (the area was hidden, another item took the drag): `canceled`, and no `released` or `clicked` follow.
	$cancelPress() {
		if (!this.$pressed) return;
		this.$pressed = false;
		this.$held = false;
		this.$holdDeadline = 0;
		this.$dragEnd();
		markReaders(this, 'pressed');
		markReaders(this, 'containsPress');
		if (!this.$hoverEnabled && this.$containsMouse) {
			this.$containsMouse = false;
			markReaders(this, 'containsMouse');
			this.$emit('exited', []);
		}
		this.$update();
		this.$emit('canceled', []);
	}

	$mouseMoveAt(sceneX, sceneY) {
		// Without hoverEnabled, Qt only reports moves while a button is held.
		this.$trackMouse(sceneX, sceneY, this.$pressed || this.$hoverEnabled);
		if (this.$pressed) this.$dragTo(sceneX, sceneY);
	}

	// The target of `drag.target` follows the pointer after it has moved the threshold along an axis that is allowed.
	$dragTo(sceneX, sceneY) {
		const drag = this.$mouseDrag;
		const target = drag.$target;
		if (this.$dragFrom === null || target === null) return;
		if (!drag.$active) {
			// Qt (measured): the move that goes farther than the threshold from the press only takes the pointer as the reference; the drag
			// starts with the next move, and the target follows the pointer from the reference.
			if (this.$dragRef === null) {
				const dx = sceneX - this.$dragFrom.x;
				const dy = sceneY - this.$dragFrom.y;
				const over = ((drag.$axis & 1) !== 0 && Math.abs(dx) > drag.$threshold) || ((drag.$axis & 2) !== 0 && Math.abs(dy) > drag.$threshold);
				if (over) {
					this.$dragRef = { x: sceneX, y: sceneY };
					this.$dragged = true; // the grab is taken: a release now is no click, though the drag has not started
				}
				return;
			}
			this.$dragStart = { x: target.$x, y: target.$y };
			this.$dragged = true;
			drag.$active = true;
			markReaders(this, 'drag.active');
			noteWrite(this, 'drag.active');
		}
		if (this.$dragStart === null || this.$dragRef === null) return;
		const dx = sceneX - this.$dragRef.x;
		const dy = sceneY - this.$dragRef.y;
		if ((drag.$axis & 1) !== 0) target.x = Math.min(Math.max(this.$dragStart.x + dx, drag.$minX), drag.$maxX);
		if ((drag.$axis & 2) !== 0) target.y = Math.min(Math.max(this.$dragStart.y + dy, drag.$minY), drag.$maxY);
	}

	$dragEnd() {
		this.$dragFrom = null;
		this.$dragRef = null;
		this.$dragStart = null;
		if (!this.$mouseDrag.$active) return;
		this.$mouseDrag.$active = false;
		markReaders(this, 'drag.active');
		noteWrite(this, 'drag.active');
	}

	$trackMouse(sceneX, sceneY, notify) {
		const x = sceneX - this.$sx;
		const y = sceneY - this.$sy;
		// The pointer moved if its scene position changed, even when its position inside the area did not: a scrollbar
		// thumb dragged by the pointer moves along with it (the layout catches up on the next frame), and dropping
		// those moves made the drag lag far behind the cursor.
		const moved = sceneX !== this.$sceneX || sceneY !== this.$sceneY;
		this.$sceneX = sceneX;
		this.$sceneY = sceneY;
		if (x !== this.$mouseX || y !== this.$mouseY) {
			this.$mouseX = x;
			this.$mouseY = y;
			this.$update();
			if (notify) this.$emit('positionChanged', [this.$mouseEvent()]);
		} else if (notify && moved) {
			this.$emit('positionChanged', [this.$mouseEvent()]);
		}
	}

	$hoverChanged(hovered) {
		if (!this.$hoverEnabled) return;
		if (this.$containsMouse !== hovered) {
			this.$containsMouse = hovered;
			markReaders(this, 'containsMouse');
			markReaders(this, 'containsPress');
			this.$update();
			this.$emit(hovered ? 'entered' : 'exited', []);
		}
	}

	$pressChanged(pressed) {
		if (this.$pressed !== pressed) {
			this.$pressed = pressed;
			markReaders(this, 'pressed');
			markReaders(this, 'containsPress');
			// Without hoverEnabled, Qt still reports containsMouse while a press is held inside.
			if (!this.$hoverEnabled && this.$containsMouse !== pressed) {
				this.$containsMouse = pressed;
				markReaders(this, 'containsMouse');
				this.$emit(pressed ? 'entered' : 'exited', []);
			}
			this.$update();
			if (!pressed) {
				this.$holdDeadline = 0;
				this.$emit('released', [this.$mouseEvent()]);
				// the drag ends after `released`: its handler may still drop the item (`onReleased: tile.Drag.drop()`)
				this.$dragEnd();
			}
		}
	}

	$mouseClicked() {
		// a press that was held, or that dragged the target, is no click
		if (this.$held || this.$dragged) {
			this.$held = false;
			this.$dragged = false;
			return;
		}
		this.$emit('clicked', [this.$mouseEvent()]);
	}

	$mouseDoubleClicked(button) {
		this.$pressButton = button;
		this.$emit('doubleClicked', [this.$mouseEvent()]);
	}
}

defineReadOnly(MouseArea.prototype, 'containsMouse', function () {
	return this.$containsMouse;
}, undefined, true);
defineReadOnly(MouseArea.prototype, 'pressed', function () {
	return this.$pressed;
}, undefined, true);
// Qt: pressed && containsMouse — used by MovingItem cursorShape and similar bindings.
defineReadOnly(MouseArea.prototype, 'containsPress', function () {
	return this.$pressed && this.$containsMouse;
}, undefined, true);
defineField(MouseArea.prototype, 'hoverEnabled', '$hoverEnabled', toBool);
defineField(MouseArea.prototype, 'preventStealing', '$preventStealing', toBool);
defineReadOnly(
	MouseArea.prototype,
	'drag',
	function () {
		return this.$mouseDrag;
	},
	undefined,
	true,
);
defineField(MouseArea.prototype, 'pressAndHoldInterval', '$holdInterval', (value) => {
	const interval = Number(value);
	return Number.isFinite(interval) && interval >= 0 ? interval : 800;
});
// `Qt.LeftButton | Qt.RightButton` is 0 here (the enumerations are names), which stands for every button.
defineProp(
	MouseArea.prototype,
	'acceptedButtons',
	function () {
		return this.$acceptedValue;
	},
	function (value) {
		this.$acceptedValue = value;
		const bits = { NoButton: 0, LeftButton: 1, RightButton: 2, MiddleButton: 4, AllButtons: 7 };
		if (typeof value === 'string') this.$buttons = value in bits ? bits[value] : 1;
		else this.$buttons = typeof value === 'number' && value !== 0 ? value : 7;
	},
);
defineField(MouseArea.prototype, 'cursorShape', '$cursorShape', (value) => value);
defineReadOnly(MouseArea.prototype, 'mouseX', function () {
	return this.$mouseX;
});
defineReadOnly(MouseArea.prototype, 'mouseY', function () {
	return this.$mouseY;
});

// ----- Drag, DropArea and MouseArea.drag -----

// The drags that are going on (an item with `Drag.active`): what the DropAreas below them are told of, once for every frame and when the drag
// starts, ends or drops.
const activeDrags = new Set();

export function resetDrags() {
	activeDrags.clear();
}

function topOf(item) {
	let top = item;
	while (top.$parent !== null) top = top.$parent;
	return top;
}

// The hot spot of a drag in the scene. A move that the layout has not caught up with yet is taken from the position of the parent.
function dragPoint(drag) {
	const item = drag.$owner;
	const parent = item.$parent;
	const pending = parent !== null && topOf(item).$updateRequested === true;
	const x = pending ? parent.$sx + item.$x : item.$sx;
	const y = pending ? parent.$sy + item.$y : item.$sy;
	return { x: x + drag.$hotSpot.$x, y: y + drag.$hotSpot.$y };
}

function dropAreaAt(item, x, y, drag, skip) {
	if (item === skip || !item.$visible) return null;
	for (let i = item.$children.length - 1; i >= 0; i--) {
		const hit = dropAreaAt(item.$children[i], x, y, drag, skip);
		if (hit !== null) return hit;
	}
	if (item.$isDropArea === true && item.$enabled !== false && x >= item.$sx && y >= item.$sy && x < item.$sx + item.$aw && y < item.$sy + item.$ah && item.$takes(drag.$keys)) return item;
	return null;
}

function dragEvent(drag, area, point, accepted) {
	const keys = drag.$keys.slice();
	return {
		x: point.x - area.$sx,
		y: point.y - area.$sy,
		source: drag.source,
		keys,
		formats: keys,
		supportedActions: drag.$supportedActions,
		proposedAction: drag.$proposedAction,
		action: drag.$proposedAction,
		accepted,
		hasText: false,
		hasHtml: false,
		hasUrls: false,
		hasColor: false,
		text: '',
		html: '',
		urls: [],
		accept() {
			this.accepted = true;
		},
		acceptProposedAction() {
			this.accepted = true;
		},
		getDataAsString() {
			return '';
		},
	};
}

// Tells the areas what the drag did since the last time: it came over one, left it or moved inside it.
function evaluateDrag(drag) {
	const point = dragPoint(drag);
	const area = dropAreaAt(topOf(drag.$owner), point.x, point.y, drag, drag.$owner);
	if (area !== drag.$target) {
		const old = drag.$target;
		drag.$target = area;
		drag.$last = point;
		if (old !== null) old.$leave();
		if (area !== null) area.$enter(dragEvent(drag, area, point, true));
		noteWrite(drag.$owner, 'Drag.target');
		return;
	}
	if (area !== null && (drag.$last.x !== point.x || drag.$last.y !== point.y)) {
		drag.$last = point;
		area.$move(dragEvent(drag, area, point, true));
	}
	drag.$last = point;
}

// One step for every drag that is going on; the scene calls it after the layout of a frame.
export function updateDrags() {
	for (const drag of [...activeDrags]) evaluateDrag(drag);
}

// The hot spot of a drag: `Drag.hotSpot.x`, `Drag.hotSpot.y`.
class DragHotSpot {
	constructor(owner) {
		this.$owner = owner;
		this.$x = 0;
		this.$y = 0;
	}
}
DragHotSpot.prototype.$group = 'Drag.hotSpot';
for (const [name, field] of [['x', '$x'], ['y', '$y']]) {
	defineGroupProp(
		DragHotSpot.prototype,
		'Drag.hotSpot',
		name,
		function () {
			return this[field];
		},
		function (value) {
			this[field] = toFloat(value);
		},
	);
}

// `Drag` attached to an item. `active` starts a drag sequence (the areas under the hot spot are told: entered, positionChanged, exited) and
// ends it, which is a cancel: no drop is sent. `drop()` sends the drop to the area under the hot spot and ends the sequence.
export class DragAttached {
	constructor(item) {
		this.$owner = item;
		this.$active = false;
		this.$hotSpot = new DragHotSpot(item);
		this.$keys = [];
		this.$dragType = 2; // Drag.Internal in Qt is the default of Drag.dragType only for a script; Automatic needs the system
		this.$source = null;
		this.$target = null;
		this.$last = { x: NaN, y: NaN };
		this.$supportedActions = 7; // Qt::CopyAction | MoveAction | LinkAction
		this.$proposedAction = 2; // Qt::MoveAction
		this.$mimeData = {};
	}

	get hotSpot() {
		return this.$hotSpot;
	}

	get target() {
		noteRead(this.$owner, 'Drag.target', true);
		return this.$target;
	}

	$begin() {
		if (this.$active) return;
		this.$active = true;
		activeDrags.add(this);
		markReaders(this.$owner, 'Drag.active');
		noteWrite(this.$owner, 'Drag.active');
		evaluateDrag(this);
	}

	// The drag ends without a drop: the area under it is told that it left.
	cancel() {
		if (!this.$active) return;
		this.$active = false;
		activeDrags.delete(this);
		const area = this.$target;
		this.$target = null;
		if (area !== null) area.$leave();
		markReaders(this.$owner, 'Drag.active');
		noteWrite(this.$owner, 'Drag.active');
		noteWrite(this.$owner, 'Drag.target');
	}

	// Sends the drop to the area under the hot spot and ends the drag; answers the action that the area accepted (Qt.IgnoreAction, 0, when none).
	drop() {
		if (!this.$active) return 0;
		evaluateDrag(this);
		const area = this.$target;
		let action = 0;
		this.$active = false;
		activeDrags.delete(this);
		this.$target = null;
		if (area !== null) {
			const event = dragEvent(this, area, this.$last, false);
			area.$drop(event);
			if (event.accepted) action = event.action;
		}
		markReaders(this.$owner, 'Drag.active');
		noteWrite(this.$owner, 'Drag.active');
		noteWrite(this.$owner, 'Drag.target');
		return action;
	}

	start() {
		this.$begin();
	}
}
DragAttached.prototype.$group = 'Drag';
for (const [name, value] of [['None', 0], ['Automatic', 1], ['Internal', 2], ['XAxis', 1], ['YAxis', 2], ['XAndYAxis', 3]]) {
	Object.defineProperty(DragAttached.prototype, name, { value, enumerable: false });
}
defineGroupProp(
	DragAttached.prototype,
	'Drag',
	'active',
	function () {
		return this.$active;
	},
	function (value) {
		if (toBool(value)) this.$begin();
		else this.cancel();
	},
);
for (const [name, field, coerce] of [
	['dragType', '$dragType', (value) => (typeof value === 'number' ? value : 2)],
	['supportedActions', '$supportedActions', toFloat],
	['proposedAction', '$proposedAction', toFloat],
	['keys', '$keys', (value) => (Array.isArray(value) ? value.map(String) : [])],
	['mimeData', '$mimeData', (value) => value],
	['source', '$source', (value) => value],
]) {
	defineGroupProp(
		DragAttached.prototype,
		'Drag',
		name,
		function () {
			return name === 'source' && this.$source === null ? this.$owner : this[field];
		},
		function (value) {
			this[field] = coerce(value);
		},
	);
}
Object.defineProperty(Item.prototype, 'Drag', {
	get() {
		if (this.$drag === undefined) this.$drag = new DragAttached(this);
		return this.$drag;
	},
	enumerable: true,
	configurable: true,
});

// `DropArea`: takes the items that are dragged over it (an item with `Drag.active`, or the target of a MouseArea.drag that has it). An area with
// `keys` takes the drags that have one of them, an area with no keys takes every drag.
export class DropArea extends Item {
	constructor() {
		super();
		this.$typeName = 'DropArea';
		this.$isDropArea = true;
		this.$keys = [];
		this.$containsDrag = false;
		this.$dragInfo = { source: null, x: 0, y: 0 };
		this.$declareSignal('entered', ['drag']);
		this.$declareSignal('exited', []);
		this.$declareSignal('dropped', ['drop']);
		this.$declareSignal('positionChanged', ['drag']);
	}

	$takes(keys) {
		if (this.$keys.length === 0) return true;
		return keys.some((key) => this.$keys.includes(key));
	}

	$setContains(value) {
		if (this.$containsDrag === value) return;
		this.$containsDrag = value;
		markReaders(this, 'containsDrag');
		this.$update();
	}

	$info(event) {
		this.$dragInfo = { source: event.source, x: event.x, y: event.y };
		markReaders(this, 'drag');
	}

	$enter(event) {
		this.$setContains(true);
		this.$info(event);
		this.$emit('entered', [event]);
	}

	$move(event) {
		this.$info(event);
		this.$emit('positionChanged', [event]);
	}

	$leave() {
		this.$setContains(false);
		this.$emit('exited', []);
	}

	$drop(event) {
		this.$info(event);
		this.$setContains(false);
		this.$emit('dropped', [event]);
	}
}
defineField(DropArea.prototype, 'keys', '$keys', (value) => (Array.isArray(value) ? value.map(String) : []));
defineReadOnly(
	DropArea.prototype,
	'containsDrag',
	function () {
		return this.$containsDrag;
	},
	undefined,
	true,
);
defineReadOnly(
	DropArea.prototype,
	'drag',
	function () {
		return this.$dragInfo;
	},
	undefined,
	true,
);

// `MouseArea.drag`: `drag.target` follows the pointer once it has moved `drag.threshold` along an allowed `drag.axis`, between the minimum and the
// maximum of each axis; `drag.active` tells that it does.
class MouseDrag {
	constructor(owner) {
		this.$owner = owner;
		this.$target = null;
		this.$axis = 3;
		this.$active = false;
		this.$threshold = 10;
		this.$minX = -3.4028234663852886e38; // FLT_MAX, as Qt answers
		this.$maxX = 3.4028234663852886e38;
		this.$minY = -3.4028234663852886e38;
		this.$maxY = 3.4028234663852886e38;
		this.$filterChildren = false;
		this.$smoothed = true;
	}
}
MouseDrag.prototype.$group = 'drag';
for (const [name, field, coerce] of [
	['target', '$target', (value) => (value !== null && typeof value === 'object' ? value : null)],
	['axis', '$axis', (value) => (typeof value === 'number' ? value : 3)],
	['threshold', '$threshold', toFloat],
	['minimumX', '$minX', toFloat],
	['maximumX', '$maxX', toFloat],
	['minimumY', '$minY', toFloat],
	['maximumY', '$maxY', toFloat],
	['filterChildren', '$filterChildren', toBool],
	['smoothed', '$smoothed', toBool],
]) {
	defineGroupProp(
		MouseDrag.prototype,
		'drag',
		name,
		function () {
			return this[field];
		},
		function (value) {
			this[field] = coerce(value);
		},
	);
}
defineGroupProp(
	MouseDrag.prototype,
	'drag',
	'active',
	function () {
		return this.$active;
	},
	function () {
		throw new QmlError("Cannot assign to read-only property 'active'");
	},
);

// ----- Qt Quick Layouts -----

const H_LEFT = 1;
const H_RIGHT = 2;
const H_CENTER = 4;
const V_TOP = 0x20;
const V_BOTTOM = 0x40;
const V_CENTER = 0x80;
const ALIGN_NAME = {
	AlignLeft: H_LEFT,
	AlignRight: H_RIGHT,
	AlignHCenter: H_CENTER,
	AlignJustify: 8,
	AlignTop: V_TOP,
	AlignBottom: V_BOTTOM,
	AlignVCenter: V_CENTER,
	AlignCenter: H_CENTER | V_CENTER,
};

function alignmentBits(value) {
	if (typeof value === 'number') return value;
	if (typeof value === 'string' && ALIGN_NAME[value] !== undefined) return ALIGN_NAME[value];
	return 0;
}

// Unspecified horizontal alignment stays at the start of the cell. Unspecified vertical alignment
// centers in the cell: that is what ColumnLayout does when only AlignRight is set.
function axisPos(start, cell, size, bits, vertical) {
	const flag = vertical ? bits & (V_TOP | V_BOTTOM | V_CENTER) : bits & (H_LEFT | H_RIGHT | H_CENTER | 8);
	// Qt puts the items of a layout on whole pixels: a centred one at the rounded place.
	if (vertical) {
		if (flag & V_BOTTOM) return start + cell - size;
		if (flag & V_CENTER) return Math.round(start + (cell - size) / 2);
		if (flag & V_TOP) return start;
		return Math.round(start + (cell - size) / 2);
	}
	if (flag & H_RIGHT) return start + cell - size;
	if (flag & H_CENTER) return Math.round(start + (cell - size) / 2);
	return start;
}

function layoutOf(item) {
	return item.$lay === undefined ? null : item.$lay;
}

function preferred(item, vertical) {
	const lay = layoutOf(item);
	if (lay !== null) {
		const spec = vertical ? lay.$ph : lay.$pw;
		if (spec === spec) return Math.max(0, spec);
	}
	// A nested RowLayout/ColumnLayout publishes its size only when it is arranged, after its parent layout: work it out here.
	if ((item.$typeName === 'RowLayout' || item.$typeName === 'ColumnLayout') && item instanceof Stack && (vertical ? item.$hSet !== true : item.$wSet !== true)) {
		return linearContent(item, vertical);
	}
	// A size that a layout gave is not what the item asks for: the implicit size is.
	if (item.$fromLayout === true && (vertical ? item.$hSet !== true : item.$wSet !== true)) return Math.max(0, vertical ? item.$effH : item.$effW);
	return Math.max(0, Stack.$size(item, vertical));
}

// The preferred size of a RowLayout/ColumnLayout along an axis: its children one after another, or the largest across.
function linearContent(layout, vertical) {
	const along = layout.$vertical === vertical;
	let size = 0;
	let count = 0;
	for (const child of layout.$children) {
		if (child.$nonVisual || !child.$visible) continue;
		const own = preferred(child, vertical);
		size = along ? size + own : Math.max(size, own);
		count++;
	}
	if (along && count > 1) size += Math.max(0, layout.$spacing) * (count - 1);
	return size;
}

function wantsFill(item, vertical) {
	const lay = layoutOf(item);
	return lay !== null && (vertical ? lay.$fh === true : lay.$fw === true);
}

// A size the user or anchors fixed. 0 means the layout may choose the implicit size.
function explicitSpan(item, vertical) {
	const an = item.$anchors;
	if (an !== null && (vertical ? an.$affectsHeight : an.$affectsWidth)) return vertical ? item.$ah : item.$aw;
	const own = vertical ? item.$h : item.$w;
	return own > 0 ? own : 0;
}

// Writes the readable geometry and reports the changes in x, y, width, height order.
function commitGeometry(item, x, y, w, h) {
	item.$fromLayout = true;
	const writes = [];
	if (item.$x !== x) {
		item.$x = x;
		writes.push('x');
	}
	item.$ax = x;
	if (item.$y !== y) {
		item.$y = y;
		writes.push('y');
	}
	item.$ay = y;
	if (item.$w !== w) {
		item.$w = w;
		writes.push('width');
	}
	item.$aw = w;
	if (item.$h !== h) {
		item.$h = h;
		writes.push('height');
	}
	item.$ah = h;
	for (const name of writes) notifyGeometry(item, name);
}

function commitOwnSize(item, w, h) {
	const an = item.$anchors;
	if (!((an !== null && an.$affectsWidth) || item.$w > 0) && item.$aw !== w) {
		item.$aw = w;
		notifyGeometry(item, 'width');
	}
	if (!((an !== null && an.$affectsHeight) || item.$h > 0) && item.$ah !== h) {
		item.$ah = h;
		notifyGeometry(item, 'height');
	}
}

function commitMany(placed) {
	for (let i = placed.length - 1; i >= 0; i--) {
		const p = placed[i];
		commitGeometry(p.item, p.x, p.y, p.w, p.h);
	}
}

// ColumnLayout / RowLayout. Extra main-axis space goes to fill items. With none, cells grow in
// proportion to the preferred size and each item is aligned inside its cell.
function arrangeLinear(layout, vertical) {
	const items = [];
	for (const child of layout.$children) {
		if (child.$nonVisual || !child.$visible) continue;
		items.push(child);
	}
	const n = items.length;
	const spacing = layout.$spacing > 0 ? layout.$spacing : 0;
	const gaps = n > 1 ? spacing * (n - 1) : 0;
	const prefs = [];
	const crossPrefs = [];
	const fills = [];
	const crossFills = [];
	let cross = 0;
	let prefSum = 0;
	let fillCount = 0;
	for (let i = 0; i < n; i++) {
		prefs.push(preferred(items[i], vertical));
		crossPrefs.push(preferred(items[i], !vertical));
		fills.push(wantsFill(items[i], vertical));
		crossFills.push(wantsFill(items[i], !vertical));
		cross = Math.max(cross, crossPrefs[i]);
		prefSum += prefs[i];
		if (fills[i]) fillCount++;
	}
	const mainExplicit = explicitSpan(layout, vertical);
	const crossExplicit = explicitSpan(layout, !vertical);
	const mainSize = mainExplicit > 0 ? mainExplicit : prefSum + gaps;
	const crossSize = crossExplicit > 0 ? crossExplicit : cross;
	const sizes = prefs.slice();
	const cells = prefs.slice();
	if (fillCount > 0) {
		// The fill items share the room that the others leave, as Qt does: in proportion to their preferred sizes (bounded by
		// Layout.minimum... / maximum...), equally when these are all 0. One that its bounds stop drops out of the sharing.
		const open = fills.slice();
		const low = new Array(n).fill(0);
		const high = new Array(n).fill(Infinity);
		const want = new Array(n).fill(0);
		let room = mainSize - gaps;
		for (let i = 0; i < n; i++) {
			if (!fills[i]) {
				room -= prefs[i];
				continue;
			}
			const lay = layoutOf(items[i]);
			low[i] = lay === null ? 0 : numberOr(vertical ? lay.$minh : lay.$minw, 0);
			high[i] = lay === null ? Infinity : Math.max(low[i], numberOr(vertical ? lay.$maxh : lay.$maxw, Infinity));
			want[i] = Math.min(Math.max(prefs[i], low[i]), high[i]);
		}
		let filling = fillCount;
		for (let round = 0; round < n && filling > 0; round++) {
			let wanted = 0;
			for (let i = 0; i < n; i++) if (open[i]) wanted += want[i];
			const free = Math.max(0, room);
			let clamped = false;
			for (let i = 0; i < n; i++) {
				if (!open[i]) continue;
				const share = wanted > 0 ? (free * want[i]) / wanted : free / filling;
				const size = Math.min(Math.max(share, low[i]), high[i]);
				sizes[i] = size;
				if (size !== share) {
					open[i] = false;
					room -= size;
					filling--;
					clamped = true;
				}
			}
			if (!clamped) break;
		}
		for (let i = 0; i < n; i++) cells[i] = sizes[i];
	} else if (prefSum > 0) {
		const avail = mainSize - gaps;
		for (let i = 0; i < n; i++) cells[i] = (avail * prefs[i]) / prefSum;
	}
	const placed = [];
	let pos = 0;
	for (let i = 0; i < n; i++) {
		const lay = layoutOf(items[i]);
		const bits = alignmentBits(lay === null ? 0 : lay.$align);
		const main = axisPos(pos, cells[i], sizes[i], bits, vertical);
		const crossItem = crossFills[i] ? crossSize : crossPrefs[i];
		const crossAt = axisPos(0, crossSize, crossItem, bits, !vertical);
		placed.push({
			item: items[i],
			x: vertical ? crossAt : main,
			y: vertical ? main : crossAt,
			w: vertical ? crossItem : sizes[i],
			h: vertical ? sizes[i] : crossItem,
		});
		pos += cells[i] + spacing;
	}
	if (vertical) commitOwnSize(layout, crossSize, mainSize);
	else commitOwnSize(layout, mainSize, crossSize);
	const contentW = vertical ? cross : prefSum + gaps;
	const contentH = vertical ? prefSum + gaps : cross;
	if (layout.$contentW !== contentW) {
		layout.$contentW = contentW;
		notifyGeometry(layout, 'implicitWidth');
	}
	if (layout.$contentH !== contentH) {
		layout.$contentH = contentH;
		notifyGeometry(layout, 'implicitHeight');
	}
	commitMany(placed);
	for (const p of placed) {
		if (typeof p.item.$syncTarget === 'function') p.item.$syncTarget();
	}
}

class LayoutAttached {
	constructor(owner) {
		this.$owner = owner;
		this.$pw = NaN;
		this.$ph = NaN;
		this.$minw = NaN;
		this.$minh = NaN;
		this.$maxw = NaN;
		this.$maxh = NaN;
		this.$fw = false;
		this.$fh = false;
		this.$align = 0;
		this.$row = -1;
		this.$col = -1;
		this.$rowSpan = 1;
		this.$colSpan = 1;
		this.$left = 0;
		this.$right = 0;
		this.$top = 0;
		this.$bottom = 0;
		this.$flexAlignSelf = 0;
	}
}

function defineLay(name, field, coerce) {
	Object.defineProperty(LayoutAttached.prototype, name, {
		get() {
			return this[field];
		},
		set(value) {
			if (value instanceof BindingValue) {
				hooks.installBinding(this.$owner, ['Layout', name], value.fn);
				return;
			}
			const v = coerce(value);
			if (!same(this[field], v)) {
				this[field] = v;
				this.$owner.$update();
			}
		},
		enumerable: true,
		configurable: true,
	});
}

defineLay('preferredWidth', '$pw', toFloat);
defineLay('preferredHeight', '$ph', toFloat);
defineLay('minimumWidth', '$minw', toFloat);
defineLay('minimumHeight', '$minh', toFloat);
defineLay('maximumWidth', '$maxw', toFloat);
defineLay('maximumHeight', '$maxh', toFloat);
defineLay('fillWidth', '$fw', toBool);
defineLay('fillHeight', '$fh', toBool);
defineLay('alignment', '$align', alignmentBits);
defineLay('row', '$row', toFloat);
defineLay('column', '$col', toFloat);
defineLay('rowSpan', '$rowSpan', toFloat);
defineLay('columnSpan', '$colSpan', toFloat);
defineLay('leftMargin', '$left', toFloat);
defineLay('rightMargin', '$right', toFloat);
defineLay('topMargin', '$top', toFloat);
defineLay('bottomMargin', '$bottom', toFloat);
// `FlexboxLayout.grow` and the rest: the engine writes them as `Layout.grow`.
defineLay('alignSelf', '$flexAlignSelf', (value) => flexEnum(0)(value));

// ----- GridLayout -----

// Gives the room `extra` (when positive) to the lines (columns or rows) of a GridLayout: to those that fill, else to all in
// proportion to their sizes.
function growLines(sizes, fills, extra) {
	if (!(extra > 0)) return;
	const growing = fills.filter(Boolean).length;
	if (growing > 0) {
		for (let i = 0; i < sizes.length; i++) if (fills[i]) sizes[i] += extra / growing;
		return;
	}
	const total = sizes.reduce((sum, value) => sum + value, 0);
	if (total > 0) for (let i = 0; i < sizes.length; i++) sizes[i] += (extra * sizes[i]) / total;
}

export class GridLayout extends Item {
	constructor() {
		super();
		this.$typeName = 'GridLayout';
		this.$columns = 1;
		// As in Qt: 5 between the columns and between the rows
		this.$columnSpacing = 5;
		this.$rowSpacing = 5;
	}

	$arrange() {
		const items = [];
		let count = 0;
		for (const child of this.$children) {
			if (child.$nonVisual) continue;
			count++;
			if (child.$visible) items.push(child);
		}
		if (count === 0) return;
		const cols = Math.max(1, Math.floor(this.$columns) || 1);
		const colGap = Math.max(0, this.$columnSpacing);
		const rowGap = Math.max(0, this.$rowSpacing);
		const cells = [];
		let col = 0;
		let row = 0;
		for (const item of items) {
			const lay = layoutOf(item);
			const fixed = lay !== null && (lay.$row >= 0 || lay.$col >= 0);
			const r = lay !== null && lay.$row >= 0 ? lay.$row : row;
			const c = lay !== null && lay.$col >= 0 ? lay.$col : col;
			cells.push({ item, r, c });
			if (!fixed) {
				col++;
				if (col >= cols) {
					col = 0;
					row++;
				}
			}
		}
		let rowCount = 1;
		let colCount = cols;
		for (const cell of cells) {
			rowCount = Math.max(rowCount, cell.r + 1);
			colCount = Math.max(colCount, cell.c + 1);
		}
		const colW = Array(colCount).fill(0);
		const rowH = Array(rowCount).fill(0);
		const colFill = Array(colCount).fill(false);
		const rowFill = Array(rowCount).fill(false);
		for (const cell of cells) {
			colW[cell.c] = Math.max(colW[cell.c], preferred(cell.item, false));
			rowH[cell.r] = Math.max(rowH[cell.r], preferred(cell.item, true));
			if (wantsFill(cell.item, false)) colFill[cell.c] = true;
			if (wantsFill(cell.item, true)) rowFill[cell.r] = true;
		}
		const baseW = colW.reduce((sum, value) => sum + value, 0) + colGap * Math.max(0, colCount - 1);
		const baseH = rowH.reduce((sum, value) => sum + value, 0) + rowGap * Math.max(0, rowCount - 1);
		const gridW = explicitSpan(this, false);
		const gridH = explicitSpan(this, true);
		// The room beyond the preferred sizes goes to the columns (rows) that fill; with none, as in Qt, to all of them in
		// proportion to their preferred sizes (the items keep theirs and are aligned in the larger cells).
		growLines(colW, colFill, gridW - baseW);
		growLines(rowH, rowFill, gridH - baseH);
		const placed = [];
		for (const cell of cells) {
			let x = 0;
			for (let i = 0; i < cell.c; i++) x += colW[i] + colGap;
			let y = 0;
			for (let i = 0; i < cell.r; i++) y += rowH[i] + rowGap;
			const lay = layoutOf(cell.item);
			const bits = alignmentBits(lay === null ? 0 : lay.$align);
			const pw = preferred(cell.item, false);
			const ph = preferred(cell.item, true);
			const w = wantsFill(cell.item, false) ? colW[cell.c] : pw;
			const h = wantsFill(cell.item, true) ? rowH[cell.r] : ph;
			// Qt puts the items of a layout on whole pixels.
			placed.push({ item: cell.item, x: Math.round(axisPos(x, colW[cell.c], w, bits, false)), y: Math.round(axisPos(y, rowH[cell.r], h, bits, true)), w, h });
		}
		commitOwnSize(this, gridW > 0 ? gridW : baseW, gridH > 0 ? gridH : baseH);
		commitMany(placed);
	}
}

defineField(GridLayout.prototype, 'columns', '$columns', toFloat);
defineField(GridLayout.prototype, 'columnSpacing', '$columnSpacing', toFloat);
defineField(GridLayout.prototype, 'rowSpacing', '$rowSpacing', toFloat);

// ----- ListView -----

const MAX_POOLED_DELEGATES = 20;
// Delegates the pool holds beyond what the view and its cache buffer can build (rows of other sizes, a row that is half in).
const POOL_SLACK = 4;
const clamp = (v, lo, hi) => Math.min(Math.max(v, lo), hi);

function listViewHorizontal(value) {
	return value === 1 || value === 'Horizontal';
}

// What a delegate reports as its `parent`: the content item of the view (`parent.parent` is the view). The delegates are
// laid out as children of the view itself, so this only stands in for the content item.
class ViewContent extends Item {
	constructor(view) {
		super();
		this.$view = view;
		this.$parent = view;
		this.$nonVisual = true;
	}

	$update() {
		this.$view.$update();
	}

	$visit() {}
}
Object.defineProperty(ViewContent.prototype, '$children', {
	get() {
		const children = this.$view.$children;
		// a scroll bar attached to the view is a child of the view, not of its content
		if (this.$view.$scrollBars === undefined) return children;
		return children.filter((child) => !(child instanceof ScrollBar && child.$attachedTo === this.$view));
	},
	set() {},
});
for (const [name, get] of [
	['$sx', (view) => view.$sx - view.$contentX],
	['$sy', (view) => view.$sy - view.$contentY],
	['$aw', (view) => (view.contentWidth > 0 ? view.contentWidth : view.$aw)],
	['$ah', (view) => (view.contentHeight > 0 ? view.contentHeight : view.$ah)],
]) {
	Object.defineProperty(ViewContent.prototype, name, {
		get() {
			return get(this.$view);
		},
		set() {},
	});
}
for (const [name, get] of [
	['x', (view) => -view.contentX],
	['y', (view) => -view.contentY],
	['width', (view) => (view.contentWidth > 0 ? view.contentWidth : view.width)],
	['height', (view) => (view.contentHeight > 0 ? view.contentHeight : view.height)],
]) {
	defineProp(
		ViewContent.prototype,
		name,
		function () {
			return get(this.$view);
		},
		function () {},
	);
}

// The size of an item that a binding or an anchor gives is not known before the binding has run once: a view that is
// created with such a size is not an empty view yet.
function sizeUnresolved(item) {
	const list = item.$bindings;
	if (list === null || list === undefined) return false;
	for (const binding of list) {
		if (binding.runs === 0 && (binding.key === 'width' || binding.key === 'height' || binding.key.startsWith('anchors'))) return true;
	}
	return false;
}

// ----- Flickable -----

// Qt (measured): the pointer goes farther than this (px) before a drag starts; the content is thrown only above this velocity (px/s),
// and not when the pointer rested for FLICK_IDLE seconds before the release.
const FLICK_DRAG_THRESHOLD = 10;
const FLICK_MIN_VELOCITY = 75;
const FLICK_IDLE = 0.1;

// A viewport onto its children: they are shifted by (-contentX, -contentY). Scrolls with the wheel and by
// dragging an empty part of the viewport (a child that accepts the mouse keeps its own presses); no kinetic flick.
class FlickableContentItem extends Item {
	constructor(view) {
		super();
		this.$flickable = view;
	}

	// The content item moves against the scroll position (read-only here: the Flickable moves it).
	get x() {
		return -this.$flickable.contentX;
	}

	set x(value) {}

	get y() {
		return -this.$flickable.contentY;
	}

	set y(value) {}


	get $implicitWidth() {
		return this.$flickable.$aw;
	}

	get $implicitHeight() {
		return this.$flickable.$ah;
	}
}

export class Flickable extends Item {
	constructor() {
		super();
		this.$typeName = 'Flickable';
		this.$contentX = 0;
		this.$contentY = 0;
		this.$contentW = 0;
		this.$contentH = 0;
		this.$dragFrom = null;
		this.$initFlick();
		this.$initContent();
	}

	// As in Qt the visual children live in contentItem, which is the only entry of `children`. A view (ListView, GridView) keeps
	// its delegates in itself and has no content item of this kind.
	$initContent() {
		this.$content = new FlickableContentItem(this);
		super.$adopt(this.$content);
	}

	// The state of the drag and the flick; a Flickable and the views (ListView, GridView) share it.
	$initFlick() {
		this.$interactive = true;
		this.$flickDeceleration = 1500;
		this.$maximumFlickVelocity = 2500;
		// the press that may become a drag: { x, y, cx, cy, ax, ay, samples, exceeded: [x, y], started: [x, y] }
		this.$press = null;
		// the flick of an axis after the release: null, or { start, from, v (signed, px/s), dur, bound }
		this.$flickAxis = [null, null];
		this.$flags = { dragging: false, flicking: false, moving: false };
		this.$velocity = [0, 0];
		this.$declareSignal('movementStarted', []);
		this.$declareSignal('movementEnded', []);
		this.$declareSignal('flickStarted', []);
		this.$declareSignal('flickEnded', []);
		this.$declareSignal('dragStarted', []);
		this.$declareSignal('dragEnded', []);
	}

	// The scroll range of the axes that the user can drag: [x, y].
	$flickRange() {
		return [this.$maxContentX, this.$maxContentY];
	}

	// The scroll views below the pointer that may take its drag (see Scene.pointerDown).
	get $isFlickView() {
		return true;
	}

	// Sets moving, dragging or flicking and tells those who wait for it.
	$setFlag(name, value) {
		if (this.$flags[name] === value) return;
		this.$flags[name] = value;
		noteWrite(this, name);
		const signal = name + 'Changed';
		if (this.$sigs !== null && this.$sigs.has(signal)) this.$emit(signal, []);
	}

	// Qt (measured with QtTest): `moving` is set by the start of a drag and ends with the drag when nothing flicks on, otherwise with the flick.
	$beginMovement() {
		if (this.$flags.moving) return;
		this.$setFlag('moving', true);
		this.$emit('movementStarted', []);
	}

	$endMovement() {
		if (!this.$flags.moving) return;
		this.$setFlag('moving', false);
		this.$emit('movementEnded', []);
	}

	$setVelocity(x, y) {
		if (this.$velocity[0] !== x) {
			this.$velocity[0] = x;
			noteWrite(this, 'horizontalVelocity');
		}
		if (this.$velocity[1] !== y) {
			this.$velocity[1] = y;
			noteWrite(this, 'verticalVelocity');
		}
	}

	get contentItem() {
		return this.$content;
	}

	// The items declared in a Flickable (and a Repeater, a visual item in Qt, whose delegates share its parent) go to the content item.
	// An item that gets the Flickable as its parent from a script (`parent = flick`, `createObject(flick)`) stays a child of the Flickable.
	$adopt(child, fromScript = false) {
		if (fromScript || child === this.$content || (child.$nonVisual && !(child instanceof Repeater))) super.$adopt(child);
		else this.$content.$adopt(child);
	}

	get $maxContentX() {
		return Math.max(0, this.$contentW - this.$aw);
	}

	get $maxContentY() {
		return Math.max(0, this.$contentH - this.$ah);
	}

	get $ox() {
		return this.$contentX;
	}

	get $oy() {
		return this.$contentY;
	}

	$renderContent(r, opacity) {
		this.$paint(r, opacity);
		let clipToken = null;
		if (this.$clip) {
			clipToken = r.beginClip(this.$aw, this.$ah);
			if (clipToken === null) return;
		}
		const a = r.ma, b = r.mb, c = r.mc, d = r.md, e = r.me, f = r.mf;
		r.translate(-this.$contentX, -this.$contentY);
		const children = this.$childrenByZ();
		for (let i = 0; i < children.length; i++) children[i].$render(r, opacity);
		r.setMatrix(a, b, c, d, e, f);
		this.$paintOverlay(r, opacity);
		if (clipToken !== null) r.endClip(clipToken);
	}

	get $acceptsMouse() {
		return this.$interactive && (this.$maxContentX > 0 || this.$maxContentY > 0);
	}

	get $acceptsWheel() {
		return this.$interactive;
	}

	$mouseWheel(notches, x, y, horizontalNotches = 0) {
		if (!this.$interactive) return false;
		const vertical = wheelAxis(this, 'contentY', this.$contentY, this.$maxContentY, notches);
		const horizontal = wheelAxis(this, 'contentX', this.$contentX, this.$maxContentX, horizontalNotches);
		return vertical || horizontal;
	}

	// True when the press stopped a flick that was running: Qt (measured) keeps that press for the Flickable, the item below does not get it.
	$mousePressAt(sceneX, sceneY) {
		this.$dragFrom = { x: sceneX, y: sceneY, cx: this.$contentX, cy: this.$contentY };
		if (!this.$interactive) return false;
		const stopped = this.$flags.flicking;
		if (stopped) {
			// the content stops, the movement goes on until the release
			this.$flickAxis = [null, null];
			this.$setVelocity(0, 0);
			this.$setFlag('flicking', false);
			this.$emit('flickEnded', []);
		}
		this.$press = { x: sceneX, y: sceneY, cx: this.$contentX, cy: this.$contentY, ax: sceneX, ay: sceneY, samples: [], exceeded: [false, false], started: [false, false] };
		return stopped;
	}

	// Qt (measured with QtTest): the drag of an axis starts at the first move after the one that went farther than 10 px from the press;
	// the content follows the pointer from the place of that move.
	$mouseMoveAt(sceneX, sceneY) {
		const press = this.$press;
		if (press === null || !this.$interactive) return;
		const now = performance.now() / 1000;
		press.samples.push({ t: now, x: sceneX, y: sceneY });
		if (press.samples.length > 12) press.samples.shift();
		const range = this.$flickRange();
		const pointer = [sceneX, sceneY];
		const origin = [press.x, press.y];
		for (let axis = 0; axis < 2; axis++) {
			if (range[axis] <= 0 || press.started[axis]) continue;
			if (press.exceeded[axis]) {
				press.started[axis] = true;
				if (axis === 0) {
					press.ax = sceneX;
					press.cx = this.$contentX;
				} else {
					press.ay = sceneY;
					press.cy = this.$contentY;
				}
				const first = !this.$flags.dragging;
				this.$setFlag('dragging', true);
				this.$beginMovement();
				if (first) this.$emit('dragStarted', []);
			} else if (Math.abs(pointer[axis] - origin[axis]) > FLICK_DRAG_THRESHOLD) {
				press.exceeded[axis] = true;
			}
		}
		if (press.started[0]) this.contentX = clamp(press.cx - (sceneX - press.ax), 0, range[0]);
		if (press.started[1]) this.contentY = clamp(press.cy - (sceneY - press.ay), 0, range[1]);
	}

	$pressChanged(pressed) {
		if (pressed) return;
		this.$dragFrom = null;
		const press = this.$press;
		this.$press = null;
		if (press === null) return;
		if (!this.$flags.dragging) {
			// a press that only stopped a flick: the movement ends with the release
			if (this.$flags.moving && !this.$flags.flicking) this.$endMovement();
			return;
		}
		const now = performance.now() / 1000;
		this.$setFlag('dragging', false);
		this.$emit('dragEnded', []);
		const velocity = [0, 0];
		const samples = press.samples;
		// the pointer that rested for 100 ms or more does not throw the content
		if (samples.length > 1 && now - samples[samples.length - 1].t < FLICK_IDLE) {
			for (let axis = 0; axis < 2; axis++) {
				if (!press.started[axis]) continue;
				let sum = 0;
				let weights = 0;
				for (let i = 1; i < samples.length; i++) {
					const dt = samples[i].t - samples[i - 1].t;
					if (dt <= 0 || samples[samples.length - 1].t - samples[i].t >= FLICK_IDLE) continue;
					const delta = axis === 0 ? samples[i].x - samples[i - 1].x : samples[i].y - samples[i - 1].y;
					sum += i * clamp(-delta / dt, -this.$maximumFlickVelocity, this.$maximumFlickVelocity);
					weights += i;
				}
				velocity[axis] = weights > 0 ? sum / weights : 0;
			}
		}
		if (!this.$startFlick(velocity[0], velocity[1])) this.$endMovement();
	}

	// Starts the flick of the axes whose velocity (px/s of the content) is above 75; true if one runs.
	$startFlick(vx, vy) {
		const velocity = [vx, vy];
		const position = [this.$contentX, this.$contentY];
		const range = this.$flickRange();
		const start = hooks.now();
		let any = false;
		for (let axis = 0; axis < 2; axis++) {
			this.$flickAxis[axis] = null;
			const v = clamp(velocity[axis], -this.$maximumFlickVelocity, this.$maximumFlickVelocity);
			if (Math.abs(v) <= FLICK_MIN_VELOCITY || range[axis] <= 0 || this.$flickDeceleration <= 0) continue;
			const room = v > 0 ? range[axis] - position[axis] : position[axis];
			if (room <= 0) continue;
			// the content stops at its end exactly: Qt keeps the velocity and takes the deceleration that the distance needs
			const free = (v * v) / (2 * this.$flickDeceleration);
			const bound = free > room;
			const dur = bound ? (2 * room) / Math.abs(v) : Math.abs(v) / this.$flickDeceleration;
			this.$flickAxis[axis] = { start, from: position[axis], v, dur, bound };
			any = true;
		}
		if (!any) return false;
		this.$beginMovement();
		this.$setFlag('flicking', true);
		this.$emit('flickStarted', []);
		if (hooks.watchFlick !== null) hooks.watchFlick(this);
		this.$update();
		return true;
	}

	// The engine calls it with every frame while the content runs on; false when it came to rest.
	$flickTick(seconds) {
		let running = false;
		const velocity = [0, 0];
		for (let axis = 0; axis < 2; axis++) {
			const state = this.$flickAxis[axis];
			if (state === null) continue;
			const t = clamp(seconds - state.start, 0, state.dur);
			const speed = Math.abs(state.v);
			const sign = state.v > 0 ? 1 : -1;
			const decel = state.bound ? speed / state.dur : this.$flickDeceleration;
			const travelled = speed * t - (decel * t * t) / 2;
			const target = clamp(state.from + sign * travelled, 0, this.$flickRange()[axis]);
			if (axis === 0) this.contentX = target;
			else this.contentY = target;
			if (t >= state.dur) {
				this.$flickAxis[axis] = null;
			} else {
				running = true;
				velocity[axis] = sign * (speed - decel * t);
			}
		}
		this.$setVelocity(velocity[0], velocity[1]);
		if (running) return true;
		this.$finishFlick();
		return false;
	}

	$finishFlick() {
		this.$flickAxis = [null, null];
		this.$setVelocity(0, 0);
		if (!this.$flags.flicking) return;
		this.$setFlag('flicking', false);
		this.$emit('flickEnded', []);
		this.$endMovement();
	}

	// Qt: the arguments are the velocity of the content (a positive one scrolls towards the start)
	flick(xVelocity, yVelocity) {
		if (this.$flags.flicking) this.cancelFlick();
		this.$startFlick(-toFloat(xVelocity), -toFloat(yVelocity));
	}

	cancelFlick() {
		if (this.$flags.flicking) this.$finishFlick();
	}

	returnToBounds() {
		this.contentX = clamp(this.$contentX, 0, this.$maxContentX);
		this.contentY = clamp(this.$contentY, 0, this.$maxContentY);
	}
}

const POSITION_MODES = ['Beginning', 'Center', 'End', 'Visible', 'Contain'];

// Qt: ListView and GridView are Flickables (QQuickItemView is a QQuickFlickable): the drag, the flick, their signals and properties are
// those of Flickable. The view keeps its delegates in itself and scrolls them by its own layout (contentX, contentY, $arrange).
export class ListView extends Flickable {
	// The readers of `count` run again when the number of rows is not the one they last read.
	$announceCount() {
		if (this.$seenCount === undefined) return;
		const count = this.$rowCount;
		if (count === this.$seenCount) return;
		this.$seenCount = count;
		markReaders(this, 'count');
	}

	// The delegates are the children of the view itself.
	get contentItem() {
		return this.$viewContent !== undefined ? this.$viewContent : (this.$viewContent = new ViewContent(this));
	}

	constructor() {
		super();
		this.$typeName = 'ListView';
		this.$isFocusScope = true;
		this.$clip = true;
		this.$model = 0;
		// Qt starts at -1; assigning a non-empty model selects row 0 (see $syncCurrentIndex).
		this.$currentIndex = -1;
		this.$spacing = 0;
		this.$orientation = 2; // Qt.Vertical
		this.$contentX = 0;
		this.$contentY = 0;
		// The scroll offset of the last layout: the delegates are placed in the content, as in Qt, and the view shifts them by it
		// when drawing and finding the item under a point ($ox / $oy).
		this.$bakedX = 0;
		this.$bakedY = 0;
		this.$rowHeight = 0;
		this.$builtModel = undefined;
		this.$modelReplaced = false;
		this.$builtVersion = -1;
		this.$builtCount = -1;
		this.$builtRows = null; // the row objects of the model when the delegates were made (ListModel, TreeItemModel)
		this.$delegates = new Map();
		this.$reuseItems = false;
		this.$cacheBuffer = 0; // how far past the view (px) the delegates stay built
		this.$pool = []; // delegates kept for reuse (`reuseItems: true`), detached from the children
		this.$extents = []; // measured width (horizontal) / height (vertical) per index for variable-size rows
		this.$extentSum = 0; // sum of the measured extents, so the content length does not visit every row
		this.$extentCount = 0; // rows with a measured extent
		this.$oddExtents = 0; // measured rows whose extent differs from $rowHeight; 0 means uniform rows
		this.$arranging = false; // re-entrancy guard: binding refresh during reuse must not nest $arrange
		this.createDelegate = null; // (index) => Item | null
		this.releaseDelegate = null; // (item) => void
		this.rebindDelegate = null; // (item, index) => void: points a pooled delegate at another row
		this.poolDelegate = null; // (item) => void: a delegate was put into the pool
	}

	get $horizontal() {
		return listViewHorizontal(this.$orientation);
	}

	// A pooled delegate for reuse, attached to the view again; null if the pool is empty.
	$takePooled(index) {
		const pool = this.$pool;
		if (pool.length === 0) return null;
		let at = pool.length - 1;
		// After a replaced model the delegate that showed the same data goes to the row: what it remembers stays true of it
		// (a row that was moved keeps its delegate). Rows that no delegate showed take the others in order.
		if (index !== undefined && pool.some((pooled) => pooled.$showed !== undefined)) {
			const row = rowsOf(this.$model)?.[index];
			if (row !== undefined) {
				const signature = rowSignature(row, 0);
				for (let i = pool.length - 1; i >= 0; i--) {
					if (pool[i].$showed !== signature) continue;
					at = i;
					break;
				}
			}
		}
		const item = at === pool.length - 1 ? pool.pop() : pool.splice(at, 1)[0];
		item.$showed = undefined;
		item.$parent = this;
		item.$visible = true;
		markReaders(item, 'visible');
		if (this.$children.indexOf(item) < 0) this.$children.push(item);
		zEpoch++;
		this.$update();
		return item;
	}

	// The most delegates the view can have built at a time: a jump moves all of them to the pool, so a pool that is larger would
	// never be used up. Infinity while the size of the view is not known.
	$poolLimit() {
		const span = this.$horizontal ? this.$aw : this.$ah;
		if (!(span > 0)) return Infinity;
		const extent = this.$extentCount > 0 ? this.$extentSum / this.$extentCount : this.$rowHeight > 0 ? this.$rowHeight : 40;
		const step = Math.max(1, extent + Math.max(0, this.$spacing));
		return Math.ceil((span + 2 * Math.max(0, this.$cacheBuffer)) / step) + POOL_SLACK;
	}

	// Destroys the delegates of the pool that the view cannot use (the model got smaller, the view shrank), the oldest first.
	$trimPool() {
		const limit = this.$poolLimit();
		while (this.$pool.length > limit) {
			const item = this.$pool.shift();
			if (this.releaseDelegate !== null) this.releaseDelegate(item);
			item.$destroy();
		}
	}

	// Destroys the pooled delegates.
	$drainPool() {
		const pool = this.$pool;
		this.$pool = [];
		for (const item of pool) {
			if (this.releaseDelegate !== null) this.releaseDelegate(item);
			item.$destroy();
		}
	}

	$destroy() {
		lazyViews.delete(this);
		for (const item of this.$pool) item.$destroy();
		this.$pool = [];
		super.$destroy();
	}

	get $rowCount() {
		return modelCount(this.$model);
	}

	get $rowStep() {
		return this.$rowHeight + Math.max(0, this.$spacing);
	}

	// Main-axis size of the delegate at `index` (width if horizontal, height if vertical).
	// Measured items update `$extents`; off-screen rows fall back to the last known size or the probe.
	$extentAt(index) {
		const item = this.$delegates.get(index);
		if (item !== undefined) {
			const size = this.$horizontal
				? item.$w > 0
					? item.$w
					: item.$aw > 0
						? item.$aw
						: 0
				: item.$h > 0
					? item.$h
					: item.$ah > 0
						? item.$ah
						: 0;
			if (size > 0) {
				this.$recordExtent(index, size);
				return size;
			}
			// A delegate that was laid out and was given the size 0 takes no space, like in Qt: a row that a binding hides
			// with `height: 0` (a closed branch of a tree). A delegate that has no size of its own (or was not laid out
			// yet) is not measured: the rows count as the first one.
			if (!Number.isNaN(item.$lh) && (this.$horizontal ? item.$wSet === true : item.$hSet === true)) {
				this.$recordExtent(index, 0);
				return 0;
			}
		}
		const remembered = this.$extents[index];
		if (remembered >= 0) return remembered;
		return this.$rowHeight > 0 ? this.$rowHeight : 40;
	}

	$recordExtent(index, size) {
		const previous = this.$extents[index];
		if (previous === size) return;
		const base = this.$rowHeight;
		if (previous === undefined) {
			this.$extentCount++;
		} else {
			this.$extentSum -= previous;
			if (previous !== base) this.$oddExtents--;
		}
		this.$extentSum += size;
		if (size !== base) this.$oddExtents++;
		this.$extents[index] = size;
	}

	$resetExtents() {
		this.$rowHeight = 0;
		this.$extents = [];
		this.$extentSum = 0;
		this.$extentCount = 0;
		this.$oddExtents = 0;
	}

	// Rows never measured count as $rowHeight; the live delegates are re-measured so a size that changed
	// since the last arrange is reflected at once.
	get $contentLength() {
		const count = this.$rowCount;
		if (count <= 0) return 0;
		for (const index of this.$delegates.keys()) this.$extentAt(index);
		const base = this.$rowHeight > 0 ? this.$rowHeight : 40;
		const measured = Math.min(this.$extentCount, count);
		return this.$extentSum + (count - measured) * base + Math.max(0, count - 1) * Math.max(0, this.$spacing);
	}

	// A content size that was assigned (a table sets the sum of the widths of its columns) is the scroll range of its axis, the same
	// that `contentWidth` reports. The length measured from the delegates stays for the rest: it keeps the sizes that the
	// delegates had when they were built, and these are out of date once a column was resized while they were not.
	get $maxContentX() {
		const set = this.$contentWidthSet;
		return Math.max(0, (set !== undefined && set >= 0 ? set : this.$contentLength) - this.$aw);
	}

	get $maxContentY() {
		const set = this.$contentHeightSet;
		return Math.max(0, (set !== undefined && set >= 0 ? set : this.$contentLength) - this.$ah);
	}

	get $acceptsWheel() {
		return true;
	}

	// The delegates are the children of the view, a content item does not exist.
	$initContent() {}

	$adopt(child, fromScript = false) {
		Item.prototype.$adopt.call(this, child, fromScript);
	}

	// The scroll offset of the last layout, not the contentX / contentY of now: a scroll moves the delegates at the next layout.
	get $ox() {
		return this.$bakedX;
	}

	get $oy() {
		return this.$bakedY;
	}

	// Like Qt (FxViewItem::setVisible culls a delegate), a delegate that is wholly outside of the view, one of the cache buffer, is not drawn.
	$renderContent(r, opacity) {
		this.$paint(r, opacity);
		let clipToken = null;
		if (this.$clip) {
			clipToken = r.beginClip(this.$aw, this.$ah);
			if (clipToken === null) return;
		}
		const ox = this.$bakedX;
		const oy = this.$bakedY;
		const w = this.$aw + ox;
		const h = this.$ah + oy;
		const stamp = ++cullStamp;
		for (const delegate of this.$delegates.values()) {
			if (delegate.$ax >= w || delegate.$ay >= h || delegate.$ax + delegate.$aw <= ox || delegate.$ay + delegate.$ah <= oy) delegate.$culledAt = stamp;
		}
		const a = r.ma, b = r.mb, c = r.mc, d = r.md, e = r.me, f = r.mf;
		r.translate(-ox, -oy);
		const children = this.$childrenByZ();
		for (let i = 0; i < children.length; i++) {
			const child = children[i];
			if (child.$culledAt !== stamp) child.$render(r, opacity);
		}
		r.setMatrix(a, b, c, d, e, f);
		this.$paintOverlay(r, opacity);
		if (clipToken !== null) r.endClip(clipToken);
	}

	// A list is dragged along its own axis only.
	$flickRange() {
		return this.$horizontal ? [this.$maxContentX, 0] : [0, this.$maxContentY];
	}

	get $isFlickView() {
		return true;
	}

	get $acceptsMouse() {
		if (!this.$interactive || !itemEnabled(this)) return false;
		const range = this.$flickRange();
		return range[0] > 0 || range[1] > 0;
	}

	// The place of a row along the main axis: { pos, size }.
	$indexSpan(index) {
		const spacing = Math.max(0, this.$spacing);
		if (this.$oddExtents === 0) {
			const base = this.$rowHeight > 0 ? this.$rowHeight : 40;
			return { pos: index * (base + spacing), size: base };
		}
		let pos = 0;
		for (let i = 0; i < index; i++) pos += this.$extentAt(i) + spacing;
		return { pos, size: this.$extentAt(index) };
	}

	// ListView.Beginning, Center, End, Visible, Contain (Qt, measured): the view moves so that the row is there; Visible and Contain
	// move it as little as possible (Visible only when no part of the row shows); the position stays inside the content.
	positionViewAtIndex(index, mode) {
		// the enum of the engine is the name of the value (ListView.Contain is 'Contain'), Qt's is its number
		if (typeof mode === 'string') mode = POSITION_MODES.indexOf(mode);
		index = toFloat(index);
		if (!(index >= 0 && index < this.$rowCount)) return;
		const { pos, size } = this.$indexSpan(Math.floor(index));
		const horizontal = this.$horizontal;
		const view = horizontal ? this.$aw : this.$ah;
		const current = horizontal ? this.$contentX : this.$contentY;
		const max = horizontal ? this.$maxContentX : this.$maxContentY;
		let target = current;
		if (mode === 0) target = pos;
		else if (mode === 1) target = pos + size / 2 - view / 2;
		else if (mode === 2) target = pos + size - view;
		else if (mode === 3 && (pos + size <= current || pos >= current + view)) target = pos < current ? pos : pos + size - view;
		else if (mode === 4) target = pos < current ? pos : pos + size > current + view ? pos + size - view : current;
		this.$scrollTo(clamp(target, 0, max));
	}

	positionViewAtBeginning() {
		this.$scrollTo(0);
	}

	positionViewAtEnd() {
		this.$scrollTo(this.$horizontal ? this.$maxContentX : this.$maxContentY);
	}

	$scrollTo(value) {
		if (this.$horizontal) this.contentX = value;
		else this.contentY = value;
	}

	// A list scrolls along its own axis only: a vertical wheel does not move a horizontal list (Qt).
	$mouseWheel(notches, x, y, horizontalNotches = 0) {
		if (this.$horizontal) return wheelAxis(this, 'contentX', this.$contentX, this.$maxContentX, horizontalNotches);
		return wheelAxis(this, 'contentY', this.$contentY, this.$maxContentY, notches);
	}

	// What the delegates show, noted while the model that is about to be replaced is still there (see $takePooled)
	$noteShown() {
		const rows = this.$builtRows;
		if (rows === null) return;
		for (const [index, item] of this.$delegates) {
			if (rows[index] !== undefined) item.$showed = rowSignature(rows[index], 0);
		}
	}

	// A copy of the row objects of the model, or null if it has none that can be told apart.
	$modelRows() {
		const model = this.$model;
		return model instanceof ListModel || (model instanceof TreeItemModel && model.$wrapped !== true) ? model.$rows.slice() : null;
	}

	// Another model: as in Qt the delegates and the pool are destroyed, but with `reuseItems` the delegates are handed on in order (a
	// table that gets a new page of rows stays fast). A delegate keeps the state of the row it showed before: ListView_035 differs from Qt.
	$dropForReplacedModel() {
		if (!this.$modelReplaced) return;
		this.$modelReplaced = false;
		// With reuseItems the delegates stay and go to the rows of the new model, the first to the first (Qt makes them anew)
		if (this.$reuseItems && this.rebindDelegate !== null) return;
		this.$builtModel = undefined;
		for (const [index, item] of [...this.$delegates]) {
			this.$delegates.delete(index);
			if (this.releaseDelegate !== null) this.releaseDelegate(item);
			this.$removeChild(item);
		}
		this.$drainPool();
	}

	// The delegates whose row is still in the model, with the new index of the row: a Map(index -> delegate). They are
	// taken out of `$delegates`. Empty if the model is another one or its rows cannot be told apart.
	$rowsThatStay() {
		const stay = new Map();
		const before = this.$builtRows;
		const rows = this.$builtModel === this.$model ? this.$modelRows() : null;
		if (before === null || rows === null || this.rebindDelegate === null) return stay;
		const position = new Map();
		for (let i = 0; i < rows.length; i++) position.set(rows[i], i);
		for (const [index, item] of [...this.$delegates]) {
			const now = position.get(before[index]);
			if (now === undefined || stay.has(now)) continue;
			stay.set(now, item);
			this.$delegates.delete(index);
		}
		return stay;
	}

	$releaseWhere(keep) {
		// The pool holds as many delegates as the view can build: a jump to another place reuses all of them, instead of building
		// the rows of the cache buffer anew (a row that is made costs several times as much as one that is rebound).
		const limit = this.$poolLimit();
		const capacity = Number.isFinite(limit) ? limit : Math.max(MAX_POOLED_DELEGATES, this.$delegates.size);
		// the last row first: the pool hands the delegates out from its end, so the first row gets the first delegate again
		for (const [index, item] of [...this.$delegates].reverse()) {
			if (keep(index)) continue;
			this.$delegates.delete(index);
			if (this.$reuseItems && this.rebindDelegate !== null && this.$pool.length < capacity) {
				const at = this.$children.indexOf(item);
				if (at >= 0) this.$children.splice(at, 1);
				zEpoch++;
				item.$parent = this;
				item.$visible = false;
				markReaders(item, 'visible');
				this.$pool.push(item);
				if (this.poolDelegate !== null) this.poolDelegate(item);
				this.$update();
				continue;
			}
			if (this.releaseDelegate !== null) this.releaseDelegate(item);
			this.$removeChild(item);
		}
	}

	// Creates the delegates of the visible rows and removes the others.
	// A script that changes the model over and over and reads a size in between (the address tree closes a branch row by row) asks
	// for a layout with each read. As in Qt, where a list is laid out when the frame polishes, a list that has been built is
	// arranged for a changed model in the next frame, not in each of these layouts.
	$deferArrange() {
		if (!forcedLayout || this.$builtModel === undefined || this.$delegates.size === 0) return false;
		if (this.$builtModel === this.$model && this.$builtVersion === modelVersion(this.$model) && this.$builtCount === this.$rowCount) return false;
		this.$update();
		return true;
	}

	$arrange() {
		if (this.$arranging) return;
		if (this.$deferArrange()) return;
		this.$arranging = true;
		try {
			this.$arrangeBody();
			this.$trimPool();
			this.$syncDelegateChildren();
		} finally {
			this.$arranging = false;
		}
	}

	// Only active delegates belong under the view, and the scroll bars attached to it (`ScrollBar.vertical`). Pool entries stay parented
	// but off `$children`.
	$syncDelegateChildren() {
		const live = new Set(this.$delegates.values());
		const children = this.$children;
		for (let i = children.length - 1; i >= 0; i--) {
			const child = children[i];
			if (!live.has(child) && !(child instanceof ScrollBar && child.$attachedTo === this)) children.splice(i, 1);
			zEpoch++;
		}
	}

	$arrangeBody() {
		if (!this.$reuseItems && this.$pool.length > 0) this.$drainPool();
		const dynamic = this.delegate;
		if (dynamic instanceof ComponentItem && dynamic !== this.$dynamicDelegate) {
			// `delegate: someComponent`: set at run time, not as an inline object.
			this.$dynamicDelegate = dynamic;
			if (hooks.setupDelegate !== undefined && hooks.setupDelegate(this, dynamic)) this.$builtModel = undefined;
		}
		this.$dropForReplacedModel();
		const count = this.$rowCount;
		const version = modelVersion(this.$model);
		watchModel(this);
		this.$announceCount();
		if (this.$builtModel !== this.$model || this.$builtVersion !== version || this.$builtCount !== count) {
			// The model changed: the delegates are created again. The old current item does not log a focus loss.
			this.$scopeFocus = null;
			// Like in Qt a delegate stays with its row when rows are inserted or removed: its `index` changes. Otherwise
			// the delegate of a row that a handler is working on (it inserted the children of the row) becomes another row
			// from the pool in the middle of the handler, and `model.index` changes under it.
			const stay = this.$rowsThatStay();
			this.$releaseWhere(() => false);
			for (const [index, item] of stay) {
				this.$delegates.set(index, item);
				this.rebindDelegate(item, index);
			}
			this.$resetExtents();
			this.$builtModel = this.$model;
			this.$builtVersion = version;
			this.$builtCount = count;
			this.$builtRows = this.$modelRows();
		}
		if (this.createDelegate === null || count === 0) {
			this.$releaseWhere(() => false);
			this.$syncCurrentIndex(0);
			return;
		}
		this.$syncCurrentIndex(count);

		const horizontal = this.$horizontal;
		if (this.$rowHeight <= 0) {
			// The first row may have its delegate already (a model change keeps the delegates of the rows that stay and measures again).
			const probe = this.$delegates.get(0) || this.createDelegate(0);
			if (probe === null) {
				this.createDelegate = null;
				return;
			}
			// Prefer the explicit size binding; fall back to the laid-out size after create. Reading the size works out a binding.
			if (horizontal) probe.width;
			else probe.height;
			const extent = horizontal
				? probe.$w > 0
					? probe.$w
					: probe.$aw
				: probe.$h > 0
					? probe.$h
					: probe.$ah;
			this.$rowHeight = extent > 0 ? extent : 40;
			// Reading the size can lay the view out and build the delegate of the first row again: the one that is replaced is released.
			const other = this.$delegates.get(0);
			if (other !== undefined && other !== probe) {
				if (this.releaseDelegate !== null) this.releaseDelegate(other);
				this.$removeChild(other);
			}
			this.$delegates.set(0, probe);
			this.$extentAt(0);
		}

		// A view that has no size holds no delegate (Qt makes one to learn the size of a row and drops it).
		if (this.$aw <= 0 && this.$ah <= 0 && this.$w <= 0 && this.$h <= 0 && !sizeUnresolved(this)) {
			this.$releaseWhere(() => false);
			return;
		}
		const maxOffset = horizontal ? this.$maxContentX : this.$maxContentY;
		const offset = clamp(horizontal ? this.$contentX : this.$contentY, 0, maxOffset);
		if (horizontal) {
			if (offset !== this.$contentX) this.contentX = offset;
		} else if (offset !== this.$contentY) {
			this.contentY = offset;
		}

		const spacing = Math.max(0, this.$spacing);
		const viewSpan = horizontal ? this.$aw : this.$ah;
		// Like in Qt the delegates within the cache buffer stay built, so a header of a table keeps the widths of all its columns
		// while it scrolls instead of handing a delegate over to another column.
		const buffer = Math.max(0, this.$cacheBuffer);
		const lowEdge = Math.max(0, offset - buffer);
		const highEdge = offset + viewSpan + buffer;
		let pos = 0;
		let first = 0;
		if (this.$oddExtents === 0) {
			// Every measured row has the probe's size: the first row is a division, not a walk over 100k rows.
			const step = this.$rowHeight + spacing;
			first = Math.max(0, Math.min(count - 1, Math.floor(lowEdge / step)));
			pos = first * step;
			while (first > 0 && pos > lowEdge) {
				first--;
				pos -= step;
			}
		}
		while (first < count - 1 && pos + this.$extentAt(first) + spacing <= lowEdge) {
			pos += this.$extentAt(first) + spacing;
			first++;
		}
		let last = first;
		let end = pos;
		while (last < count - 1 && end < highEdge) {
			end += this.$extentAt(last) + spacing;
			last++;
		}

		// A row of no size in front of the view keeps its delegate: it may get its size later (the header cell of a table is 0 wide until the
		// table has measured its columns), and a delegate that was released has its size remembered as 0 and is never asked again.
		const firstInView = first;
		let keep = first;
		while (keep > 0 && this.$delegates.has(keep - 1) && this.$extentAt(keep - 1) === 0) keep--;
		this.$releaseWhere((index) => index >= keep && index <= last);
		// The rows of the view are built at once. The rows of the cache buffer are built from the view outwards, as much as fits
		// in the time of a frame (Qt builds them in the background): a jump of the scroll bar then costs the rows that are seen,
		// not all the rows of the buffer.
		let wanted = highEdge;
		if (buffer > 0) {
			let viewFirst = -1;
			let viewLast = first - 1;
			let at = pos;
			for (let i = first; i <= last; i++) {
				const ext = this.$extentAt(i);
				if (viewFirst < 0 && at + ext > offset) viewFirst = i;
				if (at < offset + viewSpan) viewLast = i;
				at += ext + spacing;
			}
			if (viewFirst < 0) viewFirst = last;
			if (viewLast < viewFirst) viewLast = viewFirst;
			if (this.$lazyFrame !== frameNumber) {
				this.$lazyFrame = frameNumber;
				this.$lazySpent = 0;
			}
			const make = (i) => {
				if (this.$delegates.has(i)) return true;
				const delegate = this.createDelegate(i);
				if (delegate === null) {
					this.createDelegate = null;
					return false;
				}
				this.$delegates.set(i, delegate);
				return true;
			};
			let ok = true;
			for (let i = viewFirst; i <= viewLast && ok; i++) ok = make(i);
			let before = viewFirst - 1;
			let after = viewLast + 1;
			while (ok && (before >= first || after <= last)) {
				// The rows that are built stay, whatever is left of the budget of the frame.
				while (after <= last && this.$delegates.has(after)) after++;
				while (before >= first && this.$delegates.has(before)) before--;
				if (before < first && after > last) break;
				if (this.$lazySpent >= LAZY_BUILD_ROWS) break;
				if (after <= last) {
					ok = make(after++);
					this.$lazySpent++;
				}
				if (ok && before >= first) {
					ok = make(before--);
					this.$lazySpent++;
				}
			}
			if (before >= first || after <= last) {
				// Built from the view outwards: the rows that are left are built in the next frames.
				const builtFirst = Math.max(first, before + 1);
				for (let i = first; i < builtFirst; i++) pos += this.$extentAt(i) + spacing;
				first = builtFirst;
				last = Math.min(last, after - 1);
				wanted = offset + viewSpan;
				this.$releaseWhere((index) => (index >= first || (index >= keep && index < firstInView)) && index <= last);
				lazyViews.add(this);
			}
		} else {
			for (let i = first; i <= last; i++) {
				if (this.$delegates.has(i)) continue;
				const delegate = this.createDelegate(i);
				if (delegate === null) {
					this.createDelegate = null;
					break;
				}
				this.$delegates.set(i, delegate);
			}
		}

		// Newly created delegates may have real sizes — grow the window if the estimate was short.
		while (last < count - 1) {
			let span = 0;
			for (let i = first; i <= last; i++) span += this.$extentAt(i) + (i < last ? spacing : 0);
			if (pos + span >= wanted) break;
			last++;
			if (this.$delegates.has(last)) continue;
			const delegate = this.createDelegate(last);
			if (delegate === null) {
				this.createDelegate = null;
				last--;
				break;
			}
			this.$delegates.set(last, delegate);
		}

		let cursor = pos;
		this.$bakedX = horizontal ? offset : this.$contentX;
		this.$bakedY = horizontal ? 0 : offset;
		for (let i = first; i <= last; i++) {
			const item = this.$delegates.get(i);
			if (item === undefined) continue;
			const ext = this.$extentAt(i);
			if (horizontal) {
				item.$x = cursor;
				item.$y = 0;
				item.$ax = item.$x;
				item.$ay = item.$y;
				item.$aw = ext;
				item.$ah = this.$ah;
			} else {
				// A list that is wider than its view (a table with `contentWidth`) moves its rows with `contentX`; a row is as wide
				// as it says, the view's width if it does not say.
				item.$x = 0;
				item.$y = cursor;
				item.$ax = item.$x;
				item.$ay = item.$y;
				item.$aw = item.$w > 0 ? item.$w : this.$aw;
				item.$ah = ext;
			}
			cursor += ext + spacing;
		}
		this.$focusCurrent();
	}

	itemAtIndex(index) {
		const i = Math.trunc(Number(index));
		if (!Number.isFinite(i) || i < 0) return null;
		const item = this.$delegates.get(i);
		return item === undefined ? null : item;
	}

	// The index of the delegate at the point (x, y) of the content, -1 when none of the delegates that are made is there (as in Qt,
	// a row that is not made is not found).
	indexAt(x, y) {
		const px = Number(x);
		const py = Number(y);
		for (const [index, item] of this.$delegates) {
			if (!item.$visible) continue;
			if (this.$holdsPoint(index, item, px, py)) return index;
		}
		return -1;
	}

	itemAt(x, y) {
		const index = this.indexAt(x, y);
		return index < 0 ? null : this.itemAtIndex(index);
	}

	// Is the point of the content inside the delegate? A list looks at the delegate itself.
	$holdsPoint(index, item, x, y) {
		return x >= item.$ax && x < item.$ax + item.$aw && y >= item.$ay && y < item.$ay + item.$ah;
	}

	// Qt: a non-empty model with no current selects 0; an explicit currentIndex (e.g. `currentIndex: 1`
	// before the model is ready) must survive empty intermediate arranges — do not force -1 on count 0.
	$syncCurrentIndex(count) {
		if (count <= 0) return;
		if (this.$currentIndex < 0) this.$currentIndex = 0;
		else if (this.$currentIndex >= count) this.$currentIndex = count - 1;
	}

	// The current delegate is the focused item of the view, without taking the window's focus.
	$focusCurrent() {
		const index = this.$currentIndex;
		if (!(index >= 0)) return;
		const current = this.$delegates.get(index);
		if (current !== undefined && !current.$focus) {
			current.focus = true;
			// The first current item notifies twice; later rebuilds notify once.
			if (this.$announcedCurrent !== true) {
				this.$announcedCurrent = true;
				emitFocus(current);
			}
		}
	}
}

defineProp(
	ListView.prototype,
	'model',
	function () {
		return this.$model;
	},
	function (v) {
		if (v !== this.$model) {
			if (this.$builtModel !== undefined && this.$reuseItems) this.$noteShown();
			this.$model = v;
			if (this.$builtModel !== undefined) this.$modelReplaced = true;
			this.$update();
			markReaders(this, 'count');
			if (!this.$constructing && !layingOut) this.$arrange();
		}
	},
	true,
);
defineField(ListView.prototype, 'spacing', '$spacing', toFloat);
defineField(ListView.prototype, 'reuseItems', '$reuseItems', toBool);
defineField(ListView.prototype, 'cacheBuffer', '$cacheBuffer', toFloat);
defineProp(
	ListView.prototype,
	'currentIndex',
	function () {
		return this.$currentIndex;
	},
	function (value) {
		const n = Math.trunc(Number(value));
		this.$currentIndex = Number.isFinite(n) ? n : -1;
	},
);
function defineListContent(name, field) {
	defineProp(
		ListView.prototype,
		name,
		function () {
			return this[field];
		},
		function (value) {
			const v = toFloat(value);
			if (this[field] === v) return;
			this[field] = v;
			this.$update();
			if (hooks.changed !== null && this.$chg !== undefined) hooks.changed(this, name);
			if (!this.$constructing && !layingOut) this.$arrange();
		},
	);
}
defineListContent('contentX', '$contentX');
defineListContent('contentY', '$contentY');
defineProp(
	ListView.prototype,
	'orientation',
	function () {
		return this.$orientation;
	},
	function (value) {
		const next = value === 'Horizontal' || value === 1 ? 1 : value === 'Vertical' || value === 2 ? 2 : value;
		if (next === this.$orientation) return;
		this.$orientation = next;
		this.$resetExtents();
		this.$update();
		if (!this.$constructing && !layingOut) this.$arrange();
	},
);
// `count` follows the rows of the model: a change is announced when the model tells the view of it (notifyViews), when another model is
// given, and when the view arranges its rows; the bindings that read it are not run again on every change of any model.
defineReadOnly(
	ListView.prototype,
	'count',
	function () {
		const count = this.$rowCount;
		this.$seenCount = count;
		return count;
	},
	"Cannot assign to read-only property 'count'",
	true,
);
defineProp(
	ListView.prototype,
	'contentHeight',
	function () {
		if (this.$contentHeightSet !== undefined) return this.$contentHeightSet;
		// Qt keeps the cross-axis content size at -1 (unset) for ListView.
		return this.$horizontal ? -1 : this.$contentLength;
	},
	function (v) {
		this.$contentHeightSet = toFloat(v);
	},
);
defineProp(
	ListView.prototype,
	'contentWidth',
	function () {
		if (this.$contentWidthSet !== undefined) return this.$contentWidthSet;
		return this.$horizontal ? this.$contentLength : -1;
	},
	function (v) {
		this.$contentWidthSet = toFloat(v);
	},
);
defineReadOnly(ListView.prototype, 'originX', function () {
	return 0;
});
defineReadOnly(ListView.prototype, 'originY', function () {
	return 0;
});
ListView.prototype.forceLayout = function () {
	this.$arrange();
};

// Cells in row-major order. `columns` is how many cell widths fit in the view.
// As for a Flickable in Qt, the visual children of a view live in its contentItem, which is the only entry of `children`: the delegate of
// row i is `view.children[0].children[i]` (InputView of ImtCore sets the parameters of a row that way). The engine keeps the delegates in
// the view itself, ViewContent stands in for the contentItem.
const itemChildren = Object.getOwnPropertyDescriptor(Item.prototype, 'children');
defineProp(
	ListView.prototype,
	'children',
	function () {
		if (this.$childrenList === undefined) this.$childrenList = [this.contentItem];
		return this.$childrenList;
	},
	function (list) {
		itemChildren.set.call(this, list);
	},
	true,
);

export class GridView extends ListView {
	constructor() {
		super();
		this.$typeName = 'GridView';
		this.$cellWidth = 100;
		this.$cellHeight = 100;
		this.$currentIndex = 0;
		this.$gridFlow = 0; // GridView.FlowLeftToRight; 2: FlowTopToBottom, the grid scrolls sideways
	}

	get $horizontal() {
		return this.$gridFlow === 2;
	}

	// The grid scrolls along its flow only, unless a content size was assigned.
	get $maxContentX() {
		const set = this.$contentWidthSet;
		if (set !== undefined && set >= 0) return Math.max(0, set - this.$aw);
		return this.$horizontal ? Math.max(0, this.$contentLength - this.$aw) : 0;
	}

	get $maxContentY() {
		const set = this.$contentHeightSet;
		if (set !== undefined && set >= 0) return Math.max(0, set - this.$ah);
		return this.$horizontal ? 0 : Math.max(0, this.$contentLength - this.$ah);
	}

	// The size of a line of cells along the scrolling axis: a row, or a column of a grid that flows top to bottom.
	get $lineSize() {
		return this.$horizontal ? this.$cellWidth : this.$cellHeight;
	}

	// The scroll range counts the lines of the grid (the cells in a line share one), not one row of a list for each cell.
	get $contentLength() {
		const cols = this.$columns();
		return cols > 0 ? Math.ceil(this.$rowCount / cols) * this.$lineSize : 0;
	}

	$poolLimit() {
		const span = this.$horizontal ? this.$aw : this.$ah;
		if (!(span > 0) || !(this.$lineSize > 0)) return Infinity;
		const rows = Math.ceil((span + 2 * Math.max(0, this.$cacheBuffer)) / this.$lineSize) + 2;
		return rows * this.$columns();
	}

	// The cells in a line: the columns of a row, or the rows of a column of a grid that flows top to bottom.
	$columns() {
		const horizontal = this.$horizontal;
		const cell = (horizontal ? this.$cellHeight : this.$cellWidth) > 0 ? (horizontal ? this.$cellHeight : this.$cellWidth) : 1;
		const span = horizontal ? (this.$ah > 0 ? this.$ah : this.$h) : this.$aw > 0 ? this.$aw : this.$w;
		return Math.max(1, Math.floor(span / cell));
	}

	// Only the rows of the grid that are in the view and in the cache buffer have delegates; the others are pooled (`reuseItems`) or
	// destroyed, so a page of 500 cards builds as many as the view shows, not 500.
	$arrange() {
		if (this.$arranging) return;
		if (this.$deferArrange()) return;
		this.$arranging = true;
		try {
			this.$arrangeGrid();
			this.$trimPool();
			this.$syncDelegateChildren();
		} finally {
			this.$arranging = false;
		}
	}

	$arrangeGrid() {
		if (!this.$reuseItems && this.$pool.length > 0) this.$drainPool();
		const dynamic = this.delegate;
		if (dynamic instanceof ComponentItem && dynamic !== this.$dynamicDelegate) {
			this.$dynamicDelegate = dynamic;
			if (hooks.setupDelegate !== undefined && hooks.setupDelegate(this, dynamic)) this.$builtModel = undefined;
		}
		this.$dropForReplacedModel();
		const count = this.$rowCount;
		const version = modelVersion(this.$model);
		watchModel(this);
		this.$announceCount();
		if (this.$builtModel !== this.$model || this.$builtVersion !== version || this.$builtCount !== count) {
			this.$releaseWhere(() => false);
			this.$builtModel = this.$model;
			this.$builtVersion = version;
			this.$builtCount = count;
		}
		if (this.createDelegate === null || count === 0) {
			this.$releaseWhere(() => false);
			return;
		}
		// A grid that has no size holds no delegate either; as in Qt one is made once and dropped.
		if (this.$aw <= 0 && this.$ah <= 0 && this.$w <= 0 && this.$h <= 0 && !sizeUnresolved(this)) {
			if (this.$probed !== true) {
				this.$probed = true;
				const probe = this.createDelegate(0);
				if (probe !== null) this.$delegates.set(0, probe);
			}
			this.$releaseWhere(() => false);
			return;
		}
		const cols = this.$columns();
		const cw = this.$cellWidth;
		const ch = this.$cellHeight;
		const horizontal = this.$horizontal;
		const line = this.$lineSize;
		const rows = Math.ceil(count / cols);
		const offset = line > 0 ? clamp(horizontal ? this.$contentX : this.$contentY, 0, horizontal ? this.$maxContentX : this.$maxContentY) : 0;
		if (horizontal ? offset !== this.$contentX : offset !== this.$contentY) {
			if (horizontal) this.contentX = offset;
			else this.contentY = offset;
		}
		this.$bakedX = horizontal ? offset : 0;
		this.$bakedY = horizontal ? 0 : offset;
		const viewSpan = horizontal ? this.$aw : this.$ah;
		const buffer = Math.max(0, this.$cacheBuffer);
		// The lines of the grid that the view and the cache buffer reach, as the indexes of their first and last cell.
		let first = 0;
		let last = count - 1;
		let viewFirst = 0;
		let viewLast = count - 1;
		if (line > 0) {
			// As in Qt a line that only touches the range with its edge is built too.
			const rowFrom = (y) => clamp(Math.ceil(y / line) - 1, 0, rows - 1);
			const rowTo = (y) => clamp(Math.floor(y / line), 0, rows - 1);
			first = rowFrom(offset - buffer) * cols;
			last = Math.min(count - 1, (rowTo(offset + viewSpan + buffer) + 1) * cols - 1);
			viewFirst = rowFrom(offset) * cols;
			viewLast = Math.min(count - 1, (rowTo(offset + viewSpan) + 1) * cols - 1);
		}
		this.$releaseWhere((index) => index >= first && index <= last);
		const make = (i) => {
			if (this.$delegates.has(i)) return true;
			const delegate = this.createDelegate(i);
			if (delegate === null) {
				this.createDelegate = null;
				return false;
			}
			this.$delegates.set(i, delegate);
			return true;
		};
		// The cells of the view are built at once; those of the cache buffer from the view outwards, a few in a frame (as in a list).
		if (this.$lazyFrame !== frameNumber) {
			this.$lazyFrame = frameNumber;
			this.$lazySpent = 0;
		}
		let ok = true;
		for (let i = viewFirst; i <= viewLast && ok; i++) ok = make(i);
		let before = viewFirst - 1;
		let after = viewLast + 1;
		while (ok && (before >= first || after <= last)) {
			while (after <= last && this.$delegates.has(after)) after++;
			while (before >= first && this.$delegates.has(before)) before--;
			if (before < first && after > last) break;
			if (this.$lazySpent >= LAZY_BUILD_ROWS) break;
			if (after <= last) {
				ok = make(after++);
				this.$lazySpent++;
			}
			if (ok && before >= first) {
				ok = make(before--);
				this.$lazySpent++;
			}
		}
		if (before >= first || after <= last) {
			// What is left is built in the next frames; the cells that are built and joined to the view stay.
			first = Math.max(first, before + 1);
			last = Math.min(last, after - 1);
			this.$releaseWhere((index) => index >= first && index <= last);
			lazyViews.add(this);
		}
		for (const [index, item] of this.$delegates) {
			const lane = index % cols;
			const along = Math.floor(index / cols);
			const x = horizontal ? along * cw : lane * cw;
			const y = horizontal ? lane * ch : along * ch;
			const an = item.$anchors;
			// Delegates may pin themselves with anchors (GridExtendingBaseDelegate shifts rows
			// below an open panel via topMargin). Anchors win over the grid slot, as in Qt.
			if (an !== null && (an.$affectsX || an.$affectsY)) {
				item.$state = 0;
				item.$resolve();
				if (an.$affectsX) {
					item.$x = item.$ax;
				} else {
					item.$x = x;
					item.$ax = x;
				}
				if (an.$affectsY) {
					item.$y = item.$ay;
				} else {
					item.$y = y;
					item.$ay = y;
				}
			} else {
				item.$x = x;
				item.$y = y;
				item.$ax = x;
				item.$ay = y;
			}
		}
	}

	// A grid looks at the cell of the delegate, as Qt does.
	$holdsPoint(index, item, x, y) {
		const cols = this.$columns();
		const lane = index % cols;
		const along = Math.floor(index / cols);
		const left = (this.$horizontal ? along : lane) * this.$cellWidth;
		const top = (this.$horizontal ? lane : along) * this.$cellHeight;
		return x >= left && x < left + this.$cellWidth && y >= top && y < top + this.$cellHeight;
	}

	// A grid places a cell by the line that holds it.
	$indexSpan(index) {
		return { pos: Math.floor(index / this.$columns()) * this.$lineSize, size: this.$lineSize };
	}
}

defineField(GridView.prototype, 'cellWidth', '$cellWidth', toFloat);
defineField(GridView.prototype, 'cellHeight', '$cellHeight', toFloat);
defineField(GridView.prototype, 'flow', '$gridFlow', (value) => (value === 2 || value === 'FlowTopToBottom' ? 2 : 0));
defineProp(
	GridView.prototype,
	'currentIndex',
	function () {
		return this.$currentIndex;
	},
	function (value) {
		const n = Math.trunc(Number(value));
		this.$currentIndex = Number.isFinite(n) ? n : 0;
	},
);
defineProp(
	GridView.prototype,
	'contentWidth',
	function () {
		if (this.$contentWidthSet !== undefined) return this.$contentWidthSet;
		// Qt keeps the cross-axis content size at -1 for a vertical GridView.
		return this.$horizontal ? this.$contentLength : -1;
	},
	function (v) {
		this.$contentWidthSet = toFloat(v);
	},
);
defineProp(
	GridView.prototype,
	'contentHeight',
	function () {
		if (this.$contentHeightSet !== undefined) return this.$contentHeightSet;
		return this.$horizontal ? -1 : this.$contentLength;
	},
	function (v) {
		this.$contentHeightSet = toFloat(v);
	},
);

// ----- ScrollBar -----

const MIN_THUMB_HEIGHT = 24;

// A scroll bar of a Flickable (a ListView, a GridView): it follows the content position of its `target` and scrolls it when dragged.
// Placed anywhere with `target`, or attached as in Qt Quick Controls (`ScrollBar.vertical: ScrollBar {}` written in the Flickable): then
// it is a child of the Flickable itself (not of its content), lies along the right edge (the bottom edge for `ScrollBar.horizontal`)
// above the content, and does not scroll with it. `policy`: AsNeeded (shown while the content is larger than the view), AlwaysOff,
// AlwaysOn.
export class ScrollBar extends Item {
	constructor() {
		super();
		this.$typeName = 'ScrollBar';
		this.$target = null;
		this.$dragging = false;
		this.$orientation = 2; // Qt.Vertical
		this.$policy = 0; // ScrollBar.AsNeeded
		this.$attachedTo = null; // the Flickable that has it as ScrollBar.vertical / ScrollBar.horizontal
	}

	get $horizontal() {
		return this.$orientation === 1;
	}

	get $flick() {
		const target = this.$target;
		return target instanceof Flickable && !target.$destroyed ? target : null;
	}

	get $range() {
		const flick = this.$flick;
		if (flick === null) return 0;
		return this.$horizontal ? flick.$maxContentX : flick.$maxContentY;
	}

	get $scrollable() {
		return this.$range > 0;
	}

	get $length() {
		return this.$horizontal ? this.$aw : this.$ah;
	}

	// The part of the content that is seen (0..1) and where it starts (0..1 - size), as `size` and `position` of Qt.
	get $sizeRatio() {
		const flick = this.$flick;
		if (flick === null) return 1;
		const view = this.$horizontal ? flick.$aw : flick.$ah;
		const max = this.$range;
		return view + max > 0 ? view / (view + max) : 1;
	}

	get $positionRatio() {
		const flick = this.$flick;
		const max = this.$range;
		if (flick === null || max <= 0) return 0;
		const content = this.$horizontal ? flick.$contentX : flick.$contentY;
		return clamp(content / max, 0, 1) * (1 - this.$sizeRatio);
	}

	get $thumbLength() {
		const length = this.$length;
		return Math.min(Math.max(length * this.$sizeRatio, MIN_THUMB_HEIGHT), length);
	}

	// As thick as the bar of the Basic style, no length of its own.
	get $implicitWidth() {
		return this.$horizontal ? 0 : 10;
	}

	get $implicitHeight() {
		return this.$horizontal ? 10 : 0;
	}

	get $acceptsMouse() {
		return this.$policy !== 1 && this.$scrollable;
	}

	// The Flickable under the bar does not take the drag of the bar (see Scene.pointerDown).
	get $keepsMouseGrab() {
		return true;
	}

	// An attached bar keeps its place while the Flickable scrolls its children: the content offset is added back.
	$resolveH() {
		const resolving = this.$state === 0;
		super.$resolveH();
		const owner = this.$attachedTo;
		if (resolving && owner !== null && owner === this.$parent) this.$ax += owner.$ox;
	}

	$resolve() {
		const resolving = this.$state === 0 || this.$state === 4;
		super.$resolve();
		const owner = this.$attachedTo;
		if (resolving && owner !== null && owner === this.$parent) this.$ay += owner.$oy;
	}

	$mousePressAt(sceneX, sceneY) {
		this.$dragging = true;
		this.$dragTo(sceneX, sceneY);
		this.$update();
	}

	$mouseMoveAt(sceneX, sceneY) {
		if (this.$dragging) this.$dragTo(sceneX, sceneY);
	}

	$pressChanged(pressed) {
		if (!pressed && this.$dragging) {
			this.$dragging = false;
			noteWrite(this, 'pressed');
			this.$update();
		}
	}

	// The middle of the thumb goes to the pointer.
	$dragTo(sceneX, sceneY) {
		const flick = this.$flick;
		if (flick === null || !this.$scrollable) return;
		const thumb = this.$thumbLength;
		const travel = this.$length - thumb;
		if (travel <= 0) return;
		const pointer = this.$horizontal ? sceneX - this.$sx : sceneY - this.$sy;
		const ratio = clamp((pointer - thumb / 2) / travel, 0, 1);
		flick.cancelFlick();
		if (this.$horizontal) flick.contentX = ratio * flick.$maxContentX;
		else flick.contentY = ratio * flick.$maxContentY;
	}

	$paint(r, opacity) {
		if (this.$policy === 1 || (this.$policy === 0 && !this.$scrollable)) return;
		const thumb = this.$thumbLength;
		const travel = this.$length - thumb;
		const size = this.$sizeRatio;
		const at = size < 1 ? (this.$positionRatio / (1 - size)) * travel : 0;
		r.fillQuad(0, 0, this.$aw, this.$ah, r.packRgba(255, 255, 255, 0.08 * opacity));
		const color = r.packRgba(255, 255, 255, (this.$dragging ? 0.6 : 0.35) * opacity);
		if (this.$horizontal) r.fillQuad(at, 1, thumb, this.$ah - 2, color);
		else r.fillQuad(1, at, this.$aw - 2, thumb, color);
	}
}

defineProp(
	ScrollBar.prototype,
	'target',
	function () {
		return this.$target;
	},
	function (v) {
		if (v !== this.$target) {
			this.$target = v || null;
			this.$update();
		}
	},
);
defineProp(
	ScrollBar.prototype,
	'orientation',
	function () {
		return this.$orientation;
	},
	function (v) {
		const orientation = toFloat(v) === 1 ? 1 : 2;
		if (orientation !== this.$orientation) {
			this.$orientation = orientation;
			this.$update();
		}
	},
);
defineProp(
	ScrollBar.prototype,
	'policy',
	function () {
		return this.$policy;
	},
	function (v) {
		const policy = Math.trunc(toFloat(v));
		this.$policy = policy === 1 || policy === 2 ? policy : 0;
		this.$update();
	},
);
// The reads go through the target, so a binding of `position` follows the scrolling.
function scrollBarRead(bar) {
	const flick = bar.$flick;
	if (flick === null) return;
	noteRead(flick, bar.$horizontal ? 'contentX' : 'contentY');
	noteRead(flick, bar.$horizontal ? 'contentWidth' : 'contentHeight');
	noteRead(flick, bar.$horizontal ? 'width' : 'height');
}
for (const [name, get] of [
	['position', (bar) => bar.$positionRatio],
	['visualPosition', (bar) => bar.$positionRatio],
	['size', (bar) => bar.$sizeRatio],
	['visualSize', (bar) => bar.$sizeRatio],
	['pressed', (bar) => bar.$dragging],
	['active', (bar) => bar.$dragging],
	['horizontal', (bar) => bar.$horizontal],
	['vertical', (bar) => !bar.$horizontal],
]) {
	defineReadOnly(ScrollBar.prototype, name, function () {
		scrollBarRead(this);
		return get(this);
	});
}

// `ScrollBar.vertical: ScrollBar {}` and `ScrollBar.horizontal` attached to a Flickable (any item may have them; they do something on a
// Flickable). The bar becomes a child of the Flickable itself, anchored along its edge.
class ScrollBarAttached {
	constructor(owner) {
		this.$owner = owner;
		this.$vertical = null;
		this.$horizontal = null;
	}

	$attach(bar, orientation) {
		const owner = this.$owner;
		if (!(bar instanceof ScrollBar)) return null;
		bar.$attachedTo = owner;
		bar.orientation = orientation;
		bar.target = owner;
		if (bar.$parent !== owner) {
			const old = bar.$parent;
			if (old !== null) {
				const at = old.$children.indexOf(bar);
				if (at >= 0) old.$children.splice(at, 1);
				zEpoch++;
				old.$update();
			}
			Item.prototype.$adopt.call(owner, bar); // the Flickable, not its content item
		}
		// A child now: released with the children, not as an object of a property as well.
		if (owner.$owned !== undefined) {
			const at = owner.$owned.indexOf(bar);
			if (at >= 0) owner.$owned.splice(at, 1);
		}
		const anchors = bar.anchors;
		if (orientation === 1) {
			anchors.left = owner.left;
			anchors.right = owner.right;
			anchors.bottom = owner.bottom;
		} else {
			anchors.top = owner.top;
			anchors.bottom = owner.bottom;
			anchors.right = owner.right;
		}
		if (bar.$z === 0) bar.z = 1e6; // above the delegates, which a view makes later
		bar.$update();
		return bar;
	}
}
ScrollBarAttached.prototype.$group = 'ScrollBar';
for (const [name, value] of [['AsNeeded', 0], ['AlwaysOff', 1], ['AlwaysOn', 2], ['NoSnap', 0], ['SnapAlways', 1], ['SnapOnRelease', 2]]) {
	Object.defineProperty(ScrollBarAttached.prototype, name, { value, enumerable: false });
}
for (const [name, field, orientation] of [['vertical', '$vertical', 2], ['horizontal', '$horizontal', 1]]) {
	defineGroupProp(
		ScrollBarAttached.prototype,
		'ScrollBar',
		name,
		function () {
			const bar = this[field];
			return bar !== null && !bar.$destroyed ? bar : null;
		},
		function (value) {
			this[field] = this.$attach(value, orientation);
		},
	);
}
Object.defineProperty(Item.prototype, 'ScrollBar', {
	get() {
		if (this.$scrollBars === undefined) this.$scrollBars = new ScrollBarAttached(this);
		return this.$scrollBars;
	},
	enumerable: true,
	configurable: true,
});

// ----- FontLoader -----

export class FontLoader extends Item {
	constructor() {
		super();
		this.$typeName = 'FontLoader';
		this.$nonVisual = true;
		this.$source = '';
		this.$name = '';
		this.$status = 'Null';
	}
}

defineProp(
	FontLoader.prototype,
	'source',
	function () {
		return this.$source;
	},
	function (v) {
		v = toStr(v);
		this.$source = v;
		hooks.loadFont(this, v);
		this.$update();
	},
);
defineReadOnly(FontLoader.prototype, 'name', function () {
	return this.$name;
});
defineReadOnly(FontLoader.prototype, 'status', function () {
	return this.$status;
});

// ----- Image -----

const IMAGE_FILL = { Stretch: 0, PreserveAspectFit: 1, PreserveAspectCrop: 2, Tile: 3, TileVertically: 4, TileHorizontally: 5, Pad: 6 };

export class ImageItem extends Item {
	constructor() {
		super();
		this.$typeName = 'Image';
		this.$source = '';
		this.$fillMode = 0;
		this.$hAlign = 4;
		this.$vAlign = 128;
		this.$img = null;
		this.$status = 0;
		this.$page = null;
		this.$pageKey = '';
		this.$sourceSize = new SourceSize(this);
	}

	$setImage(img, status) {
		this.$img = img;
		this.$status = status;
		this.$page = null;
		this.$pageKey = '';
		// what a picture of the size it has makes of `sourceSize` and of the implicit size
		markReaders(this, 'sourceSize.width');
		markReaders(this, 'sourceSize.height');
		this.$update();
	}

	// The size of the picture as it was loaded.
	get $rawWidth() {
		return this.$img === null ? 0 : this.$img.naturalWidth || this.$img.width || 0;
	}

	get $rawHeight() {
		return this.$img === null ? 0 : this.$img.naturalHeight || this.$img.height || 0;
	}

	// The size Qt loads the picture at for `sourceSize` (measured in Qt 6.11, test/qt-measure/image). Both sides of the request unset: the size of the picture.
	// A picture made of pixels is only made smaller: one side asked for keeps the proportions, both sides fit the picture into the box, with
	// PreserveAspectFit or PreserveAspectCrop the picture covers the box (and may be made larger). A vector picture (.svg) is made to the size asked for:
	// both sides are exactly the box, one side keeps the proportions.
	$loadedSize() {
		const nw = this.$rawWidth;
		const nh = this.$rawHeight;
		const rw = this.$sourceSize.$w;
		const rh = this.$sourceSize.$h;
		if (nw <= 0 || nh <= 0 || (rw <= 0 && rh <= 0)) return { w: nw, h: nh };
		const vector = /\.svgz?(?:[?#]|$)/i.test(this.$source);
		const cover = this.$fillMode === 1 || this.$fillMode === 2;
		let w;
		let h;
		if (rw > 0 && rh > 0) {
			if (cover) {
				const scale = Math.max(rw / nw, rh / nh);
				w = nw * scale;
				h = nh * scale;
			} else if (vector) {
				w = rw;
				h = rh;
			} else {
				const scale = Math.min(rw / nw, rh / nh, 1);
				w = nw * scale;
				h = nh * scale;
			}
		} else {
			let scale = rw > 0 ? rw / nw : rh / nh;
			if (!vector) scale = Math.min(scale, 1);
			w = nw * scale;
			h = nh * scale;
		}
		return { w: Math.max(1, Math.round(w)), h: Math.max(1, Math.round(h)) };
	}

	get $naturalWidth() {
		return this.$loadedSize().w;
	}

	get $naturalHeight() {
		return this.$loadedSize().h;
	}

	get $implicitWidth() {
		return this.$naturalWidth;
	}

	get $implicitHeight() {
		return this.$naturalHeight;
	}

	// The painted rectangle (local coordinates) and the part of the picture it shows (0..1).
	$fit() {
		const w = this.$aw;
		const h = this.$ah;
		const nw = this.$naturalWidth || w;
		const nh = this.$naturalHeight || h;
		const fit = { x: 0, y: 0, w, h, u0: 0, v0: 0, u1: 1, v1: 1 };
		if (nw <= 0 || nh <= 0) return fit;
		switch (this.$fillMode) {
			case 1: {
				const s = Math.min(w / nw, h / nh);
				fit.w = nw * s;
				fit.h = nh * s;
				fit.x = (w - fit.w) / 2;
				fit.y = (h - fit.h) / 2;
				break;
			}
			case 2: {
				const s = Math.max(w / nw, h / nh);
				const su = w / (nw * s);
				const sv = h / (nh * s);
				fit.u0 = (1 - su) / 2;
				fit.u1 = fit.u0 + su;
				fit.v0 = (1 - sv) / 2;
				fit.v1 = fit.v0 + sv;
				break;
			}
			case 6:
				fit.w = nw;
				fit.h = nh;
				fit.x = (w - nw) / 2;
				fit.y = (h - nh) / 2;
				break;
			default:
		}
		return fit;
	}

	$paint(r, opacity) {
		if ((this.$status !== 1 && this.$status !== 2) || this.$img === null || this.$aw <= 0 || this.$ah <= 0) return;
		const fit = this.$fit();
		if (fit.w <= 0 || fit.h <= 0) return;
		const k = r.dpr * Math.max(1, Math.abs(r.ma));
		// The picture is rasterized for the painted size, so vector images stay sharp.
		const full = { w: fit.w / (fit.u1 - fit.u0), h: fit.h / (fit.v1 - fit.v0) };
		const pw = Math.min(2048, Math.max(1, Math.round(full.w * k)));
		const ph = Math.min(2048, Math.max(1, Math.round(full.h * k)));
		const nw = this.$rawWidth;
		const nh = this.$rawHeight;
		// Integer (or near-1:1) scales keep bitmap icons crisp; fractional scales need smoothing.
		const sx = nw > 0 ? pw / nw : 0;
		const sy = nh > 0 ? ph / nh : 0;
		const integerScale =
			sx > 0 &&
			sy > 0 &&
			Math.abs(sx - Math.round(sx)) < 0.02 &&
			Math.abs(sy - Math.round(sy)) < 0.02;
		const nearest = integerScale || (sx > 0 && sy > 0 && sx <= 1.02 && sy <= 1.02);
		const key = `${pw}x${ph}:${nearest ? 1 : 0}`;
		if (this.$page === null || this.$pageKey !== key) {
			if (typeof document === 'undefined') return;
			const canvas = document.createElement('canvas');
			canvas.width = pw;
			canvas.height = ph;
			const ctx = canvas.getContext('2d');
			ctx.imageSmoothingEnabled = !nearest;
			ctx.drawImage(this.$img, 0, 0, pw, ph);
			try {
				ctx.getImageData(0, 0, 1, 1);
			} catch (error) {
				if (error.name !== 'SecurityError') throw error;
				if (this.$page !== null) r.dropPage(this.$page);
				this.$setImage(null, 3);
				hooks.report(error, `Image '${this.$source}'`);
				return;
			}
			if (this.$page !== null) r.dropPage(this.$page);
			this.$page = { canvas, context: null, texture: null, dirty: true, size: Math.max(pw, ph), nearest };
			this.$pageKey = key;
		}
		r.image(this.$page, fit.x, fit.y, fit.w, fit.h, fit.u0, fit.v0, fit.u1, fit.v1, opacity);
	}
}

defineProp(
	ImageItem.prototype,
	'source',
	function () {
		return this.$source;
	},
	function (v) {
		v = toStr(v);
		if (v === this.$source) return;
		this.$source = v;
		// A retained picture stays Ready so status-bound parents do not hide it during replacement.
		this.$status = v === '' ? 0 : this.$img === null ? 2 : 1;
		hooks.loadImage(this, v);
		this.$update();
	},
	true,
);
defineProp(
	ImageItem.prototype,
	'fillMode',
	function () {
		return this.$fillMode;
	},
	function (v) {
		const next = typeof v === 'string' && IMAGE_FILL[v] !== undefined ? IMAGE_FILL[v] : toFloat(v);
		if (next !== this.$fillMode) {
			this.$fillMode = next;
			this.$update();
		}
	},
);
// `sourceSize` of an Image: the size the picture is read at (`sourceSize.width: 20`, `sourceSize: Qt.size(16, 8)`). The width and height read back as
// written; when neither is set they are the size of the loaded picture (Qt). The implicit size of the image follows them (see $loadedSize).
class SourceSize {
	constructor(owner) {
		this.$owner = owner;
		this.$w = 0;
		this.$h = 0;
		this.$asked = false; // written at least once: what it holds is read back as it is, even 0 and 0 (Qt)
	}

	// A size is a value in Qt: after a change the item holds a new one, which is what the handlers of sourceSizeChanged compare.
	$changed() {
		const next = new SourceSize(this.$owner);
		next.$w = this.$w;
		next.$h = this.$h;
		next.$asked = true;
		this.$owner.$sourceSize = next;
		markReaders(this.$owner, 'sourceSize.width');
		markReaders(this.$owner, 'sourceSize.height');
		reportHandlerChange(this.$owner, 'sourceSize');
		this.$owner.$update(); // the implicit size follows
	}

	$set(width, height) {
		if (this.$w === width && this.$h === height && this.$asked) return;
		this.$w = width;
		this.$h = height;
		this.$changed();
	}
}
SourceSize.prototype.$group = 'sourceSize';
for (const [name, field] of [['width', '$w'], ['height', '$h']]) {
	defineGroupProp(
		SourceSize.prototype,
		'sourceSize',
		name,
		function () {
			// neither side asked for: the size of the picture that is loaded
			if (!this.$asked) return name === 'width' ? this.$owner.$rawWidth : this.$owner.$rawHeight;
			return this[field];
		},
		function (value) {
			const size = Math.max(0, toFloat(value));
			if (this[field] === size && this.$asked) return;
			this[field] = size;
			this.$changed();
		},
	);
}
defineProp(
	ImageItem.prototype,
	'sourceSize',
	function () {
		return this.$sourceSize;
	},
	function (value) {
		if (value === null || typeof value !== 'object') return;
		this.$sourceSize.$set(Math.max(0, toFloat(value.width)), Math.max(0, toFloat(value.height)));
	},
	true,
);
defineField(ImageItem.prototype, 'horizontalAlignment', '$hAlign', toFloat);
defineField(ImageItem.prototype, 'verticalAlignment', '$vAlign', toFloat);
defineReadOnly(ImageItem.prototype, 'status', function () {
	return this.$status;
});
defineReadOnly(ImageItem.prototype, 'progress', function () {
	return this.$status === 1 ? 1 : 0;
});
defineReadOnly(ImageItem.prototype, 'paintedWidth', function () {
	return this.$fit().w;
});
defineReadOnly(ImageItem.prototype, 'paintedHeight', function () {
	return this.$fit().h;
});

// The drag and the flick of the views are those of a Flickable (Qt: a ListView and a GridView are Flickables).
defineReadOnly(Flickable.prototype, 'moving', function () {
	return this.$flags.moving;
});
defineReadOnly(Flickable.prototype, 'dragging', function () {
	return this.$flags.dragging;
});
defineReadOnly(Flickable.prototype, 'flicking', function () {
	return this.$flags.flicking;
});
defineReadOnly(Flickable.prototype, 'horizontalVelocity', function () {
	return this.$velocity[0];
});
defineReadOnly(Flickable.prototype, 'verticalVelocity', function () {
	return this.$velocity[1];
});
defineField(Flickable.prototype, 'flickDeceleration', '$flickDeceleration', toFloat);
defineField(Flickable.prototype, 'maximumFlickVelocity', '$maximumFlickVelocity', toFloat);

function defineContent(name, field, sizeField = null) {
	defineProp(
		Flickable.prototype,
		name,
		function () {
			return this[field];
		},
		function (value) {
			const v = toFloat(value);
			if (this[field] === v) return;
			this[field] = v;
			if (sizeField !== null) {
				this.$content[sizeField] = v;
				this.$content.$update();
			}
			this.$update();
			if (hooks.changed !== null && this.$chg !== undefined) hooks.changed(this, name);
		},
	);
}
defineContent('contentX', '$contentX');
defineContent('contentY', '$contentY');
defineContent('contentWidth', '$contentW', '$w');
defineContent('contentHeight', '$contentH', '$h');
defineField(Flickable.prototype, 'interactive', '$interactive', toBool);
// The origin of the content: 0 for a Flickable whose content starts at its top left corner. A scroll bar places its thumb with
// `(contentY - originY) * ...`: without the property the thumb was NaN and did not follow the content.
defineReadOnly(Flickable.prototype, 'originX', function () {
	return 0;
});
defineReadOnly(Flickable.prototype, 'originY', function () {
	return 0;
});
defineReadOnly(Flickable.prototype, 'atXBeginning', function () {
	return this.$contentX <= 0;
});
defineReadOnly(Flickable.prototype, 'atYBeginning', function () {
	return this.$contentY <= 0;
});
defineReadOnly(Flickable.prototype, 'atXEnd', function () {
	return this.$contentX >= this.$maxContentX;
});
defineReadOnly(Flickable.prototype, 'atYEnd', function () {
	return this.$contentY >= this.$maxContentY;
});

// ----- TextEdit and TextInput -----

const CARET_WIDTH = 1;
const CARET_BLINK_SECONDS = 0.53;
const MULTI_CLICK_MS = 450;
const PASSWORD_CHAR = '\u25cf';
const HIGHLIGHT = parseColor('#0078d7');
const HIGHLIGHTED_TEXT = parseColor('#ffffff');
const WORD_CHAR = /[\p{L}\p{N}_]/u;
const ALIGN_BITS = { AlignLeft: 1, AlignRight: 2, AlignHCenter: 4, AlignJustify: 8, AlignTop: 0x20, AlignBottom: 0x40, AlignVCenter: 0x80 };
const ECHO_VALUE = { Normal: 0, NoEcho: 1, Password: 2, PasswordEchoOnEdit: 3 };
// What a change of the text changes for bindings that read the editor.
const TEXT_DEPENDENT = ['text', 'length', 'displayText', 'selectedText', 'contentWidth', 'contentHeight', 'paintedWidth', 'paintedHeight', 'lineCount', 'implicitWidth', 'implicitHeight'];
// What a change of the font, the wrapping or the padding changes.
const LAYOUT_DEPENDENT = ['displayText', 'contentWidth', 'contentHeight', 'paintedWidth', 'paintedHeight', 'lineCount', 'implicitWidth', 'implicitHeight', 'cursorRectangle'];

function clampIndex(value, length) {
	const n = Number(value);
	if (!Number.isFinite(n)) return 0;
	return Math.max(0, Math.min(length, Math.trunc(n)));
}

const isHighSurrogate = (c) => c >= 0xd800 && c <= 0xdbff;
const isLowSurrogate = (c) => c >= 0xdc00 && c <= 0xdfff;

function stepBack(text, i) {
	if (i <= 0) return 0;
	return i >= 2 && isLowSurrogate(text.charCodeAt(i - 1)) && isHighSurrogate(text.charCodeAt(i - 2)) ? i - 2 : i - 1;
}

function stepForward(text, i) {
	if (i >= text.length) return text.length;
	return i + 1 < text.length && isHighSurrogate(text.charCodeAt(i)) && isLowSurrogate(text.charCodeAt(i + 1)) ? i + 2 : i + 1;
}

function wordLeft(text, i) {
	let p = i;
	while (p > 0 && !WORD_CHAR.test(text[p - 1])) p--;
	while (p > 0 && WORD_CHAR.test(text[p - 1])) p--;
	return p;
}

function wordRight(text, i) {
	let p = i;
	while (p < text.length && WORD_CHAR.test(text[p])) p++;
	while (p < text.length && !WORD_CHAR.test(text[p])) p++;
	return p;
}

function toAlign(value) {
	if (typeof value === 'string') return value in ALIGN_BITS ? ALIGN_BITS[value] : 1;
	const n = Number(value);
	return Number.isFinite(n) ? n : 1;
}

function toEcho(value) {
	if (typeof value === 'string') return value in ECHO_VALUE ? ECHO_VALUE[value] : 0;
	const n = Number(value);
	return Number.isFinite(n) ? n : 0;
}

// The lines of a text as index ranges: a hard break and the space a wrap consumes belong to no line.
function textRanges(info, text, limit, anywhere) {
	const out = [];
	let start = 0;
	for (;;) {
		const nl = text.indexOf('\n', start);
		const stop = nl < 0 ? text.length : nl;
		if (limit === Infinity) out.push({ start, end: stop });
		else wrapRanges(info, text, start, stop, limit, anywhere, out);
		if (nl < 0) return out;
		start = nl + 1;
	}
}

function wrapRanges(info, text, start, stop, limit, anywhere, out) {
	const space = info.advance(' ');
	let lineStart = start;
	let width = 0;
	let pos = start;
	while (pos <= stop) {
		let wordEnd = text.indexOf(' ', pos);
		if (wordEnd < 0 || wordEnd > stop) wordEnd = stop;
		const w = textWidth(info, text.slice(pos, wordEnd));
		if (pos > lineStart && width + space + w > limit) {
			out.push({ start: lineStart, end: pos - 1 });
			lineStart = pos;
			width = 0;
		}
		width = pos > lineStart ? width + space + w : w;
		if (anywhere && w > limit) {
			// A word wider than the line is broken between characters.
			let acc = 0;
			for (let i = pos; i < wordEnd; ) {
				const next = stepForward(text, i);
				const cw = info.advance(text.slice(i, next));
				if (acc + cw > limit && i > lineStart) {
					out.push({ start: lineStart, end: i });
					lineStart = i;
					acc = 0;
				}
				acc += cw;
				i = next;
			}
			width = acc;
		}
		pos = wordEnd + 1;
	}
	out.push({ start: lineStart, end: stop });
}

// The text editors of the scene (src/textproxy.js keeps an input element of the page for some of them).
export const textEditors = new Set();

// The editing core of TextInput (one line) and TextEdit (many lines). The cursor and the other end of the selection
// (`$anchor`) are indexes into `$text`; undo steps are snapshots taken before a change.
class TextEditor extends Item {
	constructor(multiline) {
		super();
		textEditors.add(this);
		this.$multi = multiline;
		this.$hints = 0; // Qt.InputMethodHints
		this.$text = '';
		this.$color = BLACK;
		this.$pixelSize = 12;
		this.$family = '';
		this.$bold = false;
		this.$italic = false;
		this.$underline = false;
		this.$strikeout = false;
		this.$font = null;
		this.$cursor = 0;
		this.$anchor = 0;
		this.$readOnly = false;
		this.$echo = 0;
		this.$passChar = PASSWORD_CHAR;
		this.$maxLength = 32767;
		this.$wrap = 0;
		this.$format = TEXT_FORMAT.PlainText;
		this.$hAlign = 1;
		this.$vAlign = 0x20;
		this.$selColor = HIGHLIGHT;
		this.$selTextColor = HIGHLIGHTED_TEXT;
		this.$selectByMouse = true;
		this.$focusOnPress = true;
		this.$persistent = false;
		this.$padL = 0;
		this.$padR = 0;
		this.$padT = 0;
		this.$padB = 0;
		this.$validator = null;
		this.$mask = '';
		this.$undo = [];
		this.$redo = [];
		this.$run = ''; // what the last change was ('type', 'delete'): the next one of the same kind joins its undo step
		this.$hscroll = 0;
		this.$cache = null;
		this.$caretOn = true;
		this.$blinkReset = false;
		this.$blinkStart = 0;
		this.$goalX = -1; // the x a vertical cursor move keeps
		this.$clicks = 0;
		this.$lastPress = 0;
		this.$lastX = 0;
		this.$lastY = 0;
		this.$dragging = false;
		this.$seen = { cursor: 0, lo: 0, hi: 0, undo: 0, redo: 0 };
		this.$arrangedH = NaN;
		this.$cursorShape = 4; // Qt.IBeamCursor
		this.$tabFocus = true;
		this.$focused = false;
		this.$declareSignal('accepted', []);
		this.$declareSignal('editingFinished', []);
		this.$declareSignal('textEdited', []);
		this.$connect('focusChanged', () => this.$focusEdge());
		this.$connect('activeFocusChanged', () => this.$focusEdge());
	}

	get font() {
		return readFont(this);
	}

	set font(value) {
		writeFont(this, value);
	}

	$fontChanged() {
		this.$layoutChanged();
	}

	$layoutChanged() {
		this.$cache = null;
		for (const name of LAYOUT_DEPENDENT) noteWrite(this, name);
	}

	// Rich text is laid out and painted like the rich text of a Text (colors, backgrounds); it cannot be edited or selected by the mouse.
	get $rich() {
		return this.$multi && this.$format === TEXT_FORMAT.RichText;
	}

	get $editable() {
		return !this.$readOnly && !this.$rich;
	}

	get $lo() {
		return Math.min(this.$cursor, this.$anchor);
	}

	get $hi() {
		return Math.max(this.$cursor, this.$anchor);
	}

	get $hasSelection() {
		return this.$cursor !== this.$anchor;
	}

	// The key events of the window come here: `focus: true` alone has no activeFocus before the first forceActiveFocus().
	get $active() {
		return this.$focus && (activeSet.has(this) || getFocusItem() === this);
	}

	// ----- layout -----

	// What is drawn: the text itself, bullets for a password, nothing without echo. Same length as the text.
	$shown() {
		if (this.$rich) return richPlain(this.$text);
		if (!this.$multi) {
			if (this.$echo === 2 || this.$echo === 3) return this.$passChar.repeat(this.$text.length);
			if (this.$echo === 1) return '';
		}
		return this.$text;
	}

	$laid() {
		const family = this.$family !== '' ? this.$family : fonts.defaultFamily();
		const info = fonts.get(family, this.$pixelSize > 0 ? this.$pixelSize : 12, this.$bold, this.$italic);
		const shown = this.$shown();
		let limit = Infinity;
		if (this.$multi && wraps(this.$wrap)) {
			const w = (this.$w > 0 ? this.$w : this.$aw) - this.$padL - this.$padR;
			if (w > 0) limit = w;
		}
		const cached = this.$cache;
		const source = this.$rich ? this.$text : '';
		if (cached !== null && cached.info === info && cached.version === fonts.version && cached.shown === shown && cached.limit === limit && cached.source === source) return cached;
		const step = this.$multi && shown !== '' ? info.lineSpacing : info.lineHeight;
		const lines = this.$multi ? textRanges(info, shown, limit, this.$wrap === 3 || this.$wrap === 4) : [{ start: 0, end: shown.length }];
		let width = 0;
		for (const line of lines) {
			line.width = textWidth(info, shown.slice(line.start, line.end));
			width = Math.max(width, line.width);
		}
		const lay = { info, version: fonts.version, shown, limit, step, lines, width, height: lines.length * step, natural: -1, source, rich: null };
		if (this.$rich) {
			// the size is that of the marked up text
			const rich = this.$richLayout(limit, family);
			lay.rich = rich;
			lay.width = rich.contentWidth;
			lay.height = rich.contentHeight;
			lay.natural = rich.naturalWidth;
		}
		this.$cache = lay;
		return lay;
	}

	// The layout of the marked up text for a width (Infinity: none), kept while nothing it depends on changes.
	$richLayout(limit, family) {
		const size = this.$pixelSize > 0 ? this.$pixelSize : 12;
		const wrap = limit === Infinity ? 'none' : this.$wrap === 1 || this.$wrap === 'WordWrap' ? 'word' : 'anywhere';
		const width = limit === Infinity ? 0 : limit;
		const key = [family, size, this.$bold, this.$italic, width, wrap, this.$hAlign, fonts.version].join('|');
		let state = this.$richState;
		if (state === undefined) state = this.$richState = { docKey: null, doc: null, key: null, layout: null };
		if (state.key === key && state.docKey === this.$text) return state.layout;
		if (state.docKey !== this.$text) {
			state.doc = parseRichText(this.$text, false);
			state.docKey = this.$text;
		}
		state.layout = layoutRichText(state.doc, { fonts, family, size, bold: this.$bold, italic: this.$italic, width, wrap, styled: false, lineHeightFactor: 1, align: this.$hAlign });
		state.key = key;
		return state.layout;
	}

	// The widest line without wrapping.
	$naturalWidth(lay) {
		if (lay.natural < 0) {
			let widest = 0;
			for (const part of lay.shown.split('\n')) widest = Math.max(widest, textWidth(lay.info, part));
			lay.natural = widest;
		}
		return lay.natural;
	}

	get $implicitWidth() {
		const lay = this.$laid();
		return (this.$multi ? this.$naturalWidth(lay) : lay.width) + this.$padL + this.$padR;
	}

	get $implicitHeight() {
		return this.$laid().height + this.$padT + this.$padB;
	}

	// The height of wrapped text follows the width the layout gave the item.
	$arrange() {
		if (!this.$multi) return;
		const h = this.$effH;
		if (h !== this.$arrangedH) {
			this.$arrangedH = h;
			this.$layoutChanged();
			this.$update();
		}
	}

	$originX(lay, line) {
		const free = this.$aw - this.$padL - this.$padR - line.width;
		if (free > 0) {
			if ((this.$hAlign & 4) !== 0) return this.$padL + free / 2;
			if ((this.$hAlign & 2) !== 0) return this.$padL + free;
			return this.$padL;
		}
		return this.$padL - this.$hscroll;
	}

	$originY(lay) {
		const free = this.$ah - this.$padT - this.$padB - lay.height;
		if (free > 0) {
			if ((this.$vAlign & 0x80) !== 0) return this.$padT + free / 2;
			if ((this.$vAlign & 0x40) !== 0) return this.$padT + free;
		}
		return this.$padT;
	}

	$lineOf(lay, index) {
		const lines = lay.lines;
		let row = 0;
		for (let i = 1; i < lines.length && index >= lines[i].start; i++) row = i;
		return row;
	}

	// The line, the x and the y (item coordinates) of the cursor at an index.
	$caretAt(lay, index) {
		const i = Math.min(index, lay.shown.length);
		const row = this.$lineOf(lay, i);
		const line = lay.lines[row];
		const x = this.$originX(lay, line) + textWidth(lay.info, lay.shown.slice(line.start, Math.min(i, line.end)));
		return { row, x, y: this.$originY(lay) + row * lay.step };
	}

	// The index nearest to an x (item coordinates) in a line.
	$indexInLine(lay, row, x) {
		const line = lay.lines[row];
		const at = x - this.$originX(lay, line);
		let pos = line.start;
		let acc = 0;
		while (pos < line.end) {
			const next = stepForward(lay.shown, pos);
			const w = lay.info.advance(lay.shown.slice(pos, next));
			if (at < acc + w / 2) break;
			acc += w;
			pos = next;
		}
		return pos;
	}

	$indexAt(sceneX, sceneY) {
		return this.positionAt(sceneX - this.$sx, sceneY - this.$sy);
	}

	// Keeps the cursor inside a single line that is wider than the item.
	$scrollToCursor() {
		if (this.$multi) return;
		const box = this.$aw - this.$padL - this.$padR;
		if (box <= 0) return;
		const lay = this.$laid();
		const width = lay.lines[0].width;
		let h = this.$hscroll;
		if (width <= box) {
			h = 0;
		} else {
			const x = textWidth(lay.info, lay.shown.slice(0, Math.min(this.$cursor, lay.shown.length)));
			if (x - h > box - CARET_WIDTH) h = x - box + CARET_WIDTH;
			if (x - h < 0) h = x;
			h = Math.max(0, Math.min(h, width - box + CARET_WIDTH));
		}
		this.$hscroll = h;
	}

	// ----- changes -----

	$textChanged() {
		for (const name of TEXT_DEPENDENT) noteWrite(this, name);
		if (hooks.changed !== null) hooks.changed(this, 'text');
	}

	// Tells what read the cursor or the selection that they moved, and asks for a frame.
	$sync() {
		const seen = this.$seen;
		const lo = this.$lo;
		const hi = this.$hi;
		if (seen.cursor !== this.$cursor) {
			seen.cursor = this.$cursor;
			noteWrite(this, 'cursorPosition');
			noteWrite(this, 'cursorRectangle');
		}
		if (seen.lo !== lo) {
			seen.lo = lo;
			noteWrite(this, 'selectionStart');
			noteWrite(this, 'selectedText');
		}
		if (seen.hi !== hi) {
			seen.hi = hi;
			noteWrite(this, 'selectionEnd');
			noteWrite(this, 'selectedText');
		}
		if (seen.undo !== this.$undo.length) {
			seen.undo = this.$undo.length;
			noteWrite(this, 'canUndo');
		}
		if (seen.redo !== this.$redo.length) {
			seen.redo = this.$redo.length;
			noteWrite(this, 'canRedo');
		}
		this.$update();
	}

	// Something about the text, the cursor or the selection changed: the cursor shows and stays in view.
	$touched() {
		this.$blinkReset = true;
		this.$caretOn = true;
		this.$scrollToCursor();
		this.$sync();
	}

	$moveTo(index, extend, keepGoal = false) {
		const at = clampIndex(index, this.$text.length);
		this.$cursor = at;
		if (!extend) this.$anchor = at;
		this.$run = '';
		if (!keepGoal) this.$goalX = -1;
		this.$touched();
	}

	// Replaces [start, end) with `value`. With `move` the cursor and the selection follow the change as in Qt's insert()
	// and remove(); otherwise the cursor goes behind the new text.
	$splice(start, end, value, kind, move) {
		const room = this.$maxLength - (this.$text.length - (end - start));
		if (value.length > room) {
			value = value.slice(0, Math.max(0, room));
			if (value !== '' && isHighSurrogate(value.charCodeAt(value.length - 1))) value = value.slice(0, -1);
		}
		if (start === end && value === '') return false;
		const mapped = (p) => (p >= end ? p + value.length - (end - start) : p > start ? start : p);
		const joins = (kind === 'type' || kind === 'delete') && this.$run === kind;
		if (!joins) {
			this.$undo.push(this.$snapshot());
			if (this.$undo.length > 500) this.$undo.shift();
		}
		this.$run = kind;
		this.$redo.length = 0;
		this.$text = this.$text.slice(0, start) + value + this.$text.slice(end);
		if (move) {
			this.$cursor = mapped(this.$cursor);
			this.$anchor = mapped(this.$anchor);
		} else {
			this.$cursor = start + value.length;
			this.$anchor = this.$cursor;
		}
		this.$textChanged();
		this.$touched();
		return true;
	}

	$snapshot() {
		return { text: this.$text, cursor: this.$cursor, anchor: this.$anchor };
	}

	$restore(state) {
		const before = this.$text;
		const textChanged = state.text !== before;
		this.$text = state.text;
		this.$cursor = state.cursor;
		this.$anchor = state.anchor;
		if (this.$multi) {
			// A document puts the cursor behind the part of the text that came back.
			let head = 0;
			const shortest = Math.min(before.length, state.text.length);
			while (head < shortest && before[head] === state.text[head]) head++;
			let tail = 0;
			while (tail < shortest - head && before[before.length - 1 - tail] === state.text[state.text.length - 1 - tail]) tail++;
			this.$cursor = state.text.length - tail;
			this.$anchor = this.$cursor;
		}
		this.$run = '';
		if (textChanged) this.$textChanged();
		this.$touched();
	}

	// A script assigned the text: the history is gone, the cursor goes to the end (one line) or the start (many).
	$assignText(value) {
		let next = value === undefined || value === null ? '' : String(value);
		if (next.length > this.$maxLength) next = next.slice(0, this.$maxLength);
		if (next === this.$text) return;
		this.$text = next;
		this.$cursor = this.$multi ? 0 : next.length;
		this.$anchor = this.$cursor;
		this.$undo.length = 0;
		this.$redo.length = 0;
		this.$run = '';
		this.$hscroll = 0;
		this.$textChanged();
		this.$touched();
	}

	// What the input element of the page mirrors: the text and the selection.
	$domState() {
		return { text: this.$text, start: this.$lo, end: this.$hi, backward: this.$cursor < this.$anchor };
	}

	// The input element of the page changed (typing, a virtual keyboard, a composition, a paste, the autofill of the browser): the model
	// follows. `start` and `end` are the selection of the element. The change is found as what is between the common head and tail of the
	// old and the new text, so the undo history, the cursor and `textEdited` work as for a typed key. Returns whether the text changed.
	$fromDom(value, start, end, backward) {
		if (!this.$editable) return false;
		const next = this.$multi ? String(value) : String(value).replace(/[\r\n]/g, ' ');
		const old = this.$text;
		let changed = false;
		if (next !== old) {
			const shortest = Math.min(old.length, next.length);
			let head = 0;
			while (head < shortest && old.charCodeAt(head) === next.charCodeAt(head)) head++;
			if (head > 0 && head < shortest && isHighSurrogate(old.charCodeAt(head - 1))) head--;
			let tail = 0;
			while (tail < shortest - head && old.charCodeAt(old.length - 1 - tail) === next.charCodeAt(next.length - 1 - tail)) tail++;
			if (tail > 0 && isLowSurrogate(old.charCodeAt(old.length - tail))) tail--;
			const inserted = next.slice(head, next.length - tail);
			changed = this.$splice(head, old.length - tail, inserted, inserted === '' ? 'delete' : 'type', false);
			this.$emit('textEdited', []);
		}
		if (this.$text === next) {
			const n = next.length;
			const lo = clampIndex(start, n);
			const hi = clampIndex(end, n);
			this.$cursor = backward ? lo : hi;
			this.$anchor = backward ? hi : lo;
			this.$touched();
		}
		return changed;
	}

	// ----- the API of the QML types -----

	select(start, end) {
		const n = this.$text.length;
		this.$anchor = clampIndex(start, n);
		this.$cursor = clampIndex(end, n);
		this.$run = '';
		this.$touched();
	}

	selectAll() {
		this.select(0, this.$text.length);
	}

	deselect() {
		this.$anchor = this.$cursor;
		this.$touched();
	}

	selectWord() {
		const t = this.$text;
		let at = this.$cursor;
		if ((at >= t.length || !WORD_CHAR.test(t[at])) && at > 0 && WORD_CHAR.test(t[at - 1])) at--;
		let start = at;
		let end = at;
		while (start > 0 && WORD_CHAR.test(t[start - 1])) start--;
		while (end < t.length && WORD_CHAR.test(t[end])) end++;
		this.select(start, end);
	}

	getText(start, end) {
		const n = this.$text.length;
		const a = clampIndex(start, n);
		const b = clampIndex(end, n);
		return this.$text.slice(Math.min(a, b), Math.max(a, b));
	}

	insert(position, value) {
		if (!(position >= 0 && position <= this.$text.length)) return;
		this.$splice(position, position, String(value), 'api', true);
	}

	remove(start, end) {
		const n = this.$text.length;
		const a = clampIndex(start, n);
		const b = clampIndex(end, n);
		this.$splice(Math.min(a, b), Math.max(a, b), '', 'api', true);
	}

	clear() {
		this.$splice(0, this.$text.length, '', 'api', false);
	}

	copy() {
		if (this.$rich) {
			if (!this.$hasSelection) return;
			const plain = this.$text.replace(/<br\s*\/?>|<\/p>/gi, '\n').replace(/<[^>]*>/g, '').replace(/&nbsp;/g, ' ').replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&amp;/g, '&');
			hooks.clipboardWrite(plain.trim(), this.$text);
			return;
		}
		if (!this.$multi && this.$echo !== 0) return;
		const selected = this.getText(this.$anchor, this.$cursor);
		if (selected !== '') hooks.clipboardWrite(selected, '');
	}

	cut() {
		if (!this.$editable || !this.$hasSelection || (!this.$multi && this.$echo !== 0)) return;
		this.copy();
		this.$splice(this.$lo, this.$hi, '', 'cut', false);
		this.$emit('textEdited', []);
	}

	paste() {
		if (this.$readOnly) return;
		const clip = hooks.clipboardRead();
		if (this.$rich) {
			this.$assignText(clip.html);
			this.$moveTo(this.$text.length, false);
			return;
		}
		const text = this.$multi ? clip.text.replace(/\r\n?/g, '\n') : clip.text.replace(/\r?\n|\r/g, ' ');
		if (text === '' && !this.$hasSelection) return;
		this.$splice(this.$lo, this.$hi, text, 'paste', false);
		this.$emit('textEdited', []);
	}

	undo() {
		if (this.$undo.length === 0 || (!this.$multi && this.$readOnly)) return;
		this.$redo.push(this.$snapshot());
		this.$restore(this.$undo.pop());
		this.$emit('textEdited', []);
	}

	redo() {
		if (this.$redo.length === 0 || (!this.$multi && this.$readOnly)) return;
		this.$undo.push(this.$snapshot());
		this.$restore(this.$redo.pop());
		this.$emit('textEdited', []);
	}

	ensureVisible(position) {
		const keep = this.$cursor;
		this.$cursor = clampIndex(position, this.$text.length);
		this.$scrollToCursor();
		this.$cursor = keep;
		this.$update();
	}

	positionAt(x, y = 0) {
		if (this.$rich) return 0;
		const lay = this.$laid();
		const row = this.$multi ? Math.max(0, Math.min(lay.lines.length - 1, Math.floor((y - this.$originY(lay)) / lay.step))) : 0;
		return this.$indexInLine(lay, row, x);
	}

	positionToRectangle(position) {
		const lay = this.$laid();
		const at = this.$caretAt(lay, clampIndex(position, this.$text.length));
		return { x: at.x, y: at.y, width: CARET_WIDTH, height: lay.info.lineHeight };
	}

	moveCursorSelection(position) {
		this.$moveTo(position, true);
	}

	isRightToLeft() {
		return false;
	}

	// ----- keys -----

	// Whether the editor keeps a key for itself, so that a Shortcut does not get it (QQuickTextInput and QQuickTextEdit accept the
	// ShortcutOverride of Qt): the keys that edit or move in the text, and what the standard keys of editing are. A read-only editor
	// keeps none; a TextEdit keeps Return, Up, Down and Tab as well. What an editor does not keep goes to a Shortcut first
	// (Escape, F2, Ctrl+S).
	$shortcutOverride(event) {
		if (this.$readOnly) return false;
		const key = event.key;
		const modifiers = event.modifiers & (MODIFIERS.ShiftModifier | MODIFIERS.ControlModifier | MODIFIERS.AltModifier | MODIFIERS.MetaModifier);
		if (modifiers === 0 || modifiers === MODIFIERS.ShiftModifier) {
			// a character (the key codes of Qt below Key_Escape are characters)
			if (key < KEY.Key_Escape) return true;
			switch (key) {
				case KEY.Key_Delete:
				case KEY.Key_Home:
				case KEY.Key_End:
				case KEY.Key_Backspace:
				case KEY.Key_Left:
				case KEY.Key_Right:
					return true;
				case KEY.Key_Return:
				case KEY.Key_Enter:
				case KEY.Key_Up:
				case KEY.Key_Down:
				case KEY.Key_Tab:
					return this.$multi;
				default:
					break;
			}
		}
		const ctrl = modifiers === MODIFIERS.ControlModifier;
		const ctrlShift = modifiers === (MODIFIERS.ControlModifier | MODIFIERS.ShiftModifier);
		switch (key) {
			// copy, paste, cut, undo, redo, select all
			case KEY.Key_C:
			case KEY.Key_V:
			case KEY.Key_X:
			case KEY.Key_Z:
			case KEY.Key_Y:
			case KEY.Key_A:
				return ctrl || (key === KEY.Key_Z && ctrlShift);
			case KEY.Key_Insert:
				return ctrl || modifiers === MODIFIERS.ShiftModifier;
			case KEY.Key_Left:
			case KEY.Key_Right:
			case KEY.Key_Home:
			case KEY.Key_End:
			case KEY.Key_Delete:
			case KEY.Key_Backspace:
				// by words and to the ends, with the selection, deleting by words
				return ctrl || ctrlShift || modifiers === MODIFIERS.ShiftModifier;
			default:
				return key === KEY.Key_Backspace && modifiers === MODIFIERS.AltModifier;
		}
	}

	$keyPressed(event) {
		const mods = event.modifiers;
		const handled = this.$handleKey(event.key, (mods & MODIFIERS.ControlModifier) !== 0, (mods & MODIFIERS.ShiftModifier) !== 0, (mods & MODIFIERS.AltModifier) !== 0, event.text);
		if (handled) {
			this.$blinkReset = true;
			this.$caretOn = true;
			this.$update();
		}
		return handled;
	}

	$handleKey(key, ctrl, shift, alt, text) {
		if (ctrl && !alt) {
			switch (key) {
				case KEY.Key_A:
					this.selectAll();
					return true;
				case KEY.Key_C:
					this.copy();
					return true;
				case KEY.Key_X:
					this.cut();
					return true;
				case KEY.Key_V:
					this.paste();
					return true;
				case KEY.Key_Z:
					if (shift) this.redo();
					else this.undo();
					return true;
				case KEY.Key_Y:
					this.redo();
					return true;
				default:
					break;
			}
		}
		switch (key) {
			case KEY.Key_Left:
				return this.$arrow(-1, ctrl, shift);
			case KEY.Key_Right:
				return this.$arrow(1, ctrl, shift);
			case KEY.Key_Home:
				this.$moveTo(ctrl || !this.$multi ? 0 : this.$caretLine().start, shift);
				return true;
			case KEY.Key_End:
				this.$moveTo(ctrl || !this.$multi ? this.$text.length : this.$caretLine().end, shift);
				return true;
			case KEY.Key_Up:
			case KEY.Key_Down:
			case KEY.Key_PageUp:
			case KEY.Key_PageDown:
				return this.$multi && !this.$rich ? this.$vertical(key, shift) : false;
			case KEY.Key_Backspace:
				return this.$erase(-1, ctrl);
			case KEY.Key_Delete:
				return this.$erase(1, ctrl);
			case KEY.Key_Return:
			case KEY.Key_Enter:
				return this.$enter();
			case KEY.Key_Tab:
				// a TextEdit types a tab, Shift+Tab as well, and the focus stays (Qt); a TextInput leaves it to the focus chain
				return this.$multi && !ctrl && !alt && this.$type('	');
			default:
				break;
		}
		if (text !== '' && !ctrl && !alt) {
			const c = text.charCodeAt(0);
			if (c >= 0x20 && c !== 0x7f) return this.$type(text);
		}
		return false;
	}

	$caretLine() {
		const lay = this.$laid();
		return lay.lines[this.$lineOf(lay, Math.min(this.$cursor, lay.shown.length))];
	}

	// Left and right keep the event when the cursor cannot move, so that a KeyNavigation above can take it.
	$arrow(direction, ctrl, shift) {
		const t = this.$text;
		const from = this.$cursor;
		let to;
		if (!shift && this.$hasSelection) to = direction < 0 ? this.$lo : this.$hi;
		else if (ctrl) to = direction < 0 ? wordLeft(t, from) : wordRight(t, from);
		else to = direction < 0 ? stepBack(t, from) : stepForward(t, from);
		if (to === from && !this.$hasSelection && !shift) return false;
		this.$moveTo(to, shift);
		return true;
	}

	$vertical(key, shift) {
		const lay = this.$laid();
		const at = this.$caretAt(lay, this.$cursor);
		const page = Math.max(1, Math.floor((this.$ah - this.$padT - this.$padB) / lay.step));
		const delta = key === KEY.Key_Up ? -1 : key === KEY.Key_Down ? 1 : key === KEY.Key_PageUp ? -page : page;
		const goal = this.$goalX >= 0 ? this.$goalX : at.x;
		const row = at.row + delta;
		let to;
		if (row < 0) to = 0;
		else if (row >= lay.lines.length) to = this.$text.length;
		else to = this.$indexInLine(lay, row, goal);
		this.$moveTo(to, shift, true);
		this.$goalX = goal;
		return true;
	}

	$erase(direction, ctrl) {
		if (!this.$editable) return false;
		const t = this.$text;
		if (this.$hasSelection) {
			this.$splice(this.$lo, this.$hi, '', 'delete', false);
		} else {
			const from = this.$cursor;
			const to = direction < 0 ? (ctrl ? wordLeft(t, from) : stepBack(t, from)) : ctrl ? wordRight(t, from) : stepForward(t, from);
			if (to === from) return true;
			this.$splice(Math.min(from, to), Math.max(from, to), '', 'delete', false);
		}
		this.$emit('textEdited', []);
		return true;
	}

	// Return ends the input of a TextInput and is left to the items above; a TextEdit starts a new line.
	$enter() {
		if (this.$multi) return this.$editable ? this.$type('\n') : false;
		this.$emit('accepted', []);
		this.$emit('editingFinished', []);
		return false;
	}

	$type(text) {
		if (!this.$editable) return false;
		const value = this.$multi ? text : text.replace(/[\r\n]/g, ' ');
		this.$splice(this.$lo, this.$hi, value, 'type', false);
		this.$emit('textEdited', []);
		return true;
	}

	// ----- focus and the text cursor -----

	$destroy() {
		textEditors.delete(this);
		super.$destroy();
	}

	$focusEdge() {
		const now = this.$active;
		if (now === this.$focused) return;
		this.$focused = now;
		if (now) {
			this.$caretOn = true;
			this.$blinkReset = true;
			hooks.caret(this);
			this.$update();
			return;
		}
		if (!this.$persistent) this.$anchor = this.$cursor;
		this.$run = '';
		this.$emit('editingFinished', []);
		this.$sync();
	}

	$blink(seconds) {
		if (this.$blinkReset) {
			this.$blinkReset = false;
			this.$blinkStart = seconds;
		}
		const on = Math.floor((seconds - this.$blinkStart) / CARET_BLINK_SECONDS) % 2 === 0;
		if (on !== this.$caretOn) {
			this.$caretOn = on;
			this.$update();
		}
	}

	// ----- mouse -----

	get $acceptsMouse() {
		return itemEnabled(this);
	}

	$mousePressAt(sceneX, sceneY) {
		if (this.$focusOnPress) this.forceActiveFocus();
		const index = this.$indexAt(sceneX, sceneY);
		const now = Date.now();
		const again = now - this.$lastPress < MULTI_CLICK_MS && Math.abs(sceneX - this.$lastX) < 4 && Math.abs(sceneY - this.$lastY) < 4;
		this.$clicks = again ? this.$clicks + 1 : 1;
		this.$lastPress = now;
		this.$lastX = sceneX;
		this.$lastY = sceneY;
		this.$dragging = false;
		if (this.$selectByMouse && this.$clicks >= 2 && !this.$rich) {
			this.$moveTo(index, false);
			if (this.$clicks === 2) {
				this.selectWord();
			} else {
				const t = this.$text;
				this.select(this.$multi ? t.lastIndexOf('\n', index - 1) + 1 : 0, this.$multi ? (t.indexOf('\n', index) < 0 ? t.length : t.indexOf('\n', index)) : t.length);
			}
			return;
		}
		this.$moveTo(index, false);
		this.$dragging = this.$selectByMouse && !this.$rich;
	}

	$mouseMoveAt(sceneX, sceneY) {
		if (this.$dragging) this.$moveTo(this.$indexAt(sceneX, sceneY), true);
	}

	$pressChanged(pressed) {
		if (!pressed) this.$dragging = false;
	}

	// ----- painting -----

	// A line of text wider than its item is cut off.
	$renderContent(r, opacity) {
		let clipToken = null;
		if (this.$clip || (!this.$multi && this.$laid().width > this.$aw - this.$padL - this.$padR)) {
			clipToken = r.beginClip(this.$aw, this.$ah);
			if (clipToken === null) return;
		}
		this.$paint(r, opacity);
		const children = this.$childrenByZ();
		for (let i = 0; i < children.length; i++) children[i].$render(r, opacity);
		this.$paintOverlay(r, opacity);
		if (clipToken !== null) r.endClip(clipToken);
	}

	$paint(r, opacity) {
		this.$scrollToCursor();
		const lay = this.$laid();
		const info = lay.info;
		const text = lay.shown;
		const color = r.pack(this.$color, opacity);
		const selected = !this.$rich && this.$hasSelection;
		const lo = this.$lo;
		const hi = this.$hi;
		const selectionBack = r.pack(this.$selColor, opacity);
		const selectionText = r.pack(this.$selTextColor, opacity);
		const y0 = this.$originY(lay);
		if (lay.rich !== null) {
			r.translate(this.$padL, y0);
			paintRichText(r, lay.rich, {
				fonts,
				family: this.$family !== '' ? this.$family : fonts.defaultFamily(),
				size: this.$pixelSize > 0 ? this.$pixelSize : 12,
				bold: this.$bold,
				italic: this.$italic,
				width: lay.limit === Infinity ? 0 : lay.limit,
				pack: (value) => r.pack(toColor(value), opacity),
				baseColor: lay.rich.baseColor !== null ? r.pack(toColor(lay.rich.baseColor), opacity) : color,
				linkColor: r.pack(toColor('#0000ff'), opacity),
			});
			r.translate(-this.$padL, -y0);
		}
		for (let row = 0; lay.rich === null && row < lay.lines.length; row++) {
			const line = lay.lines[row];
			const top = y0 + row * lay.step;
			const x0 = this.$originX(lay, line);
			if (selected) {
				const from = Math.max(lo, line.start);
				const to = Math.min(hi, line.end);
				const newline = hi > line.end && lo <= line.end && row < lay.lines.length - 1;
				if (from < to || newline) {
					const left = x0 + textWidth(info, text.slice(line.start, Math.min(from, line.end)));
					let right = x0 + textWidth(info, text.slice(line.start, Math.max(from, to)));
					if (newline) right += info.advance(' ');
					r.fillQuad(left, top, right - left, lay.step, selectionBack);
				}
			}
			let pen = x0;
			for (let i = line.start; i < line.end; ) {
				const next = stepForward(text, i);
				const ch = text.slice(i, next);
				const glyph = info.glyph(ch);
				if (glyph !== null) r.glyph(glyph, pen, top + info.ascent, selected && i >= lo && i < hi ? selectionText : color);
				pen += info.advance(ch);
				i = next;
			}
		}
		if (this.$caretOn && this.$active && !this.$readOnly && !this.$rich) {
			const at = this.$caretAt(lay, this.$cursor);
			r.fillQuad(Math.floor(at.x), at.y, CARET_WIDTH, info.lineHeight, color);
		}
		// An editor that got the focus by `focus: true` is told nothing: it notices at the first frame it shows it.
		if (this.$active && !this.$focused) {
			this.$focused = true;
			hooks.caret(this);
		}
	}
}

export class TextEdit extends TextEditor {
	constructor() {
		super(true);
		this.$typeName = 'TextEdit';
	}

	append(value) {
		this.$splice(this.$text.length, this.$text.length, (this.$text === '' ? '' : '\n') + String(value), 'api', true);
	}
}

export class TextInput extends TextEditor {
	constructor() {
		super(false);
		this.$typeName = 'TextInput';
	}
}

defineProp(
	TextEditor.prototype,
	'text',
	function () {
		return this.$text;
	},
	function (value) {
		this.$assignText(value);
	},
	true,
);
defineProp(
	TextEditor.prototype,
	'cursorPosition',
	function () {
		return this.$cursor;
	},
	function (value) {
		this.$moveTo(value, false);
	},
);
defineProp(
	TextEditor.prototype,
	'maximumLength',
	function () {
		return this.$maxLength;
	},
	function (value) {
		const n = Math.trunc(Number(value));
		this.$maxLength = Number.isFinite(n) && n >= 0 ? n : 32767;
		// Qt drops the undo history when the limit is set.
		this.$undo.length = 0;
		this.$redo.length = 0;
		this.$run = '';
		if (this.$text.length > this.$maxLength) this.$assignText(this.$text.slice(0, this.$maxLength));
		else this.$sync();
	},
);
defineProp(
	TextEditor.prototype,
	'passwordCharacter',
	function () {
		return this.$passChar;
	},
	function (value) {
		const s = value === undefined || value === null ? '' : String(value);
		this.$passChar = s.length === 1 ? s : PASSWORD_CHAR;
		this.$layoutChanged();
		this.$update();
	},
);
defineProp(
	TextEditor.prototype,
	'padding',
	function () {
		return this.$padL;
	},
	function (value) {
		const v = toFloat(value);
		this.$padL = this.$padR = this.$padT = this.$padB = v;
		this.$layoutChanged();
		this.$update();
	},
);
// A property whose change moves the size of the text.
for (const [name, field, coerce] of [
	['leftPadding', '$padL', toFloat],
	['rightPadding', '$padR', toFloat],
	['topPadding', '$padT', toFloat],
	['bottomPadding', '$padB', toFloat],
	['wrapMode', '$wrap', toWrapMode],
	['echoMode', '$echo', toEcho],
	['inputMethodHints', '$hints', toFloat],
	['textFormat', '$format', toTextFormat],
]) {
	defineProp(
		TextEditor.prototype,
		name,
		function () {
			return this[field];
		},
		function (value) {
			const v = coerce(value);
			if (same(this[field], v)) return;
			this[field] = v;
			this.$layoutChanged();
			this.$update();
		},
	);
}
const colorProp = (name, field) =>
	defineProp(
		TextEditor.prototype,
		name,
		function () {
			return colorToString(this[field]);
		},
		function (value) {
			this[field] = toColor(value);
			this.$update();
		},
	);
colorProp('color', '$color');
colorProp('selectionColor', '$selColor');
colorProp('selectedTextColor', '$selTextColor');
defineField(TextEditor.prototype, 'readOnly', '$readOnly', toBool);
defineField(TextEditor.prototype, 'horizontalAlignment', '$hAlign', toAlign);
defineField(TextEditor.prototype, 'verticalAlignment', '$vAlign', toAlign);
defineField(TextEditor.prototype, 'selectByMouse', '$selectByMouse', toBool);
defineField(TextEditor.prototype, 'activeFocusOnPress', '$focusOnPress', toBool);
defineField(TextEditor.prototype, 'persistentSelection', '$persistent', toBool);
defineField(TextEditor.prototype, 'validator', '$validator', (value) => value);
defineField(TextEditor.prototype, 'inputMask', '$mask', (value) => (value === undefined || value === null ? '' : String(value)));
const readOnlyProp = (name, get) => defineReadOnly(TextEditor.prototype, name, get);
readOnlyProp('selectionStart', function () {
	return this.$lo;
});
readOnlyProp('selectionEnd', function () {
	return this.$hi;
});
readOnlyProp('selectedText', function () {
	return this.getText(this.$anchor, this.$cursor);
});
readOnlyProp('length', function () {
	return this.$text.length;
});
readOnlyProp('displayText', function () {
	return this.$shown();
});
readOnlyProp('contentWidth', function () {
	return this.$laid().width;
});
readOnlyProp('contentHeight', function () {
	return this.$laid().height;
});
readOnlyProp('paintedWidth', function () {
	return this.$laid().width;
});
readOnlyProp('paintedHeight', function () {
	return this.$laid().height;
});
readOnlyProp('lineCount', function () {
	return this.$laid().lines.length;
});
readOnlyProp('cursorRectangle', function () {
	return this.positionToRectangle(this.$cursor);
});
readOnlyProp('cursorVisible', function () {
	return this.$active;
});
readOnlyProp('acceptableInput', function () {
	return this.validator === null || this.validator === undefined || this.validator.accepts(this.text);
});
readOnlyProp('canUndo', function () {
	return this.$undo.length > 0 && (this.$multi || !this.$readOnly);
});
readOnlyProp('canRedo', function () {
	return this.$redo.length > 0 && (this.$multi || !this.$readOnly);
});
readOnlyProp('canPaste', function () {
	return !this.$readOnly && hooks.clipboardRead().text !== '';
});

// `Shortcut`: a key sequence that works wherever the focus is (the engine looks for it in dispatchKey, before the item that has the
// focus gets the key; a text editor keeps the keys of editing for itself). `sequence` is a text ("Ctrl+Z", "Esc") or a StandardKey,
// `sequences` a list of them; a sequence that is not valid never activates. Two enabled shortcuts of the same sequence activate none
// of them: the one that was made last gets `activatedAmbiguously`. The visibility of the parent does not matter, and `context` is
// not looked at (there is one window).
export class Shortcut extends Item {
	constructor() {
		super();
		this.$typeName = 'Shortcut';
		this.$nonVisual = true;
		this.$sequence = '';
		this.$sequences = [];
		this.$sequencesSet = false;
		this.$enabled = true;
		this.$context = 1; // Qt.WindowShortcut
		this.$autoRepeat = true;
		this.$parsed = null;
		this.$declareSignal('activated', []);
		this.$declareSignal('activatedAmbiguously', []);
	}

	// The valid sequences it listens to: [{ key, modifiers }, ...] of the first step of each, and the text of the first one.
	$sequenceList() {
		if (this.$parsed !== null) return this.$parsed;
		const values = this.$sequencesSet ? this.$sequences.concat(this.$sequence === '' ? [] : [this.$sequence]) : [this.$sequence];
		const combos = [];
		let text = '';
		for (const value of values) {
			const parsed = parseKeySequence(typeof value === 'number' ? (STANDARD_KEYS.find((entry) => entry[1] === value) || [])[2] : value);
			if (parsed === null) continue;
			// a sequence of several steps waits for all of them; only its first step is known here, and it never activates
			if (parsed.steps.length === 1) combos.push(parsed.steps[0]);
			if (text === '') text = parsed.text;
		}
		this.$parsed = { combos, text };
		return this.$parsed;
	}

	$matches(key, modifiers) {
		for (const combo of this.$sequenceList().combos) if (combo.key === key && combo.modifiers === modifiers) return true;
		return false;
	}
}

defineProp(
	Shortcut.prototype,
	'sequence',
	function () {
		// with `sequences` set, Qt has no `sequence`
		return this.$sequencesSet && this.$sequence === '' ? undefined : this.$sequence;
	},
	function (value) {
		this.$sequence = typeof value === 'number' ? value : toStr(value);
		this.$parsed = null;
	},
	true,
);
defineProp(
	Shortcut.prototype,
	'sequences',
	function () {
		return this.$sequences;
	},
	function (value) {
		this.$sequences = Array.from(value || []);
		this.$sequencesSet = true;
		this.$parsed = null;
	},
	true,
);
defineField(Shortcut.prototype, 'enabled', '$enabled', toBool);
defineField(Shortcut.prototype, 'autoRepeat', '$autoRepeat', toBool);
defineField(Shortcut.prototype, 'context', '$context', toFloat);
defineReadOnly(Shortcut.prototype, 'nativeText', function () {
	return this.$sequenceList().text;
});
defineReadOnly(Shortcut.prototype, 'portableText', function () {
	return this.$sequenceList().text;
});

// `TestCase` of QtTest, as far as the tests of the keyboard need it: keyPress, keyRelease and keyClick send the keys to the item that
// has the focus the way the keyboard of a window does (a modifier is a key of its own, pressed before the key and released after it).
export class TestCase extends Item {
	constructor(engine) {
		super();
		this.$typeName = 'TestCase';
		this.$nonVisual = true;
		this.$engine = engine;
		this.$name = '';
		this.$when = true;
	}

	$send(key, modifiers, down) {
		const modifierKeys = [
			[MODIFIERS.ShiftModifier, KEY.Key_Shift],
			[MODIFIERS.ControlModifier, KEY.Key_Control],
			[MODIFIERS.AltModifier, KEY.Key_Alt],
			[MODIFIERS.MetaModifier, KEY.Key_Meta],
		].filter(([bit]) => (modifiers & bit) !== 0);
		const withModifiers = (extra) => qtKeyToDom(extra, modifiers);
		if (down) {
			for (const [, modifierKey] of modifierKeys) this.$engine.dispatchKey(withModifiers(modifierKey), true);
			this.$engine.dispatchKey(withModifiers(key), true);
		} else {
			this.$engine.dispatchKey(withModifiers(key), false);
			for (const [, modifierKey] of modifierKeys.reverse()) this.$engine.dispatchKey(withModifiers(modifierKey), false);
		}
	}

	keyPress(key, modifiers = 0) {
		this.$send(toFloat(key), toFloat(modifiers), true);
	}

	keyRelease(key, modifiers = 0) {
		this.$send(toFloat(key), toFloat(modifiers), false);
	}

	keyClick(key, modifiers = 0) {
		this.$send(toFloat(key), toFloat(modifiers), true);
		this.$send(toFloat(key), toFloat(modifiers), false);
	}

	// The mouse of a test: the pointer of a window that the comparison runner provides (`engine.pointerDriver`), the positions are in the
	// coordinates of `item`, a delay (ms) lets the time of the window pass before the event, and `wait` lets it pass.
	$pointer() {
		const driver = this.$engine.pointerDriver;
		if (driver === null || driver === undefined) // without a window the mouse of QtTest fails as it does under offscreen qml (see the `mouseMove` of the globals)
			throw new Error('QtQuickTest::fail');
		return driver;
	}

	$pointerAt(item, x, y) {
		this.$pointer().sync();
		return [item.$sx + toFloat(x), item.$sy + toFloat(y)];
	}

	// Qt.LeftButton is the name 'LeftButton' in the engine, 1 in Qt: the number of Qt (1 left, 2 right, 4 middle) goes on.
	$buttonNumber(button) {
		if (typeof button === 'string') return { LeftButton: 1, RightButton: 2, MiddleButton: 4 }[button] || 1;
		return toFloat(button);
	}

	mousePress(item, x = 0, y = 0, button = 1, modifiers = 0, delay = -1) {
		const driver = this.$pointer();
		if (delay > 0) driver.advance(delay);
		const [px, py] = this.$pointerAt(item, x, y);
		driver.down(px, py, this.$buttonNumber(button));
	}

	mouseRelease(item, x = 0, y = 0, button = 1, modifiers = 0, delay = -1) {
		const driver = this.$pointer();
		if (delay > 0) driver.advance(delay);
		const [px, py] = this.$pointerAt(item, x, y);
		driver.up(px, py, this.$buttonNumber(button));
	}

	mouseMove(item, x = 0, y = 0, delay = -1, buttons = 0) {
		const driver = this.$pointer();
		if (delay > 0) driver.advance(delay);
		const [px, py] = this.$pointerAt(item, x, y);
		driver.move(px, py);
	}

	mouseClick(item, x = 0, y = 0, button = 1, modifiers = 0, delay = -1) {
		this.mousePress(item, x, y, button, modifiers, delay);
		this.mouseRelease(item, x, y, button, modifiers, delay);
	}

	wait(ms = 0) {
		this.$pointer().advance(toFloat(ms));
	}
}
defineProp(
	TestCase.prototype,
	'name',
	function () {
		return this.$name;
	},
	function (value) {
		this.$name = toStr(value);
	},
	true,
);
defineProp(
	TestCase.prototype,
	'when',
	function () {
		return this.$when;
	},
	function (value) {
		this.$when = toBool(value);
	},
	true,
);
defineReadOnly(TestCase.prototype, 'windowShown', () => true, undefined, true);
defineReadOnly(TestCase.prototype, 'running', () => true, undefined, true);

// ----- Timer -----

export class Timer extends Item {
	constructor(engine) {
		super();
		this.$typeName = 'Timer';
		this.$nonVisual = true;
		this.$engine = engine;
		this.$interval = 1000;
		this.$running = false;
		this.$repeat = false;
		this.$deadline = 0;
		this.$declareSignal('triggered', []);
	}

	start() {
		this.$running = true;
		this.$deadline = this.$engine.time + this.$interval / 1000;
		this.$update();
	}

	stop() {
		this.$running = false;
		this.$update();
	}

	restart() {
		this.start();
	}
}

defineProp(
	Timer.prototype,
	'interval',
	function () {
		return this.$interval;
	},
	function (v) {
		const interval = Number(v);
		if (!Number.isFinite(interval) || interval < 0 || interval > 2147483647) {
			throw new QmlError('Timer.interval must be a non-negative integer');
		}
		this.$interval = Math.trunc(interval);
		if (this.$running) this.$deadline = this.$engine.time + this.$interval / 1000;
	},
);
defineProp(
	Timer.prototype,
	'running',
	function () {
		return this.$running;
	},
	function (v) {
		this.$running = toBool(v);
		this.$deadline = this.$engine.time + this.$interval / 1000;
	},
);
defineProp(
	Timer.prototype,
	'repeat',
	function () {
		return this.$repeat;
	},
	function (v) {
		this.$repeat = toBool(v);
	},
);

// ----- Gradient -----

// `Gradient { GradientStop { position: ..; color: .. } ... }`: used by Rectangle.gradient.
export class Gradient extends Item {
	constructor() {
		super();
		this.$typeName = 'Gradient';
		this.$nonVisual = true;
		this.$orientation = 'Vertical';
	}

	// The stops sorted by position, with the position clamped to 0..1.
	get $stops() {
		const stops = [];
		for (const child of this.$children) {
			if (child instanceof GradientStop) stops.push({ p: Math.min(Math.max(child.$position, 0), 1), color: child.$color });
		}
		return stops.sort((a, b) => a.p - b.p);
	}
}

defineField(Gradient.prototype, 'orientation', '$orientation', (v) => (v === 'Horizontal' ? 'Horizontal' : 'Vertical'));

export class GradientStop extends Item {
	constructor() {
		super();
		this.$typeName = 'GradientStop';
		this.$nonVisual = true;
		this.$position = 0;
		this.$color = WHITE;
	}
}

defineField(GradientStop.prototype, 'position', '$position', toFloat);
defineProp(
	GradientStop.prototype,
	'color',
	function () {
		return colorToString(this.$color);
	},
	function (v) {
		this.$color = toColor(v);
		this.$update();
	},
);

// ----- Animations -----

export const ANIMATION_TYPES = new Set([
	'PauseAnimation', 'NumberAnimation', 'PropertyAnimation', 'ColorAnimation', 'RotationAnimation', 'SmoothedAnimation',
	'SpringAnimation', 'Vector3dAnimation', 'SequentialAnimation', 'ParallelAnimation',
]);

// All animation types. A leaf animation moves `property` of `target` linearly from `from` to `to` in
// `duration` ms (an easing curve is not applied); a Sequential/ParallelAnimation runs its child animations;
// a PauseAnimation only waits. The engine ticks the running animations with its clock.
// The curves of QEasingCurve (qeasingcurve.cpp): the progress 0..1 of the time as a progress of the value. `type` is the number of Easing.*;
// the curves that are no function of the time (InCurve ...) and the spline are linear.
const EASING_FAMILIES = [null, 'Quad', 'Cubic', 'Quart', 'Quint', 'Sine', 'Expo', 'Circ', 'Elastic', 'Back', 'Bounce'];
const EASING_IN = {
	Quad: (t) => t * t,
	Cubic: (t) => t * t * t,
	Quart: (t) => t * t * t * t,
	Quint: (t) => t * t * t * t * t,
	Sine: (t) => -Math.cos((t * Math.PI) / 2) + 1,
	Expo: (t) => (t === 0 ? 0 : 2 ** (10 * (t - 1)) - 0.001),
	Circ: (t) => -(Math.sqrt(1 - t * t) - 1),
};
const EASING_OUT = {
	Quad: (t) => -t * (t - 2),
	Cubic: (t) => (t - 1) ** 3 + 1,
	Quart: (t) => -((t - 1) ** 4 - 1),
	Quint: (t) => (t - 1) ** 5 + 1,
	Sine: (t) => Math.sin((t * Math.PI) / 2),
	Expo: (t) => (t === 1 ? 1 : 1.001 * (-(2 ** (-10 * t)) + 1)),
	Circ: (t) => Math.sqrt(1 - (t - 1) * (t - 1)),
};
function elasticParameters(amplitude, period, fallback) {
	const p = period > 0 ? period : fallback;
	let a = amplitude;
	let s;
	if (a < 1) {
		a = 1;
		s = p / 4;
	} else {
		s = (p / (2 * Math.PI)) * Math.asin(1 / a);
	}
	return { a, s, p };
}
function bounceOut(t) {
	if (t < 1 / 2.75) return 7.5625 * t * t;
	if (t < 2 / 2.75) {
		t -= 1.5 / 2.75;
		return 7.5625 * t * t + 0.75;
	}
	if (t < 2.5 / 2.75) {
		t -= 2.25 / 2.75;
		return 7.5625 * t * t + 0.9375;
	}
	t -= 2.625 / 2.75;
	return 7.5625 * t * t + 0.984375;
}
function easingIn(family, t, amplitude, overshoot, period) {
	if (family === 'Elastic') {
		if (t === 0) return 0;
		if (t === 1) return 1;
		const { a, s, p } = elasticParameters(amplitude, period, 0.3);
		t -= 1;
		return -(a * 2 ** (10 * t) * Math.sin(((t - s) * 2 * Math.PI) / p));
	}
	if (family === 'Back') return t * t * ((overshoot + 1) * t - overshoot);
	if (family === 'Bounce') return 1 - bounceOut(1 - t);
	return EASING_IN[family](t);
}
function easingOut(family, t, amplitude, overshoot, period) {
	if (family === 'Elastic') {
		if (t === 0) return 0;
		if (t === 1) return 1;
		const { a, s, p } = elasticParameters(amplitude, period, 0.3);
		return a * 2 ** (-10 * t) * Math.sin(((t - s) * 2 * Math.PI) / p) + 1;
	}
	if (family === 'Back') {
		t -= 1;
		return t * t * ((overshoot + 1) * t + overshoot) + 1;
	}
	if (family === 'Bounce') return bounceOut(t);
	return EASING_OUT[family](t);
}
export function easingValue(type, t, amplitude = 1, overshoot = 1.70158, period = 0.3) {
	if (!(type >= 1 && type <= 40) || t <= 0 || t >= 1) return t < 0 ? 0 : t > 1 ? 1 : t;
	const family = EASING_FAMILIES[Math.floor((type - 1) / 4) + 1];
	const kind = (type - 1) % 4; // 0 in, 1 out, 2 in-out, 3 out-in
	if (kind === 0) return easingIn(family, t, amplitude, overshoot, period);
	if (kind === 1) return easingOut(family, t, amplitude, overshoot, period);
	if (kind === 2) {
		if (family === 'Elastic') {
			const { a, s, p } = elasticParameters(amplitude, period, 0.3 * 1.5);
			t *= 2;
			if (t < 1) {
				t -= 1;
				return -0.5 * (a * 2 ** (10 * t) * Math.sin(((t - s) * 2 * Math.PI) / p));
			}
			t -= 1;
			return a * 2 ** (-10 * t) * Math.sin(((t - s) * 2 * Math.PI) / p) * 0.5 + 1;
		}
		if (family === 'Back') {
			const s = overshoot * 1.525;
			t *= 2;
			if (t < 1) return 0.5 * (t * t * ((s + 1) * t - s));
			t -= 2;
			return 0.5 * (t * t * ((s + 1) * t + s) + 2);
		}
		return t < 0.5 ? 0.5 * easingIn(family, 2 * t, amplitude, overshoot, period) : 0.5 + 0.5 * easingOut(family, 2 * t - 1, amplitude, overshoot, period);
	}
	// OutInElastic follows the samples of Qt (6.11) with the amplitude doubled
	if (family === 'Elastic') amplitude *= 2;
	return t < 0.5 ? 0.5 * easingOut(family, 2 * t, amplitude, overshoot, period) : 0.5 + 0.5 * easingIn(family, 2 * t - 1, amplitude, overshoot, period);
}

// `easing.type`, `easing.amplitude`, `easing.overshoot`, `easing.period` of an animation.
class EasingGroup {
	constructor(owner) {
		this.$owner = owner;
		this.$type = 0;
		this.$amplitude = 1;
		this.$overshoot = 1.70158;
		this.$period = 0.3;
	}
}
EasingGroup.prototype.$group = 'easing';
for (const [name, field] of [['type', '$type'], ['amplitude', '$amplitude'], ['overshoot', '$overshoot'], ['period', '$period']]) {
	defineGroupProp(
		EasingGroup.prototype,
		'easing',
		name,
		function () {
			return this[field];
		},
		function (value) {
			this[field] = toFloat(value);
		},
	);
}

export class Animation extends Item {
	constructor(engine, kind) {
		super();
		this.$typeName = kind;
		this.$nonVisual = true;
		this.$engine = engine;
		this.$kind = kind;
		this.$duration = 250;
		this.$loops = 1;
		this.$running = false;
		this.$paused = false;
		this.$target = null;
		this.$property = kind === 'RotationAnimation' ? 'rotation' : '';
		this.$properties = '';
		this.$from = undefined;
		this.$to = undefined;
		this.$began = 0;
		this.$pausedAt = 0;
		this.$captured = null;
		this.$easing = new EasingGroup(this);
		this.$declareSignal('started', []);
		this.$declareSignal('stopped', []);
		this.$declareSignal('finished', []);
	}

	get $isGroup() {
		return this.$kind === 'SequentialAnimation' || this.$kind === 'ParallelAnimation';
	}

	$animations() {
		return this.$children.filter((child) => child instanceof Animation);
	}

	$totalDuration() {
		if (!this.$isGroup) return Math.max(0, this.$duration);
		const durations = this.$animations().map((a) => a.$totalDuration() * (a.$loops > 0 ? a.$loops : 1));
		if (this.$kind === 'SequentialAnimation') return durations.reduce((sum, d) => sum + d, 0);
		return durations.reduce((max, d) => Math.max(max, d), 0);
	}

	$resolveTarget() {
		if (this.$target !== null && typeof this.$target === 'object') return this.$target;
		let p = this.$parent;
		while (p instanceof Animation) {
			if (p.$target !== null && typeof p.$target === 'object') return p.$target;
			p = p.$parent;
		}
		return p;
	}

	$propertyNames() {
		const names = [];
		for (const text of [this.$property, this.$properties]) {
			for (const name of String(text || '').split(',')) {
				if (name.trim() !== '') names.push(name.trim());
			}
		}
		return names;
	}

	$reset() {
		this.$captured = null;
		for (const child of this.$animations()) child.$reset();
	}

	// True while this animation changes something that can be seen: a PauseAnimation never does,
	// and the target of the others must not be hidden (by itself or by an ancestor).
	$isVisuallyActive() {
		if (this.$kind === 'PauseAnimation') return false;
		if (this.$isGroup) return this.$animations().some((child) => child.$isVisuallyActive());
		const target = this.$resolveTarget();
		return target !== null && target !== undefined && !(target instanceof Item && target.visible === false);
	}

	// Applies the state at `t` ms after the start. An intermediate state of a hidden target is skipped:
	// writing it would only dirty the scene for a frame nobody can see. The final state is always written.
	$apply(t, intermediate = false) {
		if (this.$kind === 'PauseAnimation') return;
		if (this.$isGroup) {
			const children = this.$animations();
			if (this.$kind === 'ParallelAnimation') {
				for (const child of children) child.$apply(Math.min(t, child.$totalDuration()), intermediate);
				return;
			}
			let rest = t;
			for (const child of children) {
				const d = child.$totalDuration();
				child.$apply(Math.min(rest, d), intermediate);
				if (rest <= d) break;
				rest -= d;
			}
			return;
		}
		const target = this.$resolveTarget();
		if (target === null || target === undefined || this.$to === undefined) return;
		if (intermediate && target instanceof Item && target.visible === false) return;
		const linear = this.$duration > 0 ? Math.min(Math.max(t / this.$duration, 0), 1) : 1;
		const curve = this.$easing;
		const progress = curve.$type === 0 ? linear : easingValue(curve.$type, linear, curve.$amplitude, curve.$overshoot, curve.$period);
		if (this.$captured === null) this.$captured = Object.create(null);
		// Animation writes are not script assignments: they must not drop a binding on the
		// animated property (width/opacity/… are in BREAKS_BINDING for real script writes).
		hooks.engineWrite++;
		try {
			for (const name of this.$propertyNames()) {
				if (!(name in this.$captured)) this.$captured[name] = target[name];
				const from = this.$from !== undefined ? this.$from : this.$captured[name];
				const to = this.$to;
				const value = typeof from === 'number' && typeof to === 'number' ? from + (to - from) * progress : progress >= 1 ? to : from;
				if (target[name] !== value) target[name] = value;
			}
		} finally {
			hooks.engineWrite--;
		}
	}

	$tick(now) {
		if (!this.$running || this.$paused) return;
		const total = this.$totalDuration();
		const elapsed = Math.max(0, (now - this.$began) * 1000);
		const loops = this.$loops === 0 ? 1 : this.$loops;
		if (total <= 0 || (loops > 0 && elapsed >= total * loops)) {
			this.$apply(total);
			this.$finish();
			return;
		}
		this.$apply(elapsed % total, true);
	}

	$finish() {
		this.$running = false;
		this.$engine.animations.delete(this);
		this.$emit('stopped');
		this.$emit('finished');
		this.$update();
	}

	start() {
		if (this.$running) return;
		this.$running = true;
		this.$paused = false;
		this.$began = this.$engine.time;
		this.$reset();
		this.$engine.animations.add(this);
		this.$emit('started');
		// A PauseAnimation has no visual effect until `finished`; dirtying the scene on every
		// CustomTooltip.show() restart (each mouse move) would flicker the whole gallery.
		if (this.$kind !== 'PauseAnimation') this.$update();
	}

	stop() {
		if (!this.$running) return;
		this.$running = false;
		this.$engine.animations.delete(this);
		this.$emit('stopped');
		if (this.$kind !== 'PauseAnimation') this.$update();
	}

	restart() {
		if (this.$kind === 'PauseAnimation' && this.$running && !this.$paused) {
			this.$began = this.$engine.time;
			this.$reset();
			return;
		}
		this.stop();
		this.start();
	}

	pause() {
		if (this.$running && !this.$paused) {
			this.$paused = true;
			this.$pausedAt = this.$engine.time;
		}
	}

	resume() {
		if (this.$running && this.$paused) {
			this.$began += this.$engine.time - this.$pausedAt;
			this.$paused = false;
		}
	}

	complete() {
		if (!this.$running) return;
		this.$apply(this.$totalDuration());
		this.$finish();
	}
}

defineField(Animation.prototype, 'duration', '$duration', toFloat);
defineReadOnly(
	Animation.prototype,
	'easing',
	function () {
		return this.$easing;
	},
	undefined,
	true,
);
defineField(Animation.prototype, 'loops', '$loops', toFloat);
defineField(Animation.prototype, 'property', '$property', (v) => (v === undefined || v === null ? '' : String(v)));
defineField(Animation.prototype, 'properties', '$properties', (v) => (v === undefined || v === null ? '' : String(v)));
defineField(Animation.prototype, 'from', '$from', (v) => v);
defineField(Animation.prototype, 'to', '$to', (v) => v);
defineField(Animation.prototype, 'target', '$target', (v) => (v === undefined ? null : v));
defineProp(
	Animation.prototype,
	'running',
	function () {
		return this.$running;
	},
	function (v) {
		if (toBool(v)) this.start();
		else this.stop();
	},
);
defineProp(
	Animation.prototype,
	'paused',
	function () {
		return this.$paused;
	},
	function (v) {
		if (toBool(v)) this.pause();
		else this.resume();
	},
);

// ----- Models -----

const isRecord = (value) => value !== null && typeof value === 'object' && !Array.isArray(value) && !(value instanceof Date) && !(value instanceof Item);

// The number of rows of a model: a number, an array, a ListModel or a TreeItemModel.
export function modelCount(model) {
	if (typeof model === 'number') return Number.isFinite(model) && model >= 1 ? Math.trunc(model) : 0;
	if (model instanceof ListModel || model instanceof TreeItemModel) return model.$rows.length;
	if (Array.isArray(model)) return model.length;
	return 0;
}

// Changes when rows are added, removed or replaced (an array is recognized by its length only).
export function modelVersion(model) {
	if (model instanceof ListModel || model instanceof TreeItemModel) return model.$version;
	if (Array.isArray(model)) return model.length;
	return 0;
}

// The variables a delegate sees for row `index`: `index`, `modelData`, `model` and one variable per role.
export function modelScopeData(model, index) {
	const raw = typeof model === 'number' ? index : model instanceof ListModel || model instanceof TreeItemModel ? model.$rows[index] : Array.isArray(model) ? model[index] : undefined;
	const roles = isRecord(raw) ? (model instanceof TreeItemModel ? new Proxy(raw, {
		get: (target, key) => Object.prototype.hasOwnProperty.call(target, key) ? model.getData(key, index) : target[key],
	}) : raw) : {};
	const modelData = model instanceof TreeItemModel && isRecord(raw) ? roles : raw;
	const proxy = new Proxy(roles, {
		get: (target, key) => (key === 'index' ? index : key === 'modelData' ? modelData : target[key]),
		set: (target, key, value) => {
			target[key] = value;
			markReaders(model, '$rows');
			hooks.touch();
			return true;
		},
		has: (target, key) => key === 'index' || key === 'modelData' || key in target,
	});
	return { index, modelData, model: proxy, roles, source: model };
}

// A binding that reads a role of a delegate follows the rows of the model; the model announces every change of them.
// The rows of an array change without a word, and the wrapper `getData` makes of a nested value is made anew each time.
export function readRows(model) {
	if (hooks.reading === null || typeof model === 'number' || model === null || model === undefined) return;
	if (model instanceof ListModel || (model instanceof TreeItemModel && model.$wrapped !== true)) noteRead(model, '$rows', true);
	else readUntracked('rows');
}

// `ListModel { ListElement { role: value } ... }` with the usual script interface.
export class ListModel extends Item {
	constructor() {
		super();
		this.$typeName = 'ListModel';
		this.$nonVisual = true;
		this.$rows = [];
		this.$version = 0;
		this.$notedCount = 0;
		// How many Repeaters currently use this model. syncModelNow is a no-op at 0 so Table
		// heightModel.append (thousands of times, no Repeater) stays cheap.
		this.$syncWatchers = 0;
	}

	// Takes the ListElement children as rows.
	$collect() {
		for (const child of this.$children) {
			if (child.$row !== undefined) this.$rows.push(child.$row);
		}
		this.$children = [];
		this.$touch(true);
	}

	// A model that was just made has no readers that cannot be told about it, so it does not move `dataEpoch`: a row of a table with a
	// ListModel of its own would otherwise run the bindings of the rows of all the other models again, for every row that is built.
	$touch(fresh = false) {
		this.$version++;
		if (!fresh) hooks.touch();
		markReaders(this, '$rows');
		markReaders(this, 'count');
		notifyViews(this);
		if (hooks.syncModel !== null) hooks.syncModel(this);
		this.$emitCount();
	}

	// `onCountChanged` runs before the next line of the script that changed the model.
	// Rows taken from ListElement children are the initial count: the handler's baseline moves with them.
	$emitCount() {
		const count = this.$rows.length;
		if (this.$notedCount === count) return;
		this.$notedCount = count;
		if (this.$constructing) {
			const list = this.$chg === undefined ? undefined : this.$chg.get('count');
			if (list !== undefined) {
				for (const handler of list) {
					handler.last = count;
					handler.hasLast = true;
				}
			}
			return;
		}
		noteWrite(this, 'count');
		if (hooks.changed === null) return;
		if (hooks.engineWrite > 0 && (hooks.completing === null || !hooks.completing())) return;
		hooks.changed(this, 'count');
	}

	append(value) {
		for (const row of Array.isArray(value) ? value : [value]) {
			if (isRecord(row)) this.$rows.push({ ...row });
		}
		this.$touch();
	}

	// One row, or an array of rows that go in one after another, as for append().
	insert(index, value) {
		const rows = [];
		for (const row of Array.isArray(value) ? value : [value]) {
			if (isRecord(row)) rows.push({ ...row });
		}
		if (rows.length === 0) return;
		this.$rows.splice(Math.min(Math.max(Math.trunc(index), 0), this.$rows.length), 0, ...rows);
		this.$touch();
	}

	remove(index, count = 1) {
		if (index < 0 || index >= this.$rows.length) return;
		this.$rows.splice(Math.trunc(index), Math.max(1, Math.trunc(count)));
		this.$touch();
	}

	clear() {
		if (this.$rows.length === 0) return;
		this.$rows = [];
		this.$touch();
	}

	get(index) {
		return this.$rows[index];
	}

	set(index, value) {
		const row = this.$rows[index];
		if (row === undefined || !isRecord(value)) return;
		let grew = false;
		for (const key of Object.keys(value)) {
			if (!(key in row)) grew = true;
			row[key] = value[key];
		}
		if (grew) {
			this.$version++;
			notifyViews(this);
		}
		markReaders(this, '$rows');
		hooks.touch();
	}

	setProperty(index, key, value) {
		const row = this.$rows[index];
		if (row === undefined) return;
		if (!(key in row)) {
			this.$version++;
			notifyViews(this);
		}
		row[key] = value;
		markReaders(this, '$rows');
		// A binding that reads the role (`active: model.loaded`) runs before the next line, as in Qt: the view that sets a role and
		// asks for the item that the role switches on gets it.
		noteWrite(this, '$rows');
		hooks.touch();
	}

	move(from, to, count = 1) {
		if (from < 0 || to < 0 || from + count > this.$rows.length || to + count > this.$rows.length) return;
		const moved = this.$rows.splice(from, count);
		this.$rows.splice(to, 0, ...moved);
		this.$touch();
	}

	sync() {}
}

defineReadOnly(
	ListModel.prototype,
	'count',
	function () {
		return this.$rows.length;
	},
	undefined,
	true,
);

// `Repeater` for any model. The engine creates the delegates (as siblings, right after the repeater) and
// rebuilds them when the model changes.
export class Repeater extends Item {
	constructor() {
		super();
		this.$typeName = 'Repeater';
		this.$nonVisual = true;
		this.$model = 0;
		this.$delegate = null; // { def, scope, depth }, set by the engine
		this.$built = [];
		this.$lastModel = undefined;
		this.$lastVersion = -1;
		this.$lastCount = -1;
		this.$declareSignal('itemAdded', ['index', 'item']);
		this.$declareSignal('itemRemoved', ['index', 'item']);
	}

	itemAt(index) {
		return this.$built[index] || null;
	}
}

defineProp(
	Repeater.prototype,
	'delegate',
	function () {
		return this.$component === undefined ? null : this.$component;
	},
	function (value) {
		if (this.$component === value) return;
		this.$component = value;
		// An inline `delegate: Item {}` is also stored by the engine as a definition. A Component
		// assigned later replaces that definition, and the new items must exist before the next line.
		if (value instanceof ComponentItem) this.$delegate = null;
		this.$update();
		if (!this.$constructing && value instanceof ComponentItem && hooks.syncRepeater !== null) hooks.syncRepeater(this);
	},
);
function noteListModelWatcher(model, delta) {
	if (model instanceof ListModel) model.$syncWatchers += delta;
}

defineProp(
	Repeater.prototype,
	'model',
	function () {
		return this.$model;
	},
	function (v) {
		if (v !== this.$model) {
			noteListModelWatcher(this.$model, -1);
			this.$model = v;
			noteListModelWatcher(v, 1);
			this.$update();
			// As in Qt the delegates of the new model are there before the next line of the script. The first delegates are made as
			// before, when the engine goes over its repeaters ($lastCount is -1 until then).
			if (this.$lastCount >= 0 && hooks.syncRepeater !== null) hooks.syncRepeater(this);
		}
	},
	true,
);
defineReadOnly(Repeater.prototype, 'count', function () {
	return this.$built.length;
});

// `Instantiator` (QtQml): makes an object of the delegate for every row of the model, like a Repeater does for items. The objects are
// not drawn (a QtObject, a MenuItem); `objectAdded(index, object)` / `objectRemoved(index, object)` are the signals of itemAdded / itemRemoved,
// `objectAt(index)` is itemAt. While `active` is false there are no objects.
export class Instantiator extends Repeater {
	constructor() {
		super();
		this.$typeName = 'Instantiator';
		this.$active = true;
		this.$declareSignal('objectAdded', ['index', 'object']);
		this.$declareSignal('objectRemoved', ['index', 'object']);
		this.$rawModel = 0;
		Object.defineProperty(this, '$model', {
			get: () => (this.$active ? this.$rawModel : 0),
			set: (value) => {
				this.$rawModel = value;
			},
		});
	}

	$emit(name, args = []) {
		if (name === 'itemAdded') name = 'objectAdded';
		else if (name === 'itemRemoved') name = 'objectRemoved';
		super.$emit(name, args);
	}

	objectAt(index) {
		return this.itemAt(index);
	}
}
// A change of the model or of `active` makes the objects before the next line of the script, as in Qt.
defineProp(
	Instantiator.prototype,
	'model',
	function () {
		return this.$rawModel;
	},
	function (value) {
		if (value === this.$rawModel) return;
		noteListModelWatcher(this.$rawModel, -1);
		this.$model = value;
		noteListModelWatcher(value, 1);
		this.$update();
		if (!this.$constructing && hooks.syncRepeater !== null) hooks.syncRepeater(this);
	},
	true,
);
defineProp(
	Instantiator.prototype,
	'active',
	function () {
		return this.$active;
	},
	function (value) {
		const active = toBool(value);
		if (active === this.$active) return;
		this.$active = active;
		this.$update();
		if (!this.$constructing && hooks.syncRepeater !== null) hooks.syncRepeater(this);
	},
	true,
);

// A type the engine does not implement (Connections, an unknown component ...): an
// item that only keeps its properties and children, draws nothing and ignores unknown handlers.
export class Placeholder extends Item {
	constructor(typeName) {
		super();
		this.$typeName = typeName;
	}
}

// A non-visual object (`QtObject`): properties, signals, functions and child objects, nothing is drawn.
export class QtObject extends Item {
	constructor() {
		super();
		this.$typeName = 'QtObject';
		this.$nonVisual = true;
	}

	// The properties declared on the object (`property` and `property alias`) as name -> true, like the keys of `$properties` in JQML.
	get $properties() {
		const result = Object.create(null);
		if (this.$custom !== null) {
			for (const name of Object.keys(this.$custom)) result[name] = true;
		}
		if (this.$tAliases !== undefined) for (const name of this.$tAliases) result[name] = true;
		if (this.$aliases !== undefined) {
			for (const name of this.$aliases) result[name] = true;
		}
		return result;
	}

	getProperties() {
		return Object.keys(this.$properties);
	}
}

export class RegularExpressionValidator extends QtObject {
	constructor() {
		super();
		this.$typeName = 'RegularExpressionValidator';
		this.$expression = /.*/;
	}

	accepts(text) {
		const expression = this.regularExpression;
		const match = new RegExp(`(?:${expression.source})(?![\\s\\S])`, expression.flags.replace(/[gy]/g, '')).exec(String(text));
		return match !== null && match.index === 0 && match[0].length === String(text).length;
	}
}

defineField(RegularExpressionValidator.prototype, 'regularExpression', '$expression', (value) => {
	if (!(value instanceof RegExp)) throw new QmlError('regularExpression must be a regular expression');
	return value;
});

// `IntValidator`: an integer from `bottom` to `top`.
export class IntValidator extends QtObject {
	constructor() {
		super();
		this.$typeName = 'IntValidator';
		for (const [name, initial] of [['bottom', -2147483648], ['top', 2147483647], ['locale', '']]) this.$defineCustom(name, initial);
	}

	accepts(text) {
		const value = String(text).trim();
		if (!/^[+-]?\d+$/.test(value)) return false;
		const number = Number(value);
		return number >= this.bottom && number <= this.top;
	}
}

// `DoubleValidator`: a number from `bottom` to `top` with at most `decimals` digits after the decimal point of the locale
// (the one of the browser, as Qt.locale(); '.' for the locale "C"). `notation`: 0 standard, 1 scientific (the default).
export class DoubleValidator extends QtObject {
	constructor() {
		super();
		this.$typeName = 'DoubleValidator';
		for (const [name, initial] of [['bottom', -Infinity], ['top', Infinity], ['decimals', 1000], ['notation', 1], ['locale', '']]) {
			this.$defineCustom(name, initial);
		}
	}

	accepts(text) {
		const point = this.locale === 'C' ? '.' : (1.5).toLocaleString().charAt(1);
		const value = String(text).trim().replace(point, '.');
		const pattern = this.notation === 0 ? /^[+-]?(\d*)(?:\.(\d*))?$/ : /^[+-]?(\d*)(?:\.(\d*))?(?:[eE][+-]?\d+)?$/;
		const match = pattern.exec(value);
		if (match === null || (match[1] === '' && !match[2])) return false;
		if (match[2] !== undefined && match[2].length > this.decimals) return false;
		const number = Number(value);
		return Number.isFinite(number) && number >= this.bottom && number <= this.top;
	}
}

// The data model of ImtCore (`TreeItemModel`): a list of rows, each row is a map key -> value, where a value
// is a plain value or a nested model. Only the commonly used part of its interface is implemented.
/* probe-xhr */ if (typeof XMLHttpRequest !== 'undefined') { const open = XMLHttpRequest.prototype.open; XMLHttpRequest.prototype.open = function () { const r = open.apply(this, arguments); if (XMLHttpRequest.QMLAuthToken) this.setRequestHeader('X-authentication-token', XMLHttpRequest.QMLAuthToken); return r; }; }
export class TreeItemModel extends Item {
	refresh() {}
	constructor() {
		super();
		this.$typeName = 'TreeItemModel';
		this.$nonVisual = true;
		this.$rows = [];
		this.$version = 0;
		this.$declareSignal('modelChanged', ['topLeft', 'bottomRight', 'roles']);
	}

	$touch() {
		this.$version++;
		hooks.touch();
		markReaders(this, '$rows');
		markReaders(this, 'count');
		if (this.$updatesOff === true) return;
		notifyViews(this);
		if (this.$sigs.get('modelChanged').handlers.length > 0) this.$emit('modelChanged', []);
	}

	// The model that holds this one as the value of a key (CTreeItemModel::GetParent), null for the top one.
	getParent() {
		return this.$ownerModel || null;
	}

	// While it is false the model does not tell its views and handlers about changes (m_isUpdateEnabled); the data is written all the same.
	setUpdateEnabled(enabled) {
		this.$updatesOff = !toBool(enabled);
	}

	$adopt(value) {
		if (value instanceof TreeItemModel && value !== this && !value.$wrapped) value.$ownerModel = this;
		return value;
	}

	static $wrap(value) {
		if (value instanceof TreeItemModel) return value;
		const model = new TreeItemModel();
		model.$rows = Array.isArray(value) ? value : [value];
		model.$wrapped = true; // made anew on every read: nothing can follow it
		return model;
	}

	$ensureRow(index) {
		while (this.$rows.length <= index) this.$rows.push({});
		return this.$rows[index];
	}

	clear() {
		this.$rows = [];
		this.$touch();
	}

	createFromJson(text) {
		try {
			const value = typeof text === 'string' ? JSON.parse(text) : text;
			if (value === null || typeof value !== 'object') return false;
			this.$rows = Array.isArray(value) ? value.filter((row) => row !== null && typeof row === 'object' && !Array.isArray(row)) : [value];
			this.$touch();
			return true;
		} catch {
			return false;
		}
	}

	toJson() {
		return JSON.stringify(this.$rows.length === 1 ? this.$rows[0] : this.$rows, (key, value) => (value instanceof TreeItemModel ? (value.$rows.length === 1 ? value.$rows[0] : value.$rows) : value));
	}

	containsKey(key, index = 0) {
		const row = this.$rows[index];
		return row !== undefined && Object.prototype.hasOwnProperty.call(row, key);
	}

	// As the C++ model: a row or a key that is not there reads as undefined, not as an empty value
	getData(key, index = 0) {
		const row = this.$rows[index];
		if (row === undefined || !Object.prototype.hasOwnProperty.call(row, key)) return undefined;
		const value = row[key];
		return isRecord(value) || Array.isArray(value) ? TreeItemModel.$wrap(value) : value;
	}

	getTreeItemModel(key, index = 0) {
		const value = this.getData(key, index);
		return value instanceof TreeItemModel ? value : null;
	}

	setData(key, value, index = 0) {
		this.$ensureRow(index)[key] = this.$adopt(value);
		this.$touch();
		return true;
	}

	addTreeModel(key, index = 0) {
		const model = new TreeItemModel();
		this.$ensureRow(index)[key] = this.$adopt(model);
		this.$touch();
		return model;
	}

	// The C++ model takes the other model as the value of the key (it is not copied).
	setExternTreeModel(key, value, index = 0) {
		return this.setData(key, value, index);
	}

	insertNewItem(index) {
		const at = index === undefined || index > this.$rows.length ? this.$rows.length : index;
		this.$rows.splice(at, 0, {});
		this.$touch();
		return at;
	}

	// A row at `index` with the keys of the object; an index out of range is ignored (CTreeItemModel::InsertNewItemWithParameters).
	insertNewItemWithParameters(index, parameters) {
		if (!(index >= 0 && index <= this.$rows.length)) return;
		const row = {};
		for (const key of Object.keys(parameters || {})) row[key] = this.$adopt(parameters[key]);
		this.$rows.splice(index, 0, row);
		this.$touch();
	}

	removeItem(index) {
		if (index < 0 || index >= this.$rows.length) return false;
		this.$rows.splice(index, 1);
		this.$touch();
		return true;
	}

	getItemsCount() {
		return this.$rows.length;
	}

	get(index) {
		return this.$rows[index] === undefined ? {} : this.$rows[index];
	}

	getKeys(index = 0) {
		return this.$rows[index] === undefined ? [] : Object.keys(this.$rows[index]);
	}

	isValidData(key, index = 0) {
		return this.containsKey(key, index) && this.$rows[index][key] !== undefined && this.$rows[index][key] !== null;
	}

	// True if the value of the key is a nested model (a record or an array is one, getTreeItemModel wraps it), as in the C++ model.
	isTreeModel(key, index = 0) {
		return this.getTreeItemModel(key, index) !== null;
	}

	copyMe() {
		const model = new TreeItemModel();
		model.copy(this);
		return model;
	}

	copy(other) {
		if (other instanceof TreeItemModel) this.createFromJson(other.toJson());
	}

	// Replaces (or creates) the row `index` with a deep copy of the row `externalIndex` of `other`.
	copyItemDataFromModel(index, other, externalIndex = 0) {
		if (!(other instanceof TreeItemModel) || other.$rows[externalIndex] === undefined) return false;
		const source = new TreeItemModel();
		source.$rows = [other.$rows[externalIndex]];
		const clone = source.copyMe();
		this.$ensureRow(index);
		this.$rows[index] = clone.$rows[0] === undefined ? {} : clone.$rows[0];
		this.$touch();
		return true;
	}

	// The keys of the row `index` are set in the row `externalIndex` of `other` (the C++ CopyItemDataToModel): the values are not
	// copied deeply, a nested model is shared. false when the row has no keys, as in C++.
	copyItemDataToModel(index, other, externalIndex = 0) {
		const row = this.$rows[index];
		if (row === undefined || !(other instanceof TreeItemModel)) return false;
		let result = false;
		for (const key of Object.keys(row)) {
			result = other.setData(key, row[key], externalIndex);
			if (!result) break;
		}
		return result;
	}
}

defineReadOnly(
	TreeItemModel.prototype,
	'count',
	function () {
		return this.$rows.length;
	},
	undefined,
	true,
);

// `Component { ... }`: the definition is kept, nothing is instantiated. Also the result of
// `Qt.createComponent(url)`, whose definition is the root of another document and whose status may
// still be Loading (Null 0, Ready 1, Loading 2, Error 3, as Qt prints them).
export class ComponentItem extends Item {
	constructor() {
		super();
		this.$typeName = 'Component';
		this.$nonVisual = true;
		this.$def = null;
		this.$defScope = null;
		this.$url = '';
		this.$status = 1;
		this.$errorString = '';
		this.$declareSignal('statusChanged', []);
	}

	$setStatus(status, errorString = '') {
		if (this.$status === status && this.$errorString === errorString) return;
		this.$status = status;
		this.$errorString = errorString;
		this.$emit('statusChanged');
	}

	errorString() {
		return this.$errorString;
	}

	createObject(parent, props) {
		if (this.$status !== 1) {
			const reason = this.$status === 3 ? this.$errorString : this.$status === 2 ? 'the component is still loading, wait for statusChanged' : 'the component has no definition';
			hooks.report(new QmlError(reason), `Component.createObject('${this.$url}')`);
			return null;
		}
		return hooks.instantiate(this, parent, props);
	}
}

defineReadOnly(ComponentItem.prototype, 'status', function () {
	return this.$status;
});
defineReadOnly(ComponentItem.prototype, 'url', function () {
	return this.$url;
});
defineReadOnly(ComponentItem.prototype, 'progress', function () {
	return this.$status === 1 || this.$status === 3 ? 1 : 0;
});

// `Column`, `Row` and `Flow` (and the Layout variants): children are placed one after another.
export class Stack extends Item {
	constructor(kind) {
		super();
		this.$typeName = kind;
		this.$vertical = kind === 'Column' || kind === 'ColumnLayout';
		this.$flow = kind === 'Flow';
		// Qt: a RowLayout / ColumnLayout has 5 between its items unless it says otherwise, a positioner 0.
		this.$spacing = kind === 'ColumnLayout' || kind === 'RowLayout' ? 5 : 0;
		this.$padding = 0;
		// The implicit size a RowLayout / ColumnLayout last published (arrangeLinear); 0 until it is arranged, as in Qt.
		this.$contentW = 0;
		this.$contentH = 0;
	}

	static $size(child, vertical) {
		if (vertical) return child.$h > 0 ? child.$h : child.$ah > 0 ? child.$ah : child.$effH;
		return child.$w > 0 ? child.$w : child.$aw > 0 ? child.$aw : child.$effW;
	}

	// The size of a `Flow` whose width (height, for a vertical one) is known: the children wrap at it, as `$arrange` does.
	$flowContent(limit) {
		const pad = this.$padding > 0 ? this.$padding : 0;
		const vertical = this.$vertical;
		let pos = pad;
		let lineSize = 0;
		let longest = 0;
		let total = 0;
		let lines = 0;
		for (const child of this.$children) {
			if (!child.$visible || child.$nonVisual) continue;
			const along = Stack.$size(child, vertical);
			const across = Stack.$size(child, !vertical);
			if (along <= 0 || across <= 0) continue;
			if (pos > pad && pos + along > limit - pad) {
				total += lineSize;
				lines++;
				pos = pad;
				lineSize = 0;
			}
			longest = Math.max(longest, pos + along);
			pos += along + this.$spacing;
			lineSize = Math.max(lineSize, across);
		}
		if (lineSize > 0) {
			total += lineSize;
			lines++;
		}
		if (lines > 1) total += this.$spacing * (lines - 1);
		const main = longest + pad;
		const cross = total + 2 * pad;
		return vertical ? [cross, main] : [main, cross];
	}

	$content() {
		if (this.$flow) {
			const limit = this.$vertical ? (this.$h > 0 ? this.$h : this.$ah) : this.$w > 0 ? this.$w : this.$aw;
			if (limit > 0) return this.$flowContent(limit);
		}
		let main = 0;
		let cross = 0;
		let count = 0;
		for (const child of this.$children) {
			if (!child.$visible || child.$nonVisual) continue;
			const along = Stack.$size(child, this.$vertical);
			const across = Stack.$size(child, !this.$vertical);
			// A child with a zero side is not positioned and adds neither size nor spacing.
			if (along <= 0 || across <= 0) continue;
			main += along;
			cross = Math.max(cross, across);
			count++;
		}
		if (count > 1) main += this.$spacing * (count - 1);
		const pad = this.$padding > 0 ? this.$padding * 2 : 0;
		return this.$vertical ? [cross + pad, main + pad] : [main + pad, cross + pad];
	}

	get $implicitWidth() {
		// ColumnLayout and RowLayout publish their size from $arrange. A non-zero implicit width
		// here would be written by $resolve before the change signal can observe the 0 -> size step.
		if (this.$typeName === 'ColumnLayout' || this.$typeName === 'RowLayout') return 0;
		return this.$content()[0];
	}

	get $implicitHeight() {
		if (this.$typeName === 'ColumnLayout' || this.$typeName === 'RowLayout') return 0;
		return this.$content()[1];
	}

	$arrange() {
		if (this.$typeName === 'ColumnLayout' || this.$typeName === 'RowLayout') {
			arrangeLinear(this, this.$vertical);
			return;
		}
		const vertical = this.$vertical;
		const pad = this.$padding > 0 ? this.$padding : 0;
		let pos = pad;
		let lineStart = pad;
		let lineSize = 0;
		const limit = (vertical ? this.$ah : this.$aw) - pad;
		for (const child of this.$children) {
			if (!child.$visible || child.$nonVisual) continue;
			const mainSize = Stack.$size(child, vertical);
			const crossSize = Stack.$size(child, !vertical);
			if (mainSize <= 0 || crossSize <= 0) continue;
			if (this.$flow && pos > pad && pos + mainSize > limit) {
				lineStart += lineSize + this.$spacing;
				pos = pad;
				lineSize = 0;
			}
			const an = child.$anchors;
			// Positioners own the main axis. On the cross axis, child anchors (e.g. a Row with
			// `horizontalCenter` inside a Column) must win — otherwise Indicators stays left-aligned.
			if (vertical) {
				child.$ay = pos;
				child.$y = pos;
				if (this.$flow || an === null || !an.$affectsX) {
					child.$ax = this.$flow ? lineStart : pad;
					child.$x = child.$ax;
				} else {
					child.$state = 0;
					child.$resolve();
					child.$ay = pos;
					child.$y = pos;
					child.$x = child.$ax;
				}
			} else {
				child.$ax = pos;
				child.$x = pos;
				if (this.$flow || an === null || !an.$affectsY) {
					child.$ay = this.$flow ? lineStart : pad;
					child.$y = child.$ay;
				} else {
					child.$state = 0;
					child.$resolve();
					child.$ax = pos;
					child.$x = pos;
					child.$y = child.$ay;
				}
			}
			pos += mainSize + this.$spacing;
			lineSize = Math.max(lineSize, crossSize);
		}
	}

	// Lay the flow out before the caller reads positions. A script that just called this must see the new size.
	forceLayout() {
		let root = this;
		while (root.$parent !== null) root = root.$parent;
		root.$updateRequested = true;
		root.$layout();
	}
}

defineField(Stack.prototype, 'spacing', '$spacing', toFloat);
defineField(Stack.prototype, 'padding', '$padding', toFloat);
Stack.prototype.$contentSized = true;
// The implicit size of a RowLayout / ColumnLayout that a script reads: what its children ask for (as in Qt). Inside the engine
// the layout keeps 0 ($implicitWidth) and publishes its size as it arranges (arrangeLinear tells the readers of these).
for (const [name, field, vertical] of [['implicitWidth', '$iw', false], ['implicitHeight', '$ih', true]]) {
	const { get, set } = Object.getOwnPropertyDescriptor(Item.prototype, name);
	Object.defineProperty(Stack.prototype, name, {
		get() {
			if (this[field] === this[field] || (this.$typeName !== 'ColumnLayout' && this.$typeName !== 'RowLayout')) return get.call(this);
			noteRead(this, name, false);
			return linearContent(this, vertical);
		},
		set,
		enumerable: true,
		configurable: true,
	});
}

// `Grid`: the children in cells of `columns` columns (or `rows` rows); a column is as wide as its widest child, a row as
// tall as its tallest. `flow`: 0 left to right, 1 top to bottom.
export class GridPositioner extends Stack {
	constructor() {
		super('Grid');
		// -1: not set, as Qt reads them (and the spacings: `spacing` is used)
		this.$columns = -1;
		this.$rows = -1;
		this.$rowSpacing = -1;
		this.$columnSpacing = -1;
		this.$gridFlow = 0;
	}

	// The positioned children, their cells and the offsets of the columns and rows.
	$cells() {
		const items = [];
		for (const child of this.$children) {
			if (!child.$visible || child.$nonVisual) continue;
			if (Stack.$size(child, false) <= 0 || Stack.$size(child, true) <= 0) continue;
			items.push(child);
		}
		let columns = Math.trunc(this.$columns);
		let rows = Math.trunc(this.$rows);
		if (columns <= 0 && rows <= 0) columns = 4;
		if (columns <= 0) columns = Math.ceil(items.length / rows);
		if (rows <= 0) rows = Math.ceil(items.length / columns);
		columns = Math.max(columns, 1);
		rows = Math.max(rows, 1);
		const byColumn = this.$gridFlow === 1;
		const widths = new Array(columns).fill(0);
		const heights = new Array(rows).fill(0);
		const cells = items.map((item, i) => {
			const column = byColumn ? Math.floor(i / rows) : i % columns;
			const row = byColumn ? i % rows : Math.floor(i / columns);
			if (column < columns) widths[column] = Math.max(widths[column], Stack.$size(item, false));
			if (row < rows) heights[row] = Math.max(heights[row], Stack.$size(item, true));
			return { item, column, row };
		});
		const columnGap = this.$columnSpacing >= 0 ? this.$columnSpacing : this.$spacing;
		const rowGap = this.$rowSpacing >= 0 ? this.$rowSpacing : this.$spacing;
		const pad = Math.max(0, this.$padding);
		const xs = [pad];
		const ys = [pad];
		for (let c = 1; c < columns; c++) xs.push(xs[c - 1] + widths[c - 1] + columnGap);
		for (let r = 1; r < rows; r++) ys.push(ys[r - 1] + heights[r - 1] + rowGap);
		const width = items.length === 0 ? 2 * pad : xs[columns - 1] + widths[columns - 1] + pad;
		const height = items.length === 0 ? 2 * pad : ys[rows - 1] + heights[rows - 1] + pad;
		return { cells, xs, ys, width, height };
	}

	$content() {
		const { width, height } = this.$cells();
		return [width, height];
	}

	$arrange() {
		const { cells, xs, ys } = this.$cells();
		for (const { item, column, row } of cells) {
			if (column >= xs.length || row >= ys.length) continue;
			item.$ax = item.$x = xs[column];
			item.$ay = item.$y = ys[row];
		}
	}
}

defineField(GridPositioner.prototype, 'columns', '$columns', toFloat);
defineField(GridPositioner.prototype, 'rows', '$rows', toFloat);
defineField(GridPositioner.prototype, 'rowSpacing', '$rowSpacing', toFloat);
defineField(GridPositioner.prototype, 'columnSpacing', '$columnSpacing', toFloat);
defineField(GridPositioner.prototype, 'flow', '$gridFlow', toFloat);

// `Loader`: the engine creates the loaded item as the only child.
// Status matches the Qt enum: Null 0, Ready 1, Loading 2, Error 3.
export class Loader extends Item {
	constructor() {
		super();
		this.$typeName = 'Loader';
		this.$source = '';
		this.$sourceComponent = null;
		this.$active = true;
		this.$fromComponent = false;
		this.$initialProps = null;
		this.$keepInitial = false;
		this.$wanted = '';
		this.$inLoad = false;
		this.$sizing = false;
		this.$failed = false;
		this.$statusSent = 0;
		this.$loaded = null; // the item that was loaded: the other children are declared in the Loader (a Connections, a Timer) and stay
		this.$declareSignal('loaded', []);
		this.$declareSignal('itemChanged', []);
		this.$declareSignal('statusChanged', []);
	}

	// The item the Loader loaded, or null. Not `$children[0]`: what is declared inside the Loader comes first.
	$loadedItem() {
		const item = this.$loaded;
		return item !== null && item.$parent === this && item.$destroyed !== true ? item : null;
	}

	$sever() {
		this.$sourceComponent = null;
		this.$loaded = null;
		super.$sever();
	}

	// An explicit width (or anchors that set it) wins; otherwise the loaded item's width.
	$widthExplicit() {
		return this.$w > 0 || (this.$anchors !== null && this.$anchors.$affectsWidth);
	}

	$heightExplicit() {
		return this.$h > 0 || (this.$anchors !== null && this.$anchors.$affectsHeight);
	}

	get $implicitWidth() {
		const item = this.$loadedItem();
		if (item === null) return 0;
		return this.$widthExplicit() ? item.$implicitWidth : item.width;
	}

	get $implicitHeight() {
		const item = this.$loadedItem();
		if (item === null) return 0;
		return this.$heightExplicit() ? item.$implicitHeight : item.height;
	}

	// The axes the Loader sizes itself are copied onto the item. The other axes follow the item.
	// Only when the Loader's size changed or the item is new: a script may resize the item afterwards (Qt).
	$pushSize() {
		if (this.$holdSize === true) return;
		const item = this.$loadedItem();
		if (item === null) {
			this.$pushedItem = null;
			return;
		}
		const fresh = this.$pushedItem !== item;
		this.$pushedItem = item;
		if (fresh) {
			// The sizes of an item that was loaded before are not the sizes of this one.
			this.$pushedW = undefined;
			this.$pushedH = undefined;
		}
		// A size that the Loader binds (`height: !active ? 0 : 70`) is worked out first: in Qt the bindings have run when the Loader
		// sizes its item, and a size that is not known yet would leave the item with the size that it asks for.
		if (this.$bindings !== null && hooks.initializeProperty !== null) {
			hooks.initializeProperty(this, 'width');
			hooks.initializeProperty(this, 'height');
		}
		this.$sizing = true;
		try {
			if (this.$widthExplicit()) {
				const width = this.width;
				if (fresh || width !== this.$pushedW) {
					// Qt 6 sets the size of the item with its setter, which removes a binding that the item has for it.
					if (item.$bindings !== null && hooks.breakBinding !== null) hooks.breakBinding(item, 'width');
					item.width = width;
				}
				this.$pushedW = width;
			}
			if (this.$heightExplicit()) {
				const height = this.height;
				if (fresh || height !== this.$pushedH) {
					// Qt 6 sets the size of the item with its setter, which removes a binding that the item has for it.
					if (item.$bindings !== null && hooks.breakBinding !== null) hooks.breakBinding(item, 'height');
					item.height = height;
				}
				this.$pushedH = height;
			}
		} finally {
			this.$sizing = false;
		}
	}

	// Anchors can give the Loader a size after the item was loaded at 0×0; push again each layout.
	$arrange() {
		this.$pushSize();
	}

	// The item changed size on an axis the Loader does not control.
	$adoptItemSize() {
		if (this.$sizing === true || hooks.changed === null) return;
		if (!this.$widthExplicit()) hooks.changed(this, 'width');
		if (!this.$heightExplicit()) hooks.changed(this, 'height');
		this.$update();
	}

	// `setSource(url)` or `setSource(url, { prop: value })`. While `active` is false the values wait.
	setSource(url, properties) {
		if (arguments.length > 1) {
			if (properties === null || typeof properties !== 'object') return;
			this.$initialProps = properties;
		} else {
			this.$initialProps = null;
		}
		this.$keepInitial = true;
		try {
			this.source = url === undefined || url === null ? '' : String(url);
		} finally {
			this.$keepInitial = false;
		}
	}
}

defineProp(
	Loader.prototype,
	'source',
	function () {
		return this.$source;
	},
	function (value) {
		if (!this.$keepInitial) this.$initialProps = null;
		const next = value === undefined || value === null ? '' : String(value);
		const same = this.$source === next && this.$fromComponent === false;
		this.$source = next;
		this.$fromComponent = false;
		if (!same) this.$update();
		if (!this.$constructing && hooks.reloadLoader !== null) hooks.reloadLoader(this);
	},
);
defineProp(
	Loader.prototype,
	'sourceComponent',
	function () {
		return this.$sourceComponent;
	},
	function (value) {
		if (!this.$keepInitial) this.$initialProps = null;
		const next = value || null;
		const same = this.$sourceComponent === next && this.$fromComponent === true;
		this.$sourceComponent = next;
		this.$fromComponent = next !== null;
		if (!same) this.$update();
		if (!this.$constructing && hooks.reloadLoader !== null) hooks.reloadLoader(this);
	},
);
defineProp(
	Loader.prototype,
	'active',
	function () {
		return this.$active;
	},
	function (value) {
		const next = toBool(value);
		if (this.$active === next) return;
		this.$active = next;
		this.$update();
		if (!this.$constructing && hooks.reloadLoader !== null) hooks.reloadLoader(this);
	},
);
defineProp(
	Loader.prototype,
	'width',
	function () {
		if (this.$anchors !== null && this.$anchors.$affectsWidth) return this.$aw;
		if (this.$w > 0) return this.$w;
		const item = this.$loadedItem();
		return item !== null ? item.width : 0;
	},
	function (v) {
		v = toFloat(v);
		if (this.$w !== v) {
			this.$w = v;
			this.$update();
		}
		if (!this.$constructing && this.$sizing !== true) this.$pushSize();
	},
);
defineProp(
	Loader.prototype,
	'height',
	function () {
		if (this.$anchors !== null && this.$anchors.$affectsHeight) return this.$ah;
		if (this.$h > 0) return this.$h;
		const item = this.$loadedItem();
		return item !== null ? item.height : 0;
	},
	function (v) {
		v = toFloat(v);
		if (this.$h !== v) {
			this.$h = v;
			this.$update();
		}
		if (!this.$constructing && this.$sizing !== true) this.$pushSize();
	},
);
defineReadOnly(Loader.prototype, 'item', function () {
	return this.$loadedItem();
});
defineReadOnly(Loader.prototype, 'status', function () {
	if (!this.$active) return 0;
	if (this.$failed) return 3;
	return this.$loadedItem() !== null ? 1 : 0;
});
Loader.prototype.$contentSized = true;

// A list of the C++-generated SDL types (`m_items.addElement(x)`, `m_items.get(i).item`).
export class SdlList extends Item {
	constructor() {
		super();
		this.$typeName = 'SdlList';
		this.$nonVisual = true;
		this.$items = [];
	}

	get count() {
		readUntracked();
		return this.$items.length;
	}

	get length() {
		readUntracked();
		return this.$items.length;
	}

	addElement(item) {
		this.$items.push(item);
		return item;
	}

	append(item) {
		return this.addElement(item);
	}

	get(index) {
		return { item: this.$items[index] };
	}

	remove(index, count = 1) {
		this.$items.splice(index, count);
	}

	clear() {
		this.$items = [];
	}
}

const SDL_ACCESSOR_RE = /^(has|emplace|remove|clear)([A-Z]\w*)$/;
const SDL_FIELD_RE = /^m_[A-Za-z]/;

function sdlField(name) {
	return `m_${name[0].toLowerCase()}${name.slice(1)}`;
}

function sdlSet(target, field, value) {
	if (Object.getOwnPropertyDescriptor(target, field) === undefined) target.$defineCustom(field, value);
	else target[field] = value;
}

function sdlCreate(name) {
	if (/(Filters|SortingInfo|Elements|Options|Items|Params)$/.test(name)) return new SdlList();
	if (/(Ids|Fields)$/.test(name)) return [];
	return createSdlObject(name);
}

const SDL_HANDLER = {
	get(target, name, receiver) {
		if (typeof name !== 'string' || name in target) return Reflect.get(target, name, receiver);
		// `GuiElementContainer.m_elements`: an empty list until something is added.
		if (name === 'm_elements') {
			sdlSet(target, name, new SdlList());
			return target[name];
		}
		const match = SDL_ACCESSOR_RE.exec(name);
		if (match === null) return undefined;
		const field = sdlField(match[2]);
		switch (match[1]) {
			case 'has':
				return () => target[field] !== undefined && target[field] !== null;
			case 'emplace':
				return () => sdlSet(target, field, sdlCreate(match[2]));
			default:
				return () => {
					if (target[field] !== undefined) sdlSet(target, field, null);
				};
		}
	},
	// `m_field = value` inside the object's own functions must not leak into the global scope.
	has(target, name) {
		return name in target || (typeof name === 'string' && (SDL_FIELD_RE.test(name) || SDL_ACCESSOR_RE.test(name)));
	},
	// A script assignment such as `input.text = input.text + ch` has to go through the property setter, so onTextChanged runs.
	set(target, name, value, receiver) {
		if (typeof name === 'string' && target.$open === true && !name.startsWith('$') && !(name in target)) target.$defineCustom(name, undefined);
		return Reflect.set(target, name, value, receiver);
	},
};

// A stand-in for a C++-generated SDL type that is not available: `m_x` fields plus the generated
// `hasX()` / `emplaceX()` / `removeX()` / `clearX()` accessors, and `copyFrom()`.
export function createSdlObject(typeName) {
	const object = new Placeholder(typeName);
	object.$nonVisual = true;
	object.copyFrom = (other) => {
		if (other === null || typeof other !== 'object') return;
		for (const key of Object.keys(other)) {
			if (SDL_FIELD_RE.test(key)) sdlSet(object, key, other[key]);
		}
	};
	return new Proxy(object, SDL_HANDLER);
}

// ----- BaseClass and BaseModel (the base types of the generated SDL objects) -----
//
// `Qml/imtcontrols/Base/BaseClass.qml` and `BaseModel.qml` are QML files that the desktop runs. The browser runs these classes instead
// (a reply of a table makes thousands of SDL objects, each of them is a `BaseClass`, and as QML objects they cost seconds): the same
// members, the same results, written once for the whole class and not once for each object. Docs/JQML/CppAnalogs.md says how they are
// kept equal; test/sdl-base.mjs runs both and compares them. A change of one of the QML files has to be made here too.

const SDL_PROPERTY_IDS = new Map();

// `colorPreview` -> `m_colorPreview`
function sdlPropertyId(key) {
	let id = SDL_PROPERTY_IDS.get(key);
	if (id === undefined) {
		id = `m_${key[0].toLowerCase()}${key.slice(1)}`;
		SDL_PROPERTY_IDS.set(key, id);
	}
	return id;
}

// `BaseClass._internal`: the transaction of changes and the keys that the object has removed.
class BaseInternal {
	constructor(base) {
		this.$base = base;
		this.isTransaction = false; // true while a transaction is open
		this.countChanges = 0; // the number of changes during the transaction
		this.changeList = [];
		this.removed = []; // the removed keys of the object
		this.isCreatedByOwner = false; // made by fromObject() of its owner, which has to destroy it
	}

	internalModelChanged(name, sender) {
		if (this.isTransaction) {
			this.changeList.push({ name, sender });
			this.countChanges++;
			return;
		}
		this.$base.$emit('modelChanged', [[{ name, sender }]]);
	}

	startTransaction() {
		if (this.isTransaction) {
			console.error('Unable to start transaction. Error: transaction already started.');
			return;
		}
		this.changeList = [];
		this.isTransaction = true;
	}

	stopTransaction() {
		if (!this.isTransaction) {
			console.error('Unable to stop transaction. Error: there is no active transaction.');
			return;
		}
		if (this.countChanges > 0) {
			this.$base.$emit('modelChanged', [this.changeList]);
			this.countChanges = 0;
		}
		this.isTransaction = false;
	}

	removeAt(key) {
		const index = this.removed.indexOf(key);
		if (index > -1) this.removed.splice(index, 1);
	}

	containsInRemoved(key) {
		return this.removed.indexOf(key) > -1;
	}
}

export class BaseClass extends QtObject {
	constructor() {
		super();
		this.$typeName = 'BaseClass';
		this.$baseOwner = undefined;
		this.$enableNotifications = true;
		this.$internal = null;
		this.$watched = null;
		this.$propertiesConnected = false;
		this.$declareSignal('modelChanged', ['changeSet']);
		this.$declareSignal('finished', []);
		// onModelChanged of BaseClass.qml: a change of the object is a change of its owner.
		this.$connect('modelChanged', (changeSet) => this.$passToOwner(changeSet));
	}

	$passToOwner(changeSet) {
		const owner = this.$baseOwner;
		if (owner && owner.enableNotifications && owner.modelChanged) {
			if (owner._internal.isTransaction) {
				// concat() returns a new array rather than growing this one
				owner._internal.changeList = owner._internal.changeList.concat(changeSet);
				owner._internal.countChanges++;
			} else {
				owner.modelChanged(changeSet);
			}
		}
	}

	// A property of the object got a new value (see `$defineCustom`): this is what `connectProperties` connects.
	$watchProperty(name) {
		if (this.$watched.has(name) && this.$enableNotifications) this._internal.internalModelChanged(name, this);
	}

	$onCompleted() {
		this.connectProperties();
	}

	beginChanges() {
		this._internal.startTransaction();
	}

	endChanges() {
		this._internal.stopTransaction();
	}

	removeKey(key) {
		const selfKeys = this.getProperties();
		if (selfKeys.includes(key)) {
			const currentVal = this[key];
			if (currentVal !== null && typeof currentVal === 'object') {
				const rows = this.getRows(currentVal);
				if (currentVal.destroy) currentVal.destroy();
				this[key] = null;
				this.destroyCreatedObjects(rows);
			}
		}
		this._internal.removed.push(key);
	}

	connectProperties() {
		if (this.$propertiesConnected) return;
		// The properties are watched where they are written, not with a connection of a function for each of them.
		this.$watched = new Set(this.getProperties());
		this.$watch = BaseClass.prototype.$watchProperty;
		this.$propertiesConnected = true;
	}

	createMe() {
		return hooks.instantiateType('BaseClass', null);
	}

	isEqualWithModel(model) {
		if (!model || typeof this !== typeof model) return false;
		const selfKeys = this.getProperties();
		const sourceKeys = model.getProperties();
		if (selfKeys.length !== sourceKeys.length) return false;
		for (let i = 0; i < selfKeys.length; i++) {
			const key = selfKeys[i];
			if (sourceKeys[i] !== key && !sourceKeys.includes(key)) return false;
			const value = this[key];
			const sourceValue = model[key];
			if (value === sourceValue) continue;
			if (!value || !sourceValue || typeof value !== 'object' || typeof sourceValue !== 'object') return false;
			if (value.isEqualWithModel) {
				if (!value.isEqualWithModel(sourceValue)) return false;
			} else if (Array.isArray(value) && Array.isArray(sourceValue)) {
				// The arrays hold scalars, each object has its own array
				if (JSON.stringify(value) !== JSON.stringify(sourceValue)) return false;
			} else {
				return false;
			}
		}
		return true;
	}

	refresh() {}

	copy(item) {
		return this.copyFrom(item);
	}

	copyMe() {
		const obj = this.createMe();
		obj.fromJSON(this.toJson());
		obj.connectProperties();
		return obj;
	}

	copyFrom(item) {
		this.fromJSON(item.toJson());
		return true;
	}

	copyTo(item) {
		item.fromJSON(this.toJson());
		return true;
	}

	createComponent(propertyId, typename) {}

	createElement(propertyId, typename) {}

	isArrayRequired(propertyId) {
		return false;
	}

	areArrayElementsRequired(propertyId) {
		return false;
	}

	isArrayValueValid(propertyId, value) {
		if (value === null || value === undefined) return !this.isArrayRequired(propertyId);
		if (!this.areArrayElementsRequired(propertyId)) return true;
		if (Array.isArray(value)) {
			for (const element of value) {
				if (element === null || element === undefined) return false;
			}
		} else if (value.hasNullElements && value.hasNullElements()) {
			return false;
		}
		return true;
	}

	getJSONKeyForProperty(propertyId) {
		return propertyId;
	}

	// The properties of the SDL type: the declared ones whose name has `m_` (and `__typename`), in the order of their declaration.
	getProperties() {
		const list = [];
		const names = [];
		if (this.$custom !== null) for (const name in this.$custom) names.push(name);
		if (this.$tAliases !== undefined) for (const name of this.$tAliases) names.push(name);
		if (this.$aliases !== undefined) for (const name of this.$aliases) names.push(name);
		for (const key of names) {
			if ((key.indexOf('m_') >= 0 && key !== 'owner' && key !== 's_keys' && key !== 'objectName' && key !== 'enableNotifications' && typeof this[key] !== 'function') || key === '__typename') {
				list.push(key);
			}
		}
		return list;
	}

	createFromJson(json) {
		return this.fromJSON(json);
	}

	toJson() {
		const list = this.getProperties();
		let json = '{';
		let isFirst = true;
		for (let i = 0; i < list.length; i++) {
			const key = list[i];
			if (!this.isArrayValueValid(key, this[key])) return '';
			// eslint-disable-next-line eqeqeq
			if (this[key] == null && this._internal.containsInRemoved(key)) continue;
			if (!isFirst) json += ',';
			isFirst = false;
			if (typeof this[key] === 'object') {
				if (Array.isArray(this[key])) {
					json += `"${this.getJSONKeyForProperty(key)}":`;
					json += '[';
					for (let j = 0; j < this[key].length; j++) {
						let value = this[key][j];
						if (j !== 0) json += ', ';
						if (typeof value === 'string') {
							value = JSON.stringify(value);
							json += value;
						} else {
							json += value;
						}
					}
					json += ']';
				} else if (this[key] !== null) {
					const serializedValue = this[key].toJson();
					if (serializedValue === '') return '';
					json += `"${this.getJSONKeyForProperty(key)}":${serializedValue}`;
				} else {
					json += `"${this.getJSONKeyForProperty(key)}": null`;
				}
			} else {
				let value = this[key];
				if (value === undefined) value = null;
				json += `"${this.getJSONKeyForProperty(key)}":${typeof value === 'string' ? JSON.stringify(value) : value}`;
			}
		}
		json += '}';
		return json;
	}

	// An enum has no empty value: '' is an enum that was not set, and the server refuses a request with it
	isUnsetEnum(key) {
		return this[key] === '' && this.getPropertyType !== undefined && this.getPropertyType(key) === 'enum';
	}

	toGraphQL() {
		const list = this.getProperties();
		let graphQL = '{';
		let isFirst = true;
		for (let i = 0; i < list.length; i++) {
			const key = list[i];
			if (!this.isArrayValueValid(key, this[key])) return '';
			// eslint-disable-next-line eqeqeq
			if ((this[key] == null && this._internal.containsInRemoved(key)) || this.isUnsetEnum(key)) continue;
			if (!isFirst) graphQL += ',';
			isFirst = false;
			if (typeof this[key] === 'object') {
				if (Array.isArray(this[key])) {
					graphQL += `${this.getJSONKeyForProperty(key)}:`;
					graphQL += '[';
					for (let j = 0; j < this[key].length; j++) {
						if (j !== 0) graphQL += ', ';
						if (typeof this[key][j] === 'string') {
							let data = this[key][j];
							data = data.replace(/\\/g, '\\\\');
							data = data.replace(/"/g, '\\"');
							data = data.replace(/\r/g, '\\r');
							data = data.replace(/\n/g, '\\n');
							data = data.replace(/\t/g, '\\t');
							graphQL += `"${data}"`;
						} else if (typeof this[key][j] === 'object' && this[key][j] instanceof BaseClass) {
							graphQL += this[key][j].toGraphQL();
						} else {
							graphQL += this[key][j];
						}
					}
					graphQL += ']';
				} else if (this[key] !== null) {
					const serializedValue = this[key].toGraphQL();
					if (serializedValue === '') return '';
					graphQL += `${this.getJSONKeyForProperty(key)}:${serializedValue}`;
				} else {
					graphQL += `${this.getJSONKeyForProperty(key)}:null`;
				}
			} else {
				let value = this[key];
				if (value === undefined) value = null;
				graphQL += `${this.getJSONKeyForProperty(key)}:`;
				if (typeof this[key] === 'string') {
					let data = this[key];
					data = data.replace(/\\/g, '\\\\');
					data = data.replace(/"/g, '\\"');
					data = data.replace(/\r/g, '\\r');
					data = data.replace(/\n/g, '\\n');
					data = data.replace(/\t/g, '\\t');
					graphQL += '"';
					graphQL += data;
					graphQL += '"';
				} else {
					graphQL += value;
				}
			}
		}
		graphQL += '}';
		return graphQL;
	}

	fromJSON(json) {
		let obj;
		try {
			obj = JSON.parse(this.escapeSpecialChars(json));
		} catch (e) {
			console.error(e);
			return false;
		}
		return this.fromObject(obj);
	}

	escapeSpecialChars(jsonString) {
		return jsonString.replace(/\n/g, '\\n').replace(/\r/g, '\\r').replace(/\t/g, '\\t').replace(/\f/g, '\\f');
	}

	// The objects of a list, nothing for another value
	getRows(value) {
		const rows = [];
		if (value && value.getItemsCount) {
			for (let i = 0; i < value.count; i++) rows.push(value.get(i).item);
		}
		return rows;
	}

	// The objects fromObject() made are children of this object: replaced ones would stay as long as it lives.
	// An object that was put into another list has another owner and stays
	destroyCreatedObjects(objects) {
		const children = new Set();
		for (const object of objects) {
			if (object && object._internal && object._internal.isCreatedByOwner && object.owner === this && !object.$destroyed) {
				if (object.$parent === this) children.add(object);
				else object.destroy();
			}
		}
		if (children.size > 0) this.$destroyChildren(children);
	}

	// Stops at the first difference
	hasOtherRows(model, rows) {
		if (model.count !== rows.length) return true;
		for (let i = 0; i < rows.length; i++) {
			const row = model.get(i).item;
			if (!row || !rows[i]) {
				if (row || rows[i]) return true;
			} else if (!rows[i].isEqualWithModel(row)) {
				return true;
			}
		}
		return false;
	}

	// Nobody knows a new object yet: the changes that fill it are not collected
	fillNewObject(object, sourceObject) {
		object.enableNotifications = false;
		const retVal = object.fromObject(sourceObject);
		object.enableNotifications = true;
		return retVal;
	}

	fromObject(sourceObject) {
		for (const key in sourceObject) {
			if (!this.isArrayValueValid(sdlPropertyId(key), sourceObject[key])) return false;
		}

		// A transaction the caller has started is the caller's to end
		const isOwnTransaction = !this._internal.isTransaction;
		if (isOwnTransaction) this.beginChanges();

		for (const objKey of this.getProperties()) {
			const jsonKey = this.getJSONKeyForProperty(objKey);
			if (jsonKey in sourceObject) continue;
			if (this.isArrayRequired(objKey)) continue;
			const currentVal = this[objKey];
			if (currentVal !== null && typeof currentVal === 'object') {
				this.destroyCreatedObjects(this.getRows(currentVal));
				if (currentVal.clear) currentVal.clear();
				if (currentVal.destroy) currentVal.destroy();
				this[objKey] = null;
			}
		}

		for (const key in sourceObject) {
			const _key = sdlPropertyId(key);
			const value = sourceObject[key];
			if (value === null) {
				const currentVal = this[_key];
				// An int property takes no null, the other scalar types make their default of it
				this[_key] = typeof currentVal === 'number' ? 0 : null;
				if (currentVal && typeof currentVal === 'object') {
					this.destroyCreatedObjects(this.getRows(currentVal));
					this.destroyCreatedObjects([currentVal]);
				}
			} else if (typeof value === 'object') {
				if (Array.isArray(value)) {
					const component = this.createComponent(_key);
					let model = this[_key];
					let isNewModel = false;
					const previousRows = this.getRows(model);
					if (model) {
						if (model.clear) model.clear();
					} else if (component) {
						// The owner is attached only after filling, so filling does not report a model change
						model = hooks.instantiateType('BaseModel', this);
						isNewModel = true;
					}
					if (component) {
						for (const sourceObjectInner of value) {
							if (sourceObjectInner === null) {
								model.append({ item: null });
								continue;
							}
							let sourceTypename;
							if (sourceObjectInner.__typename) sourceTypename = sourceObjectInner.__typename;
							const obj = this.createElement(_key, sourceTypename).createObject(this);
							if (!this.fillNewObject(obj, sourceObjectInner)) {
								obj.destroy();
								if (isNewModel) model.destroy();
								this.destroyCreatedObjects(previousRows);
								if (isOwnTransaction) this.endChanges();
								return false;
							}
							model.append({ item: obj });
							obj.owner = this;
							obj._internal.isCreatedByOwner = true;
							obj.connectProperties();
						}
						if (isNewModel) {
							this[_key] = model;
							model.owner = this;
						} else if (this.enableNotifications && this.hasOtherRows(model, previousRows)) {
							// The property keeps its list, so nothing else tells that the content is another one
							this._internal.internalModelChanged(_key, this);
						}
						this.destroyCreatedObjects(previousRows);
					} else {
						this[_key] = value;
					}
				} else {
					let obj;
					let isNewObj = false;
					const sourceTypename = value.__typename;
					const currentObj = this[_key];
					// A union property may get an object of another type, the old one cannot take its fields
					if (!currentObj || (sourceTypename && currentObj.__typename && currentObj.__typename !== sourceTypename)) {
						const component = this.createComponent(_key, sourceTypename);
						if (component) {
							obj = component.createObject(this);
							isNewObj = true;
							if (currentObj && obj.__typename === currentObj.__typename) {
								// Not a union: the object in use stays
								obj.destroy();
								obj = currentObj;
								isNewObj = false;
							}
						} else {
							console.log('component error', _key, sourceTypename, JSON.stringify(sourceObject));
						}
					} else {
						obj = currentObj;
					}
					if (obj) {
						if (!(isNewObj ? this.fillNewObject(obj, value) : obj.fromObject(value))) {
							if (isOwnTransaction) this.endChanges();
							return false;
						}
						this[_key] = obj;
						obj.owner = this;
						obj.connectProperties();
						if (isNewObj) {
							obj._internal.isCreatedByOwner = true;
							this.destroyCreatedObjects([currentObj]);
						}
					}
				}
			} else if (key !== '__typename') {
				this[_key] = value;
			}
			this._internal.removeAt(_key);
		}

		if (isOwnTransaction) this.endChanges();
		this.$emit('finished');
		return true;
	}
}

Object.defineProperty(BaseClass.prototype, '_internal', {
	get() {
		return this.$internal === null ? (this.$internal = new BaseInternal(this)) : this.$internal;
	},
	enumerable: false,
	configurable: true,
});

defineProp(
	BaseClass.prototype,
	'owner',
	function () {
		return this.$baseOwner;
	},
	function (value) {
		if (same(this.$baseOwner, value)) return;
		this.$baseOwner = value;
		this.$update();
		if (hooks.changed !== null && this.$chg !== undefined) hooks.changed(this, 'owner');
	},
	true,
);
defineField(BaseClass.prototype, 'enableNotifications', '$enableNotifications', (value) => Boolean(value));
defineField(BaseClass.prototype, 'propertiesIsConnected', '$propertiesConnected', (value) => Boolean(value));

// `BaseModel`: the array of an SDL object. Its rows are `{ item }`, the item is an SDL object or null.
export class BaseModel extends ListModel {
	constructor() {
		super();
		this.$typeName = 'BaseModel';
		this.$baseOwner = undefined;
		this.$declareSignal('finished', []);
	}

	getProperties(item) {
		const list = [];
		if (item === null || item === undefined) return list;
		for (const key in item.$properties) {
			if ((key.indexOf('m_') >= 0 && typeof item[key] !== 'function' && item[key] !== undefined && item[key] !== null) || key === '__typename') {
				list.push(key);
			}
		}
		return list;
	}

	hasNullElements() {
		for (let i = 0; i < this.count; ++i) {
			const item = this.get(i).item;
			if (item === null || item === undefined) return true;
		}
		return false;
	}

	// The full list of an SDL item still contains null properties, they must be validated before skipping
	getItemPropertyIds(item) {
		return item.getProperties ? item.getProperties() : this.getProperties(item);
	}

	createGraphQlString(value) {
		if (!/[\\"\r\n\t\b\f]/.test(value)) return `"${value}"`;
		return `"${value.replace(/\\/g, '\\\\').replace(/"/g, '\\"').replace(/\r/g, '\\r').replace(/\n/g, '\\n').replace(/\t/g, '\\t').replace(/[\b]/g, '\\b').replace(/\f/g, '\\f')}"`;
	}

	// Returns '' if a required array of an item is null or has null elements; scalars are not validated
	toJson() {
		let json = '[';
		for (let i = 0; i < this.count; i++) {
			if (i > 0) json += ',';
			const item = this.get(i).item;
			if (item === null || item === undefined) {
				json += 'null';
				continue;
			}
			const canValidate = typeof item.isArrayValueValid === 'function';
			let separator = '{';
			for (const key of this.getItemPropertyIds(item)) {
				const value = item[key];
				if (value === null || value === undefined) {
					if (canValidate && !item.isArrayValueValid(key, value)) return '';
					continue;
				}
				let serializedValue;
				if (typeof value === 'object') {
					if (canValidate && !item.isArrayValueValid(key, value)) return '';
					if (Array.isArray(value)) {
						serializedValue = '[';
						for (let k = 0; k < value.length; k++) {
							if (k !== 0) serializedValue += ', ';
							serializedValue += typeof value[k] === 'string' ? JSON.stringify(value[k]) : value[k];
						}
						serializedValue += ']';
					} else if (typeof value.toJson === 'function') {
						serializedValue = value.toJson();
						if (serializedValue === '') return '';
					} else {
						continue;
					}
				} else {
					serializedValue = typeof value === 'string' ? JSON.stringify(value) : value;
				}
				json += `${separator}"${item.getJSONKeyForProperty(key)}":${serializedValue}`;
				separator = ',';
			}
			json += separator === '{' ? '{}' : '}';
		}
		json += ']';
		return json;
	}

	// Returns '' if a required array of an item is null or has null elements; scalars are not validated
	toGraphQL() {
		let graphQL = '[';
		for (let i = 0; i < this.count; i++) {
			if (i > 0) graphQL += ',';
			const item = this.get(i).item;
			if (item === null || item === undefined) {
				graphQL += 'null';
				continue;
			}
			const canValidate = typeof item.isArrayValueValid === 'function';
			let separator = '{';
			for (const key of this.getItemPropertyIds(item)) {
				const value = item[key];
				if (value === null || value === undefined) {
					if (canValidate && !item.isArrayValueValid(key, value)) return '';
					continue;
				}
				let serializedValue;
				if (typeof value === 'object') {
					if (canValidate && !item.isArrayValueValid(key, value)) return '';
					if (Array.isArray(value)) {
						serializedValue = '[';
						for (let k = 0; k < value.length; k++) {
							if (k !== 0) serializedValue += ', ';
							serializedValue += typeof value[k] === 'string' ? this.createGraphQlString(value[k]) : value[k];
						}
						serializedValue += ']';
					} else {
						serializedValue = value.toGraphQL();
						if (serializedValue === '') return '';
					}
				} else {
					serializedValue = typeof value === 'string' ? this.createGraphQlString(value) : value;
				}
				graphQL += `${separator}${item.getJSONKeyForProperty(key)}:${serializedValue}`;
				separator = ',';
			}
			graphQL += separator === '{' ? '{}' : '}';
		}
		graphQL += ']';
		return graphQL;
	}

	isEqualWithModel(model) {
		if (!model || typeof this !== typeof model) return false;
		if (this.count !== model.count) return false;
		for (let i = 0; i < this.count; i++) {
			const item1 = this.get(i).item;
			const item2 = model.get(i).item;
			const item1IsNull = item1 === null || item1 === undefined;
			const item2IsNull = item2 === null || item2 === undefined;
			if (item1IsNull !== item2IsNull) return false;
			if (item1IsNull) continue;
			const list1 = this.getProperties(item1);
			const list2 = model.getProperties(item2);
			for (let j = 0; j < list1.length; j++) {
				const key = list1[j];
				if (!list2.includes(key)) return false;
				if (typeof item1[key] !== typeof item2[key]) return false;
				if (typeof item1[key] === 'object') {
					if (item1[key] && item1[key].isEqualWithModel) {
						if (!item1[key].isEqualWithModel(item2[key])) return false;
					} else if (Array.isArray(item1[key]) && Array.isArray(item2[key])) {
						if (JSON.stringify(item1[key]) !== JSON.stringify(item2[key])) return false;
					} else if (item1[key] !== item2[key]) {
						return false;
					}
				} else if (item1[key] !== item2[key]) {
					return false;
				}
			}
		}
		return true;
	}

	copyMe() {
		const retVal = hooks.instantiateType('BaseModel', null);
		if (!retVal) {
			console.debug('Unable to create copy for BaseModel. Error: Creating component is failed');
			return null;
		}
		for (let i = 0; i < this.count; i++) {
			const item = this.get(i).item;
			retVal.addElement(item === null || item === undefined ? null : item.copyMe());
		}
		return retVal;
	}

	createFromJson(json) {
		return this.fromJSON(json);
	}

	fromJSON(json) {
		this.clear();
		const arr = JSON.parse(json);
		for (let i = 0; i < arr.length; i++) {
			if (arr[i] === null) {
				this.addElement(null);
				continue;
			}
			let sourceTypename;
			if (arr[i].__typename) sourceTypename = arr[i].__typename;
			else continue;
			const obj = hooks.createComponent(`${sourceTypename}.qml`).createObject(this);
			obj.fromObject(arr[i]);
			this.addElement(obj);
		}
		this.$emit('finished');
	}

	/// \deprecated! OBSOLETE function ONLY for support legacy code DO NOT USE IT! Use \c appendElement() instead.
	addElement(element) {
		this.insertElement(this.count, element);
	}

	appendElement(element) {
		this.insertElement(this.count, element);
	}

	insertElement(index, element) {
		if (element !== null && element !== undefined) {
			element.owner = this.owner;
			element.connectProperties();
		}
		this.insert(index, { item: element });
		this.notifyOwner();
	}

	removeElement(index) {
		if (index === undefined) index = 0;
		this.remove(index);
		this.notifyOwner();
	}

	// Inside the owner's beginChanges()/endChanges() the change is reported once, at the end - as in the web runtime.
	notifyOwner() {
		const owner = this.owner;
		if (!owner) return;
		if (owner._internal && owner._internal.isTransaction) owner._internal.countChanges++;
		else owner.modelChanged([]);
	}

	getItemsCount() {
		return this.count;
	}

	containsKey(key, index) {
		if (index === undefined) index = 0;
		const item = this.get(index).item;
		return item !== null && item !== undefined && item[key] !== undefined;
	}

	getData(key, index) {
		if (index === undefined) index = 0;
		if (this.get(index) === undefined) return undefined;
		const item = this.get(index).item;
		return item === null || item === undefined ? item : item[key];
	}

	setProperty(index, propName, value) {
		const item = this.get(index).item;
		if (item === null || item === undefined) return;
		if (item[propName] !== value) item[propName] = value;
	}

	swapItems(index1, index2) {
		if (index1 < 0 || index1 >= this.count || index2 < 0 || index2 >= this.count) return false;
		const sourceItem1 = this.get(index1).item;
		const sourceItem2 = this.get(index2).item;
		const item1 = sourceItem1 === null || sourceItem1 === undefined ? null : sourceItem1.copyMe();
		const item2 = sourceItem2 === null || sourceItem2 === undefined ? null : sourceItem2.copyMe();
		if (item1 !== null) item1.owner = this.owner;
		if (item2 !== null) item2.owner = this.owner;
		this.get(index1).item = item2;
		this.get(index2).item = item1;
		return true;
	}
}

defineProp(
	BaseModel.prototype,
	'owner',
	function () {
		return this.$baseOwner;
	},
	function (value) {
		if (same(this.$baseOwner, value)) return;
		this.$baseOwner = value;
		this.$update();
		// onOwnerChanged of BaseModel.qml: the elements have the owner of the model.
		for (let i = 0; i < this.count; ++i) {
			const item = this.get(i).item;
			if (item !== null && item !== undefined) item.owner = value;
		}
		if (hooks.changed !== null && this.$chg !== undefined) hooks.changed(this, 'owner');
	},
	true,
);

// ----- Settings -----

// `Qt.labs.settings.Settings` backed by the browser's localStorage (a Map outside of a browser).
const settingsFallback = new Map();

export class Settings extends Item {
	constructor() {
		super();
		this.$typeName = 'Settings';
		this.$nonVisual = true;
		this.$defineCustom('category', '');
		this.$defineCustom('fileName', '');
	}

	$key(key) {
		return `qml/${this.category}/${key}`;
	}

	value(key, defaultValue) {
		let raw;
		try {
			raw = typeof localStorage === 'undefined' ? settingsFallback.get(this.$key(key)) : localStorage.getItem(this.$key(key));
		} catch {
			raw = settingsFallback.get(this.$key(key));
		}
		if (raw === undefined || raw === null) return defaultValue;
		try {
			return JSON.parse(raw);
		} catch {
			return defaultValue;
		}
	}

	setValue(key, value) {
		const raw = JSON.stringify(value);
		try {
			if (typeof localStorage === 'undefined') settingsFallback.set(this.$key(key), raw);
			else localStorage.setItem(this.$key(key), raw);
		} catch {
			settingsFallback.set(this.$key(key), raw);
		}
	}

	remove(key) {
		settingsFallback.delete(this.$key(key));
		try {
			if (typeof localStorage !== 'undefined') localStorage.removeItem(this.$key(key));
		} catch {
			// storage is not available
		}
	}
}

// ----- FileDialog -----

export const FILE_DIALOG_MODES = ['OpenFile', 'OpenFiles', 'SaveFile'];

// `FileDialog` backed by a browser file chooser. `file` is the selected `File` (the JQML web convention: it
// answers `toString()` / `replace()` with itself); for saving it is the name typed by the user.
export class FileDialog extends Item {
	constructor() {
		super();
		this.$typeName = 'FileDialog';
		this.$nonVisual = true;
		this.$declareSignal('accepted', []);
		this.$declareSignal('rejected', []);
		for (const [name, initial] of [['title', ''], ['fileMode', 0], ['nameFilters', []], ['selectedNameFilter', null], ['file', null], ['files', []], ['currentFile', ''], ['selectedFile', null], ['selectedFiles', []], ['folder', ''], ['currentFolder', '']]) {
			this.$defineCustom(name, initial);
		}
	}

	open() {
		if (typeof document === 'undefined') return;
		this.$shown = true;
		if (this.fileMode === 2) {
			const name = typeof window !== 'undefined' && window.prompt ? window.prompt(String(this.title || 'Save file'), String(this.currentFile || '')) : null;
			if (name === null || name === '') {
				this.$reject();
				return;
			}
			this.$accept([name]);
			return;
		}
		const input = document.createElement('input');
		input.type = 'file';
		input.multiple = this.fileMode === 1;
		const extensions = [];
		for (const filter of Array.isArray(this.nameFilters) ? this.nameFilters : []) {
			for (const match of String(filter).matchAll(/\*\.(\w+)/g)) extensions.push(`.${match[1]}`);
		}
		if (extensions.length > 0) input.accept = extensions.join(',');
		input.addEventListener('change', () => {
			const files = [...input.files];
			if (files.length === 0) this.$reject();
			else this.$accept(files);
		});
		input.addEventListener('cancel', () => this.$reject());
		input.click();
	}

	close() {
		this.$shown = false;
	}

	$reject() {
		this.$shown = false;
		this.$emit('rejected');
	}

	$accept(files) {
		this.$shown = false;
		const wrapped = files.map((file) => {
			if (typeof file === 'string') return file;
			file.toString = () => file;
			file.replace = () => file;
			return file;
		});
		this.file = wrapped[0];
		this.files = wrapped;
		this.selectedFile = wrapped[0];
		this.selectedFiles = wrapped;
		this.currentFile = wrapped[0];
		this.$emit('accepted');
	}
}

defineProp(
	FileDialog.prototype,
	'visible',
	function () {
		return this.$shown === true;
	},
	function (value) {
		// `visible = true` shows the dialog like `open()`; Qt hides it again when a file is chosen or the choice is cancelled.
		const shown = toBool(value);
		if (shown === (this.$shown === true)) return;
		this.$shown = shown;
		if (shown) this.open();
	},
	true,
);

// `FolderDialog` (Qt.labs.platform) backed by the browser chooser of a folder, which is an `<input type=file webkitdirectory>`. The browser gives
// the files of the folder, not its path: `folder` is `file:///<name of the folder>`, which the QML of ImtCore cuts down to the name
// (`folder.toString().replace('file:///', '')`). `currentFolder` follows it, like `currentFile` follows the file of FileDialog.
export class FolderDialog extends FileDialog {
	constructor() {
		super();
		this.$typeName = 'FolderDialog';
	}

	open() {
		if (typeof document === 'undefined') return;
		this.$shown = true;
		const input = document.createElement('input');
		input.type = 'file';
		input.webkitdirectory = true;
		input.addEventListener('change', () => {
			const files = [...input.files];
			if (files.length === 0) this.$reject();
			else this.$acceptFolder(files);
		});
		input.addEventListener('cancel', () => this.$reject());
		input.click();
	}

	$acceptFolder(files) {
		this.$shown = false;
		const path = String(files[0].webkitRelativePath || '');
		const name = path.includes('/') ? path.slice(0, path.indexOf('/')) : '';
		this.folder = `file:///${name}`;
		this.currentFolder = this.folder;
		this.$emit('accepted');
	}
}

// `FileIO` (imtqml::CFileIO: `source`, `read()`, `write(data)`). The browser has no file system: `write` saves the data as a download named after
// the last part of `source` and answers true, `read` has no file to read and answers an empty string.
export class FileIO extends Item {
	constructor() {
		super();
		this.$typeName = 'FileIO';
		this.$nonVisual = true;
		this.$defineCustom('source', '');
	}

	read() {
		return '';
	}

	write(data) {
		if (typeof document === 'undefined' || typeof Blob === 'undefined' || typeof URL === 'undefined' || !URL.createObjectURL) return false;
		const text = String(data === undefined || data === null ? '' : data);
		// A string that holds bytes (the result of Qt.atob) is saved as they are; any other text as UTF-8.
		let bytes = new Uint8Array(text.length);
		for (let i = 0; i < text.length; i++) {
			const code = text.charCodeAt(i);
			if (code > 0xff) {
				bytes = new TextEncoder().encode(text);
				break;
			}
			bytes[i] = code;
		}
		const parts = String(this.source || '').split(/[\\/]/);
		const link = document.createElement('a');
		link.href = URL.createObjectURL(new Blob([bytes]));
		link.download = parts[parts.length - 1] || 'file';
		if (document.body) document.body.appendChild(link);
		link.click();
		if (document.body) document.body.removeChild(link);
		if (URL.revokeObjectURL) URL.revokeObjectURL(link.href);
		return true;
	}
}

// `StackLayout`: one visible child, resized to the stack. `currentIndex` applies before the next read.
export class StackLayout extends Item {
	constructor() {
		super();
		this.$typeName = 'StackLayout';
		this.$index = 0;
	}

	$kids() {
		const kids = [];
		for (const child of this.$children) if (!child.$nonVisual) kids.push(child);
		return kids;
	}

	$apply() {
		const kids = this.$kids();
		if (kids.length === 0) return;
		let index = this.$index | 0;
		if (index < 0) index = 0;
		if (index >= kids.length) index = kids.length - 1;
		const w = explicitSpan(this, false) || this.$aw;
		const h = explicitSpan(this, true) || this.$ah;
		for (let i = 0; i < kids.length; i++) {
			const child = kids[i];
			const on = i === index;
			if (child.$visible !== on) {
				child.$visible = on;
				markReaders(child, 'visible');
			}
			if (on) commitGeometry(child, 0, 0, w, h);
		}
	}

	$arrange() {
		this.$apply();
	}
}

defineProp(
	StackLayout.prototype,
	'currentIndex',
	function () {
		return this.$index;
	},
	function (value) {
		const index = value | 0;
		if (this.$index !== index) {
			this.$index = index;
			this.$update();
		}
		if (!this.$constructing) this.$apply();
	},
);
defineReadOnly(StackLayout.prototype, 'count', function () {
	return this.$kids().length;
});

// The values of the enums of `FlexboxLayout` (those of Qt); the names of JQML (`JustifyFlexStart`) are taken too.
export const FLEXBOX_ENUMS = Object.freeze({
	Column: 0, ColumnReverse: 1, Row: 2, RowReverse: 3,
	NoWrap: 0, Wrap: 1, WrapReverse: 2,
	AlignAuto: 0, AlignStart: 1, AlignCenter: 2, AlignEnd: 3, AlignStretch: 4, AlignBaseline: 5,
	AlignSpaceBetween: 6, AlignSpaceAround: 7, AlignSpaceEvenly: 8,
	JustifyStart: 0, JustifyCenter: 1, JustifyEnd: 2, JustifySpaceBetween: 3, JustifySpaceAround: 4, JustifySpaceEvenly: 5,
	JustifyFlexStart: 0, JustifyFlexEnd: 2, AlignFlexStart: 1, AlignFlexEnd: 3,
});
const FLEX = FLEXBOX_ENUMS;

function flexEnum(fallback) {
	return (value) => {
		if (typeof value === 'string' && value in FLEX) return FLEX[value];
		const n = Math.trunc(toFloat(value));
		return Number.isFinite(n) ? n : fallback;
	};
}

// The size of a child along an axis before flexing: Layout.preferred..., the explicit size or the implicit one.
function flexPreferred(item, vertical) {
	const lay = layoutOf(item);
	if (lay !== null) {
		const spec = vertical ? lay.$ph : lay.$pw;
		if (spec === spec) return Math.max(0, spec);
	}
	if (vertical ? item.$hSet === true : item.$wSet === true) return Math.max(0, vertical ? item.$h : item.$w);
	return Math.max(0, vertical ? item.$effH : item.$effW);
}

function numberOr(value, fallback) {
	return value === value ? value : fallback;
}

// The main sizes of the items of a line in `available` (CSS Flexbox 9.7, "Resolving Flexible Lengths").
function resolveFlexibleLengths(line, available, gaps) {
	let margins = 0;
	let hypothetical = 0;
	for (const f of line) {
		margins += f.marginStart + f.marginEnd;
		hypothetical += f.hypo;
	}
	const inner = available - gaps - margins;
	const growing = hypothetical < inner;
	for (const f of line) {
		const factor = growing ? f.grow : f.shrink;
		f.frozen = factor <= 0 || (growing && f.base > f.hypo) || (!growing && f.base < f.hypo);
		f.size = f.frozen ? f.hypo : f.base;
	}
	const freeSpace = () => {
		let taken = 0;
		for (const f of line) taken += f.frozen ? f.size : f.base;
		return inner - taken;
	};
	const initialFree = freeSpace();
	for (let round = 0; round <= line.length; round++) {
		let factors = 0;
		let scaled = 0;
		let open = false;
		for (const f of line) {
			if (f.frozen) continue;
			open = true;
			factors += growing ? f.grow : f.shrink;
			scaled += f.shrink * f.base;
		}
		if (!open) break;
		let free = freeSpace();
		// Factors that add up to less than 1 take only that part of the room.
		if (factors < 1 && Math.abs(initialFree * factors) < Math.abs(free)) free = initialFree * factors;
		const target = (f) => (growing && factors > 0 ? f.base + (free * f.grow) / factors : !growing && scaled > 0 ? f.base + (free * f.shrink * f.base) / scaled : f.base);
		let violation = 0;
		const targets = [];
		for (const f of line) {
			if (f.frozen) {
				targets.push(0);
				continue;
			}
			const t = target(f);
			const clamped = Math.min(Math.max(Math.max(0, t), f.low), f.high);
			violation += clamped - t;
			targets.push(clamped);
			f.size = clamped;
		}
		// No violation: all are done; else the items that hit the limit in the direction of the total are.
		for (let i = 0; i < line.length; i++) {
			const f = line[i];
			if (f.frozen) continue;
			const diff = targets[i] - target(f);
			if (Math.abs(violation) < 0.001 || (violation > 0 && diff > 0) || (violation < 0 && diff < 0)) f.frozen = true;
		}
	}
}

// The offset of the first of `count` things and the extra room between them, for the free room `free`.
function distribute(mode, free, count) {
	let lead = 0;
	let between = 0;
	if (mode === FLEX.JustifyCenter) lead = free / 2;
	else if (mode === FLEX.JustifyEnd) lead = free;
	else if (mode === FLEX.JustifySpaceBetween) {
		if (free > 0 && count > 1) between = free / (count - 1);
	} else if (mode === FLEX.JustifySpaceAround) {
		if (free > 0 && count > 0) {
			between = free / count;
			lead = between / 2;
		} else lead = free / 2;
	} else if (mode === FLEX.JustifySpaceEvenly) {
		if (free > 0 && count > 0) {
			between = free / (count + 1);
			lead = between;
		} else lead = free / 2;
	}
	return { lead, between };
}

// alignContent in the terms of justifyContent; Stretch is handled by the caller.
function contentMode(align) {
	switch (align) {
		case FLEX.AlignCenter: return FLEX.JustifyCenter;
		case FLEX.AlignEnd: return FLEX.JustifyEnd;
		case FLEX.AlignSpaceBetween: return FLEX.JustifySpaceBetween;
		case FLEX.AlignSpaceAround: return FLEX.JustifySpaceAround;
		case FLEX.AlignSpaceEvenly: return FLEX.JustifySpaceEvenly;
		default: return FLEX.JustifyStart;
	}
}

// `FlexboxLayout` (CSS flexbox): the children are laid out along `direction`, in one line or, with `wrap`, in as many as
// the size needs. An item starts at its basis (FlexboxLayout.basis, else its preferred size); the free room of a line is
// shared by FlexboxLayout.grow (Layout.fillWidth counts as grow 1) or taken by FlexboxLayout.shrink, bounded by
// Layout.minimum.../maximum...; `justifyContent` places what is left. Across, `alignItems` (FlexboxLayout.alignSelf)
// aligns the items of a line and `alignContent` shares the room among the lines.
export class FlexboxLayout extends Item {
	constructor() {
		super();
		this.$typeName = 'FlexboxLayout';
		this.$direction = FLEX.Row;
		this.$wrap = FLEX.NoWrap;
		this.$justify = FLEX.JustifyStart;
		this.$alignItems = FLEX.AlignStart;
		this.$alignContent = FLEX.AlignStretch; // as in Qt: the lines share the free room across
		this.$gap = 0;
		this.$columnGap = -1;
		this.$rowGap = -1;
	}

	$arrange() {
		const horizontal = this.$direction === FLEX.Row || this.$direction === FLEX.RowReverse;
		const mainVertical = !horizontal;
		const columnSpace = this.$columnGap >= 0 ? this.$columnGap : this.$gap;
		const rowSpace = this.$rowGap >= 0 ? this.$rowGap : this.$gap;
		const mainGap = horizontal ? columnSpace : rowSpace;
		const crossGap = horizontal ? rowSpace : columnSpace;
		const mainExplicit = explicitSpan(this, mainVertical);
		const crossExplicit = explicitSpan(this, !mainVertical);
		const mainLimit = mainExplicit > 0 ? mainExplicit : -1;
		const crossLimit = crossExplicit > 0 ? crossExplicit : -1;

		const items = [];
		for (const child of this.$children) {
			if (child.$nonVisual || !child.$visible) continue;
			const lay = layoutOf(child);
			const f = {
				item: child, base: 0, hypo: 0, low: 0, high: Infinity, grow: 0, shrink: 1, size: 0,
				marginStart: 0, marginEnd: 0, crossStart: 0, crossEnd: 0, cross: 0, crossLow: 0, crossHigh: Infinity,
				align: this.$alignItems, stretch: false, frozen: false,
			};
			let fillMain = false;
			let fillCross = false;
			if (lay !== null) {
				f.marginStart = mainVertical ? lay.$top : lay.$left;
				f.marginEnd = mainVertical ? lay.$bottom : lay.$right;
				f.crossStart = mainVertical ? lay.$left : lay.$top;
				f.crossEnd = mainVertical ? lay.$right : lay.$bottom;
				f.low = numberOr(mainVertical ? lay.$minh : lay.$minw, 0);
				f.high = Math.max(f.low, numberOr(mainVertical ? lay.$maxh : lay.$maxw, Infinity));
				f.crossLow = numberOr(mainVertical ? lay.$minw : lay.$minh, 0);
				f.crossHigh = Math.max(f.crossLow, numberOr(mainVertical ? lay.$maxw : lay.$maxh, Infinity));
				fillMain = mainVertical ? lay.$fh : lay.$fw;
				fillCross = mainVertical ? lay.$fw : lay.$fh;
				if (lay.$flexAlignSelf !== FLEX.AlignAuto) f.align = lay.$flexAlignSelf;
			}
			f.base = flexPreferred(child, mainVertical);
			f.hypo = Math.min(Math.max(f.base, f.low), f.high);
			// Qt (measured): an item grows with Layout.fillWidth / fillHeight and never shrinks below its size.
			f.grow = fillMain ? 1 : 0;
			f.shrink = 0;
			f.cross = Math.min(Math.max(flexPreferred(child, !mainVertical), f.crossLow), f.crossHigh);
			// Qt (measured): only Layout.fillWidth / fillHeight stretch an item across its line, AlignStretch alone does not.
			f.stretch = fillCross;
			items.push(f);
		}

		// The lines: a new one where the next item would not fit any more.
		const wraps = this.$wrap !== FLEX.NoWrap;
		const lines = [];
		let line = [];
		let used = 0;
		for (const f of items) {
			const outer = f.hypo + f.marginStart + f.marginEnd;
			if (wraps && mainLimit >= 0 && line.length > 0 && used + mainGap + outer > mainLimit + 0.01) {
				lines.push(line);
				line = [];
				used = 0;
			}
			used = line.length === 0 ? outer : used + mainGap + outer;
			line.push(f);
		}
		if (line.length > 0) lines.push(line);

		// The main sizes and the room each line takes.
		const lineUsed = [];
		let contentMain = 0;
		for (const row of lines) {
			const gaps = mainGap * (row.length - 1);
			let natural = gaps;
			for (const f of row) natural += f.hypo + f.marginStart + f.marginEnd;
			resolveFlexibleLengths(row, mainLimit >= 0 ? mainLimit : natural, gaps);
			let taken = gaps;
			for (const f of row) taken += f.size + f.marginStart + f.marginEnd;
			lineUsed.push(taken);
			contentMain = Math.max(contentMain, taken);
		}
		const mainSize = mainLimit >= 0 ? mainLimit : contentMain;

		// The cross sizes of the lines; a single line without wrapping is as large as the layout.
		const lineCross = lines.map((row) => row.reduce((size, f) => Math.max(size, f.cross + f.crossStart + f.crossEnd), 0));
		let crossContent = crossGap * Math.max(0, lines.length - 1) + lineCross.reduce((sum, size) => sum + size, 0);
		if (!wraps && lines.length === 1 && crossLimit >= 0) crossContent = lineCross[0] = crossLimit;
		const crossSize = crossLimit >= 0 ? crossLimit : crossContent;

		// alignContent shares the free cross room among the lines (of a layout that wraps).
		let crossLead = 0;
		let crossBetween = 0;
		if (wraps && lines.length > 0) {
			const free = crossSize - crossContent;
			if (this.$alignContent === FLEX.AlignStretch) {
				if (free > 0) for (let i = 0; i < lineCross.length; i++) lineCross[i] += free / lines.length;
			} else {
				({ lead: crossLead, between: crossBetween } = distribute(contentMode(this.$alignContent), free, lines.length));
			}
		}

		const mainReverse = this.$direction === FLEX.RowReverse || this.$direction === FLEX.ColumnReverse;
		const crossReverse = this.$wrap === FLEX.WrapReverse;
		const placed = [];
		let linePosition = crossLead;
		for (let li = 0; li < lines.length; li++) {
			const { lead, between } = distribute(this.$justify, mainSize - lineUsed[li], lines[li].length);
			let position = lead;
			for (const f of lines[li]) {
				const cell = lineCross[li] - f.crossStart - f.crossEnd;
				const crossExtent = f.stretch ? Math.min(Math.max(Math.max(0, cell), f.crossLow), f.crossHigh) : f.cross;
				let offset = f.crossStart;
				if (!f.stretch && f.align === FLEX.AlignCenter) offset += (cell - crossExtent) / 2;
				else if (!f.stretch && f.align === FLEX.AlignEnd) offset += cell - crossExtent;
				let mainPosition = position + f.marginStart;
				let crossPosition = linePosition + offset;
				if (mainReverse) mainPosition = mainSize - mainPosition - f.size;
				if (crossReverse) crossPosition = crossSize - crossPosition - crossExtent;
				// Qt rounds the edges of the items to whole pixels.
				const main0 = Math.round(mainPosition);
				const cross0 = Math.round(crossPosition);
				const mainExtent = Math.round(mainPosition + f.size) - main0;
				const crossRounded = Math.round(crossPosition + crossExtent) - cross0;
				if (mainVertical) placed.push({ item: f.item, x: cross0, y: main0, w: crossRounded, h: mainExtent });
				else placed.push({ item: f.item, x: main0, y: cross0, w: mainExtent, h: crossRounded });
				position += f.marginStart + f.size + f.marginEnd + mainGap + between;
			}
			linePosition += lineCross[li] + crossGap + crossBetween;
		}
		if (horizontal) commitOwnSize(this, mainSize, crossSize);
		else commitOwnSize(this, crossSize, mainSize);
		commitMany(placed);
		for (const p of placed) {
			if (typeof p.item.$syncTarget === 'function') p.item.$syncTarget();
		}
	}
}

defineField(FlexboxLayout.prototype, 'direction', '$direction', flexEnum(FLEX.Row));
defineField(FlexboxLayout.prototype, 'wrap', '$wrap', flexEnum(FLEX.NoWrap));
defineField(FlexboxLayout.prototype, 'justifyContent', '$justify', flexEnum(FLEX.JustifyStart));
defineField(FlexboxLayout.prototype, 'alignItems', '$alignItems', flexEnum(FLEX.AlignStart));
defineField(FlexboxLayout.prototype, 'alignContent', '$alignContent', flexEnum(FLEX.AlignStretch));
defineField(FlexboxLayout.prototype, 'gap', '$gap', toFloat);
defineField(FlexboxLayout.prototype, 'columnGap', '$columnGap', toFloat);
defineField(FlexboxLayout.prototype, 'rowGap', '$rowGap', toFloat);

// `LayoutItemProxy`: the layout sizes the proxy, and the proxy copies that onto `target`.
export class LayoutItemProxy extends Item {
	constructor() {
		super();
		this.$typeName = 'LayoutItemProxy';
		this.$target = null;
	}

	// The layout asks the proxy for the size of its target, as in Qt.
	get $implicitWidth() {
		return this.$target === null ? 0 : this.$target.$effW;
	}

	get $implicitHeight() {
		return this.$target === null ? 0 : this.$target.$effH;
	}

	// Shown when it and all its ancestors are visible: the proxies of a hidden layout give up their targets.
	$shown() {
		for (let item = this; item !== null; item = item.$parent) {
			if (!item.$visible) return false;
		}
		return true;
	}

	// A target may be named by several proxies (one per alternative layout): the shown one controls it, and a hidden one
	// hides it only while it controls it or nobody does (as SdlLayoutItemProxy).
	$syncTarget() {
		const target = this.$target;
		if (target === null) return;
		const owner = proxyOwners.get(target);
		if (!this.$shown()) {
			if (owner === this || owner === undefined) {
				proxyOwners.delete(target);
				setProxyTargetVisible(target, false);
			}
			return;
		}
		proxyOwners.set(target, this);
		setProxyTargetVisible(target, true);
		// As in Qt the proxy that places the target is its parent, and the target fills it.
		if (target.$parent !== this) target.parent = this;
		const w = this.$aw > 0 ? this.$aw : this.$w;
		const h = this.$ah > 0 ? this.$ah : this.$h;
		commitGeometry(target, 0, 0, w, h);
	}
}

// target item -> the LayoutItemProxy that places it now.
const proxyOwners = new WeakMap();

function setProxyTargetVisible(target, shown) {
	if (target.$visible === shown) return;
	target.$visible = shown;
	target.$update();
	markReaders(target, 'visible');
}

defineProp(
	LayoutItemProxy.prototype,
	'target',
	function () {
		return this.$target;
	},
	function (value) {
		this.$target = value instanceof Item ? value : null;
		this.$update();
		if (!this.$constructing && !layingOut) this.$syncTarget();
	},
);
defineProp(
	LayoutItemProxy.prototype,
	'visible',
	function () {
		for (let item = this; item !== null; item = item.$parent) {
			if (!item.$visible) return false;
		}
		return true;
	},
	function (value) {
		const shown = toBool(value);
		if (this.$visible !== shown) {
			this.$visible = shown;
			this.$update();
		}
		if (!this.$constructing) this.$syncTarget();
	},
);

// `GqlModel` of imtcontrols: a TreeItemModel that fills itself from the answer of a GraphQL request (the native
// JQML type; the project's qmldir does not list a file for it). `state`: Loading, Processing, Ready, Unauthorized,
// Forbidden or Error. The access token and the product id live on the XMLHttpRequest constructor, where the
// XmlHttpRequestProxy and the authorization code of the project read them.
export class GqlModel extends TreeItemModel {
	static requestTimeout = 120000;

	constructor() {
		super();
		this.$typeName = 'GqlModel';
		this.$defineCustom('state', '');
		this.$defineCustom('httpStatus', 0);
		this.$defineCustom('json', '');
		this.$defineCustom('authenticationTokenHeaderId', 'x-authentication-token', null, true);
	}

	SetGlobalAccessToken(token) {
		XMLHttpRequest.QMLAuthToken = token;
	}

	SetRefreshToken(token) {
		XMLHttpRequest.QMLAuthRefreshToken = token;
	}

	SetProductId(productId) {
		XMLHttpRequest.QMLProductId = productId;
	}

	GetGlobalAccessToken() {
		return XMLHttpRequest.QMLAuthToken || '';
	}

	GetProductId() {
		return XMLHttpRequest.QMLProductId || '';
	}

	updateJSONModel() {
		this.createFromJson(this.json);
	}

	updateTreeItemJSONModel() {}

	setGqlQuery(gqlData, headers) {
		this.state = 'Loading';
		const xhr = new XMLHttpRequest();
		xhr.open('POST', '../../graphql');
		xhr.gqlRequest = this;
		if (headers !== null && typeof headers === 'object') {
			for (const name of Object.keys(headers)) xhr.setRequestHeader(name, headers[name]);
		}
		// A request that never answers ends as an error instead of loading forever.
		xhr.timeout = GqlModel.requestTimeout;
		xhr.onreadystatechange = () => {
			if (this.$destroyed || xhr.readyState !== XMLHttpRequest.DONE) return;
			try {
				this.httpStatus = xhr.status;
				if (xhr.status === 401) {
					this.state = 'Unauthorized';
				} else if (xhr.status === 403) {
					this.state = 'Forbidden';
				} else if (xhr.status === 200) {
					this.json = xhr.responseText;
					this.state = 'Processing';
					this.updateJSONModel();
					this.updateTreeItemJSONModel();
					this.state = 'Ready';
				} else {
					this.state = 'Error';
				}
			} catch (error) {
				hooks.report(error, 'GqlModel.setGqlQuery');
			}
		};
		xhr.send(gqlData);
	}
}

// `KeyboardFocus` (the singleton imtqml::CKeyboardFocus of com.imtcore.imtqml): whether the user moves the focus with the keyboard, so
// that it has to be shown. The scene tells it of every key and press (Engine.globals.KeyboardFocus).
export class KeyboardFocus extends QtObject {
	constructor() {
		super();
		this.$typeName = 'KeyboardFocus';
		this.$defineCustom('isShown', false);
	}
}

// `GqlRequest` (imtqml::CGqlRequest of com.imtcore.imtqml, in v5 Qml/imtqml/GqlRequest.qml): the base of GqlSdlRequestSender. It keeps the
// text of the reply; `state`: Loading, Ready, Unauthorized, Forbidden or Error.
export class GqlRequest extends QtObject {
	constructor() {
		super();
		this.$typeName = 'GqlRequest';
		this.$defineCustom('json', '');
		this.$defineCustom('state', '');
		this.$defineCustom('replyRequestId', '');
		this.$defineCustom('httpStatus', 0);
	}

	setGqlQuery(gqlData, headers) {
		this.state = 'Loading';
		const xhr = new XMLHttpRequest();
		// The X-Request-ID of the request a reply answers: several requests may be on their way at once
		const requestId = headers && headers['X-Request-ID'] ? String(headers['X-Request-ID']) : '';
		xhr.gqlRequest = this;
		// Before send(): XmlHttpRequestProxy wraps send() and takes the handler that is there at that moment
		xhr.onreadystatechange = () => {
			if (this.$destroyed || xhr.readyState !== XMLHttpRequest.DONE) return;
			try {
				this.replyRequestId = requestId;
				this.httpStatus = xhr.status;
				// Concurrent replies can have the same outcome. Each must notify the sender.
				if (this.state !== 'Loading') this.state = 'Loading';
				if (xhr.status === 200) {
					this.json = xhr.responseText;
					this.state = 'Ready';
				} else if (xhr.status === 401) {
					this.state = 'Unauthorized';
				} else if (xhr.status === 403) {
					this.state = 'Forbidden';
				} else {
					this.state = 'Error';
				}
			} catch (error) {
				hooks.report(error, 'GqlRequest.setGqlQuery');
			}
		};
		xhr.open('POST', '../../graphql');
		if (headers !== null && typeof headers === 'object') {
			for (const name of Object.keys(headers)) xhr.setRequestHeader(name, headers[name]);
		}
		xhr.send(gqlData);
	}
}

// `QtWebSockets.WebSocket` over the browser's WebSocket. Status: Connecting 0, Open 1, Closing 2, Closed 3, Error 4.
// The socket is kept while `active` and `url` stay the same; a changed url reconnects, `active: false` closes it.
const NativeWebSocket = typeof WebSocket === 'undefined' ? undefined : WebSocket;

export class WebSocketItem extends Item {
	constructor() {
		super();
		this.$typeName = 'WebSocket';
		this.$nonVisual = true;
		this.$url = '';
		this.$active = false;
		this.$socket = null;
		this.$socketUrl = '';
		this.$declareSignal('textMessageReceived', ['message']);
		this.$declareSignal('binaryMessageReceived', ['message']);
		this.$defineCustom('status', 3);
		this.$defineCustom('errorString', '');
	}

	$setStatus(status, errorString = '') {
		this.errorString = errorString;
		this.status = status;
	}

	$sync() {
		if (this.$destroyed) return;
		if (!this.$active || this.$url === '') {
			this.$close();
			if (this.status !== 3) this.$setStatus(3);
			return;
		}
		if (this.$socket !== null && this.$socketUrl === this.$url) return;
		this.$close();
		this.$socketUrl = this.$url;
		if (NativeWebSocket === undefined) {
			this.$setStatus(4, 'WebSocket is not available');
			return;
		}
		let socket;
		try {
			socket = new NativeWebSocket(this.$url);
		} catch (error) {
			this.$setStatus(4, String(error && error.message ? error.message : error));
			return;
		}
		this.$socket = socket;
		this.$setStatus(0);
		const current = () => this.$socket === socket && !this.$destroyed;
		const run = (fn) => {
			if (!current()) return;
			try {
				fn();
			} catch (error) {
				hooks.report(error, `WebSocket '${this.$url}'`);
			}
		};
		socket.onopen = () => run(() => this.$setStatus(1));
		socket.onmessage = (event) => run(() => this.$emit(typeof event.data === 'string' ? 'textMessageReceived' : 'binaryMessageReceived', [event.data]));
		socket.onerror = () => run(() => this.$setStatus(4, `Cannot connect to ${this.$url}`));
		socket.onclose = () => run(() => {
			this.$socket = null;
			if (this.status !== 4) this.$setStatus(3);
		});
	}

	$close() {
		const socket = this.$socket;
		if (socket === null) return;
		this.$socket = null;
		socket.onopen = socket.onmessage = socket.onerror = socket.onclose = null;
		try {
			socket.close();
		} catch {
			// already closed
		}
	}

	sendTextMessage(message) {
		const text = String(message);
		if (this.$socket === null || this.status !== 1) return 0;
		this.$socket.send(text);
		return text.length;
	}

	sendBinaryMessage(message) {
		if (this.$socket === null || this.status !== 1) return 0;
		this.$socket.send(message);
		return message && message.byteLength !== undefined ? message.byteLength : 0;
	}

	$destroy() {
		this.$close();
		super.$destroy();
	}
}

defineProp(
	WebSocketItem.prototype,
	'url',
	function () {
		return this.$url;
	},
	function (value) {
		const url = value === null || value === undefined ? '' : String(value);
		if (url === this.$url) return;
		this.$url = url;
		this.$sync();
	},
);
defineProp(
	WebSocketItem.prototype,
	'active',
	function () {
		return this.$active;
	},
	function (value) {
		const active = Boolean(value);
		if (active === this.$active) return;
		this.$active = active;
		this.$sync();
	},
);

// `RemoteFileController` (imtqml::CRemoteFileController of com.imtcore.imtqml) for the browser: it sends, deletes and downloads
// the files of the server, which the page reaches at `../../<prefix>/<name>`. The browser has no file system, so a download
// opens its address in a new tab and the browser saves the file. `state`: Loading or Ready. The signals are the ones of the C++ type.
export class RemoteFileController extends Item {
	constructor() {
		super();
		this.$typeName = 'RemoteFileController';
		this.$nonVisual = true;
		this.$defineCustom('state', '');
		this.$defineCustom('downloadedFileLocation', '');
		this.$defineCustom('downloadedFilePath', '');
		this.$defineCustom('json', '');
		this.$defineCustom('prefix', '');
		this.$declareSignal('progress', ['bytesLoaded', 'bytesTotal']);
		this.$declareSignal('fileDeleted', ['url']);
		this.$declareSignal('fileDownloaded', ['filePath']);
		this.$declareSignal('fileUploaded', ['url']);
		this.$declareSignal('fileExists', ['url']);
		this.$declareSignal('fileDownloadFailed', []);
		this.$declareSignal('fileUploadFailed', []);
	}

	// `../../<prefix>/<name>`; the prefix is `files` while it is empty.
	$address(name) {
		if (this.prefix === '') this.prefix = 'files';
		return `../../${this.prefix}/${name}`.replace('//', '/');
	}

	// Posts a file that the page picked (a `File`) to the server.
	sendFile(fileUrl) {
		if (typeof XMLHttpRequest === 'undefined' || typeof FileReader === 'undefined') return false;
		this.state = 'Loading';
		const xhr = new XMLHttpRequest();
		const reader = new FileReader();
		reader.readAsArrayBuffer(fileUrl);
		xhr.overrideMimeType('text/xml');
		reader.onload = () => {
			xhr.open('POST', this.$address(fileUrl.name));
			xhr.send(reader.result);
		};
		xhr.onreadystatechange = () => {
			if (this.$destroyed || xhr.readyState !== XMLHttpRequest.DONE) return;
			if (xhr.status === 409) {
				// The server already has the file: its hash is the third paragraph of the answer.
				const paragraphs = xhr.responseXML === null ? [] : xhr.responseXML.getElementsByTagName('p');
				this.json = paragraphs.length > 2 ? paragraphs[2].innerHTML : '';
				this.$emit('fileExists', [fileUrl]);
				return;
			}
			this.json = xhr.responseText;
			this.state = 'Ready';
			this.$emit('fileUploaded', [fileUrl]);
		};
		xhr.onprogress = (event) => this.$emit('progress', [event.loaded, event.total]);
		return true;
	}

	// Downloads the file: its address opens in a new tab, and the server sends it with the id of the file in the query.
	getFile(fileHash, fileName) {
		if (typeof window === 'undefined' || typeof window.open !== 'function') return false;
		window.open(`${this.$address(fileName)}?FileId=${fileHash}`, '_blank');
		return true;
	}

	deleteFile(fileHash, fileUrl) {
		if (typeof XMLHttpRequest === 'undefined') return false;
		this.state = 'Loading';
		const xhr = new XMLHttpRequest();
		xhr.open('DELETE', this.$address(fileHash));
		xhr.send(fileHash);
		xhr.onreadystatechange = () => {
			if (this.$destroyed || xhr.readyState !== XMLHttpRequest.DONE) return;
			this.json = xhr.responseText;
			this.state = 'Ready';
			this.$emit('fileDeleted', [fileUrl]);
		};
		return true;
	}
}

// ----- Map (QtLocation / QtPositioning) -----

// `Map` draws Web Mercator tiles (the `osm` plugin: tile.openstreetmap.org, or `osm.mapping.custom.host`) and keeps the
// map items (MapQuickItem, MapCircle, MapRectangle, MapPolyline, MapPolygon, MapItemView delegates) that are its children
// at their coordinates. The map arranges them like a layout does, so the mouse reaches the items inside a MapQuickItem.
// Like the Map of Qt 6 it is not interactive by itself: a WheelHandler (property: "zoomLevel") and a DragHandler
// (onTranslationChanged: pan()) inside of it move it.

const MAP_TILE = 256;
const MAP_MAX_LATITUDE = 85.0511287798;
const MAP_MAX_ZOOM = 30; // like Qt; the tiles end at MAP_MAX_TILE_ZOOM and are enlarged above it
const MAP_MAX_TILE_ZOOM = 19;
const MAP_MAX_TILES = 256;
const MAP_CIRCLE_STEPS = 72;
const MAP_EARTH_RADIUS = 6371007.2; // QGeoCoordinate
const MAP_DEFAULT_TILES = 'https://tile.openstreetmap.org/{z}/{x}/{y}.png';
const MAP_DEFAULT_COPYRIGHT = '© OpenStreetMap contributors';
const MAP_BACKGROUND = parseColor('#e5e3df');
const MAP_ATTRIBUTION_BACKGROUND = { ...WHITE, a: 0.7 };
const MAP_ATTRIBUTION_COLOR = parseColor('#333333');
const MAP_TRANSPARENT = { ...BLACK, a: 0 };

const geoRad = (degrees) => (degrees * Math.PI) / 180;
const geoDeg = (radians) => (radians * 180) / Math.PI;
const geoWrapLongitude = (lon) => ((((lon + 180) % 360) + 360) % 360) - 180;
const geoX = (lon, size) => ((lon + 180) / 360) * size;
const geoY = (lat, size) => {
	const s = Math.sin(geoRad(clamp(lat, -MAP_MAX_LATITUDE, MAP_MAX_LATITUDE)));
	return (0.5 - Math.log((1 + s) / (1 - s)) / (4 * Math.PI)) * size;
};
const geoLon = (x, size) => (x / size) * 360 - 180;
const geoLat = (y, size) => geoDeg(Math.atan(Math.sinh(Math.PI * (1 - (2 * y) / size))));

// `QtPositioning.coordinate(latitude, longitude, altitude)`.
export class Coordinate {
	constructor(latitude = NaN, longitude = NaN, altitude = NaN) {
		this.latitude = Number(latitude);
		this.longitude = Number(longitude);
		this.altitude = Number(altitude);
	}

	get isValid() {
		return this.latitude >= -90 && this.latitude <= 90 && this.longitude >= -180 && this.longitude <= 180;
	}

	distanceTo(other) {
		const a = asCoordinate(other);
		if (!this.isValid || !a.isValid) return 0;
		const dLat = geoRad(a.latitude - this.latitude);
		const dLon = geoRad(a.longitude - this.longitude);
		const h = Math.sin(dLat / 2) ** 2 + Math.cos(geoRad(this.latitude)) * Math.cos(geoRad(a.latitude)) * Math.sin(dLon / 2) ** 2;
		return 2 * MAP_EARTH_RADIUS * Math.asin(Math.min(1, Math.sqrt(h)));
	}

	azimuthTo(other) {
		const a = asCoordinate(other);
		if (!this.isValid || !a.isValid) return 0;
		const p1 = geoRad(this.latitude);
		const p2 = geoRad(a.latitude);
		const dLon = geoRad(a.longitude - this.longitude);
		const y = Math.sin(dLon) * Math.cos(p2);
		const x = Math.cos(p1) * Math.sin(p2) - Math.sin(p1) * Math.cos(p2) * Math.cos(dLon);
		return (geoDeg(Math.atan2(y, x)) + 360) % 360;
	}

	atDistanceAndAzimuth(distance, azimuth = 0, distanceUp = 0) {
		if (!this.isValid) return new Coordinate();
		const d = Number(distance) / MAP_EARTH_RADIUS;
		const bearing = geoRad(Number(azimuth));
		const p1 = geoRad(this.latitude);
		const p2 = Math.asin(Math.sin(p1) * Math.cos(d) + Math.cos(p1) * Math.sin(d) * Math.cos(bearing));
		const dLon = Math.atan2(Math.sin(bearing) * Math.sin(d) * Math.cos(p1), Math.cos(d) - Math.sin(p1) * Math.sin(p2));
		return new Coordinate(geoDeg(p2), geoWrapLongitude(this.longitude + geoDeg(dLon)), this.altitude + Number(distanceUp));
	}

	toString() {
		return `${this.latitude}, ${this.longitude}`;
	}
}

function asCoordinate(value) {
	if (value instanceof Coordinate) return new Coordinate(value.latitude, value.longitude, value.altitude);
	if (value !== null && typeof value === 'object' && 'latitude' in value && 'longitude' in value) {
		return new Coordinate(value.latitude, value.longitude, value.altitude === undefined ? NaN : value.altitude);
	}
	return new Coordinate();
}

// What the property of an item returns: writing its latitude or longitude (`coordinate { latitude: 1 }`,
// `center.latitude = 1`) changes the item.
function liveCoordinate(coordinate, changed) {
	return new Proxy(coordinate, {
		// The engine writes into the members of an object that has an owner (`coordinate { latitude: 1 }`).
		has(target, name) {
			return name === '$owner' || name in target;
		},
		set(target, name, value) {
			target[name] = name === 'latitude' || name === 'longitude' || name === 'altitude' ? Number(value) : value;
			changed();
			return true;
		},
	});
}

function asCoordinateList(value) {
	if (value === null || value === undefined || typeof value.length !== 'number') return [];
	const list = [];
	for (let i = 0; i < value.length; i++) list.push(asCoordinate(value[i]));
	return list;
}

// `anchorPoint { x, y }` of a MapQuickItem.
class MapAnchorGroup {
	constructor(owner) {
		this.$owner = owner;
		this.$x = 0;
		this.$y = 0;
	}
}
MapAnchorGroup.prototype.$group = 'anchorPoint';
for (const axis of ['x', 'y']) {
	defineGroupProp(
		MapAnchorGroup.prototype,
		'anchorPoint',
		axis,
		function () {
			return this[`$${axis}`];
		},
		function (v) {
			this[`$${axis}`] = toFloat(v);
			this.$owner.$update();
		},
	);
}

// `border { color, width }` and `line { color, width }` of a map item.
function defineMapLineGroup(group, colorField, widthField) {
	class LineGroup {
		constructor(owner) {
			this.$owner = owner;
		}
	}
	LineGroup.prototype.$group = group;
	defineGroupProp(
		LineGroup.prototype,
		group,
		'color',
		function () {
			return colorToString(this.$owner[colorField]);
		},
		function (v) {
			this.$owner[colorField] = toColor(v);
			this.$owner.$update();
		},
	);
	defineGroupProp(
		LineGroup.prototype,
		group,
		'width',
		function () {
			return this.$owner[widthField];
		},
		function (v) {
			this.$owner[widthField] = Math.max(0, toFloat(v));
			this.$owner.$update();
		},
	);
	return LineGroup;
}
const MapBorderGroup = defineMapLineGroup('border', '$borderColor', '$borderWidth');
const MapLineGroup = defineMapLineGroup('line', '$lineColor', '$lineWidth');

// ----- Plugin -----

export class PluginParameter extends Item {
	constructor() {
		super();
		this.$typeName = 'PluginParameter';
		this.$nonVisual = true;
		this.$name = '';
		this.$value = undefined;
	}
}
defineField(PluginParameter.prototype, 'name', '$name', toStr);
defineProp(
	PluginParameter.prototype,
	'value',
	function () {
		return this.$value;
	},
	function (v) {
		this.$value = v;
		this.$update();
	},
);

// `Plugin { name: "osm"; PluginParameter { name: "osm.mapping.custom.host"; value: "https://tiles.example.com/" } }`.
export class PluginItem extends Item {
	constructor() {
		super();
		this.$typeName = 'Plugin';
		this.$nonVisual = true;
		this.$name = '';
	}

	$params() {
		return this.$children.filter((child) => child instanceof PluginParameter);
	}
}
defineField(PluginItem.prototype, 'name', '$name', toStr);

// ----- Map items -----

// A child of the map that the map places by coordinates while it arranges its children.
class MapObject extends Item {
	constructor() {
		super();
		this.$map = null;
		this.$placed = true;
	}

	$place(map) {
		this.$map = map;
	}

	// The coordinates that fitViewportToMapItems() has to show.
	$collect(points) {}

	$render(r, opacity) {
		if (this.$placed) super.$render(r, opacity);
	}

	$itemAt(px, py, wheel = false, button = -1, sx = this.$sx, sy = this.$sy) {
		return this.$placed ? super.$itemAt(px, py, wheel, button, sx, sy) : null;
	}
}

export class MapQuickItem extends MapObject {
	constructor() {
		super();
		this.$typeName = 'MapQuickItem';
		this.$coordinate = new Coordinate();
		this.$live = null;
		this.$anchor = null;
		this.$source = null;
		this.$zoomLevel = 0;
	}

	$anchorGroup() {
		return this.$anchor !== null ? this.$anchor : (this.$anchor = new MapAnchorGroup(this));
	}

	get $implicitWidth() {
		const s = this.$source;
		return s === null ? 0 : s.$w > 0 ? s.$w : s.$effW;
	}

	get $implicitHeight() {
		const s = this.$source;
		return s === null ? 0 : s.$h > 0 ? s.$h : s.$effH;
	}

	$place(map) {
		this.$map = map;
		if (!this.$coordinate.isValid) {
			this.$placed = false;
			return;
		}
		const p = map.$project(this.$coordinate);
		const ax = this.$anchor === null ? 0 : this.$anchor.$x;
		const ay = this.$anchor === null ? 0 : this.$anchor.$y;
		let scale = 1;
		if (this.$zoomLevel > 0) {
			// An item with a zoomLevel keeps its size at that zoom level and scales with the map.
			scale = Math.pow(2, map.$zoom - this.$zoomLevel);
			this.$origin = TRANSFORM_ORIGIN.TopLeft;
			this.$scale = scale;
		}
		this.$ax = p.x - ax * scale;
		this.$ay = p.y - ay * scale;
		this.$placed = true;
	}

	$collect(points) {
		if (this.$coordinate.isValid) points.push(this.$coordinate);
	}
}

// As in Qt, x and y of an item are where the map put it.
for (const axis of ['x', 'y']) {
	defineProp(
		MapQuickItem.prototype,
		axis,
		function () {
			// Qt places the items after the component is complete.
			const completing = hooks.completing !== null && hooks.completing();
			return this.$placed && !completing ? this[`$a${axis}`] : this[`$${axis}`];
		},
		function (v) {
			this[`$${axis}`] = toFloat(v);
		},
		true,
	);
}
defineProp(
	MapQuickItem.prototype,
	'coordinate',
	function () {
		return this.$live !== null ? this.$live : (this.$live = liveCoordinate(this.$coordinate, () => this.$update()));
	},
	function (v) {
		this.$coordinate = asCoordinate(v);
		this.$live = null;
		this.$update();
	},
);
defineField(MapQuickItem.prototype, 'zoomLevel', '$zoomLevel', toFloat);
defineProp(
	MapQuickItem.prototype,
	'anchorPoint',
	function () {
		return this.$anchorGroup();
	},
	function (v) {
		if (v === null || typeof v !== 'object') return;
		const group = this.$anchorGroup();
		group.$x = v.x === undefined ? 0 : toFloat(v.x);
		group.$y = v.y === undefined ? 0 : toFloat(v.y);
		this.$update();
	},
);
defineProp(
	MapQuickItem.prototype,
	'sourceItem',
	function () {
		return this.$source;
	},
	function (v) {
		const next = v instanceof Item ? v : null;
		if (next === this.$source) return;
		const old = this.$source;
		if (old !== null) {
			const at = this.$children.indexOf(old);
			if (at >= 0) this.$children.splice(at, 1);
			zEpoch++;
			old.$parent = null;
		}
		this.$source = next;
		if (next !== null) this.$adopt(next);
		this.$update();
	},
);

// The shapes are painted over the whole map, in the coordinates of the map.
class MapShape extends MapObject {
	$place(map) {
		this.$map = map;
		this.$ax = 0;
		this.$ay = 0;
		this.$aw = map.$aw;
		this.$ah = map.$ah;
		this.$placed = true;
	}
}

function defineMapColor(proto, name, field) {
	defineProp(
		proto,
		name,
		function () {
			return colorToString(this[field]);
		},
		function (v) {
			this[field] = toColor(v);
			this.$update();
		},
	);
}

// A shape with a fill color and a border.
class MapFilledShape extends MapShape {
	constructor() {
		super();
		this.$color = MAP_TRANSPARENT;
		this.$borderColor = BLACK;
		this.$borderWidth = 1;
		this.$border = null;
	}

	get border() {
		return this.$border !== null ? this.$border : (this.$border = new MapBorderGroup(this));
	}
}
defineMapColor(MapFilledShape.prototype, 'color', '$color');

export class MapCircle extends MapFilledShape {
	constructor() {
		super();
		this.$typeName = 'MapCircle';
		this.$center = new Coordinate();
		this.$live = null;
		this.$radius = 0;
	}

	$outline() {
		const points = [];
		for (let i = 0; i < MAP_CIRCLE_STEPS; i++) {
			const p = this.$map.$project(this.$center.atDistanceAndAzimuth(this.$radius, (i * 360) / MAP_CIRCLE_STEPS));
			points.push(p.x, p.y);
		}
		return points;
	}

	$paint(r, opacity) {
		if (this.$map === null || !this.$center.isValid || !(this.$radius > 0)) return;
		const points = this.$outline();
		fillMapConvex(r, points, this.$color, opacity);
		strokeMapPath(r, points, true, this.$borderWidth, this.$borderColor, opacity);
	}

	$collect(points) {
		if (!this.$center.isValid || !(this.$radius > 0)) return;
		for (const azimuth of [0, 90, 180, 270]) points.push(this.$center.atDistanceAndAzimuth(this.$radius, azimuth));
	}
}
defineProp(
	MapCircle.prototype,
	'center',
	function () {
		return this.$live !== null ? this.$live : (this.$live = liveCoordinate(this.$center, () => this.$update()));
	},
	function (v) {
		this.$center = asCoordinate(v);
		this.$live = null;
		this.$update();
	},
);
defineField(MapCircle.prototype, 'radius', '$radius', toFloat);

export class MapRectangle extends MapFilledShape {
	constructor() {
		super();
		this.$typeName = 'MapRectangle';
		this.$topLeft = new Coordinate();
		this.$bottomRight = new Coordinate();
	}

	$paint(r, opacity) {
		if (this.$map === null || !this.$topLeft.isValid || !this.$bottomRight.isValid) return;
		const a = this.$map.$project(this.$topLeft);
		const b = this.$map.$project(this.$bottomRight);
		const points = [a.x, a.y, b.x, a.y, b.x, b.y, a.x, b.y];
		fillMapConvex(r, points, this.$color, opacity);
		strokeMapPath(r, points, true, this.$borderWidth, this.$borderColor, opacity);
	}

	$collect(points) {
		if (this.$topLeft.isValid) points.push(this.$topLeft);
		if (this.$bottomRight.isValid) points.push(this.$bottomRight);
	}
}
defineField(MapRectangle.prototype, 'topLeft', '$topLeft', asCoordinate);
defineField(MapRectangle.prototype, 'bottomRight', '$bottomRight', asCoordinate);

// The path of a polyline or a polygon and the methods that edit it.
class MapPathShape extends MapFilledShape {
	constructor() {
		super();
		this.$path = [];
	}

	$points() {
		const points = [];
		for (const c of this.$path) {
			if (!c.isValid) continue;
			const p = this.$map.$project(c);
			points.push(p.x, p.y);
		}
		return points;
	}

	$collect(points) {
		for (const c of this.$path) if (c.isValid) points.push(c);
	}

	pathLength() {
		readUntracked('pathLength()');
		return this.$path.length;
	}

	coordinateAt(index) {
		readUntracked('coordinateAt()');
		return this.$path[index] === undefined ? new Coordinate() : this.$path[index];
	}

	addCoordinate(coordinate) {
		this.$path.push(asCoordinate(coordinate));
		this.$update();
		noteWrite(this, 'path');
	}

	insertCoordinate(index, coordinate) {
		const at = clamp(Math.trunc(Number(index)) || 0, 0, this.$path.length);
		this.$path.splice(at, 0, asCoordinate(coordinate));
		this.$update();
		noteWrite(this, 'path');
	}

	setCoordinate(index, coordinate) {
		if (this.$path[index] === undefined) return;
		this.$path[index] = asCoordinate(coordinate);
		this.$update();
		noteWrite(this, 'path');
	}

	removeCoordinate(coordinate) {
		const target = asCoordinate(coordinate);
		const at = this.$path.findIndex((c) => c.latitude === target.latitude && c.longitude === target.longitude);
		if (at < 0) return;
		this.$path.splice(at, 1);
		this.$update();
		noteWrite(this, 'path');
	}
}
defineProp(
	MapPathShape.prototype,
	'path',
	function () {
		return this.$path.slice();
	},
	function (v) {
		this.$path = asCoordinateList(v);
		this.$update();
	},
);

export class MapPolyline extends MapPathShape {
	constructor() {
		super();
		this.$typeName = 'MapPolyline';
		this.$lineColor = BLACK;
		this.$lineWidth = 1;
		this.$line = null;
	}

	get line() {
		return this.$line !== null ? this.$line : (this.$line = new MapLineGroup(this));
	}

	$paint(r, opacity) {
		if (this.$map === null) return;
		strokeMapPath(r, this.$points(), false, this.$lineWidth, this.$lineColor, opacity);
	}
}

export class MapPolygon extends MapPathShape {
	constructor() {
		super();
		this.$typeName = 'MapPolygon';
	}

	$paint(r, opacity) {
		if (this.$map === null) return;
		const points = this.$points();
		fillMapPolygon(r, points, this.$color, opacity);
		strokeMapPath(r, points, true, this.$borderWidth, this.$borderColor, opacity);
	}
}

// The delegates of a MapItemView are children of the map: it is a Repeater whose parent is the map.
export class MapItemView extends Repeater {
	constructor() {
		super();
		this.$typeName = 'MapItemView';
		this.$autoFit = false;
	}
}
defineField(MapItemView.prototype, 'autoFitViewport', '$autoFit', toBool);

// ----- Drawing helpers of the map items (flat [x0, y0, x1, y1, ...] points in map coordinates) -----

function fillMapConvex(r, points, color, opacity) {
	if (color.a <= 0 || points.length < 6) return;
	r.fillPolygon(points, r.pack(color, opacity), true);
}

// Ear clipping: the triangles (indexes into the points) of a simple polygon.
function triangulate(points) {
	const n = points.length >> 1;
	const order = [];
	for (let i = 0; i < n; i++) order.push(i);
	let area = 0;
	for (let i = 0; i < n; i++) {
		const j = (i + 1) % n;
		area += points[2 * i] * points[2 * j + 1] - points[2 * j] * points[2 * i + 1];
	}
	if (area < 0) order.reverse();
	const cross = (a, b, px, py) => (points[2 * b] - points[2 * a]) * (py - points[2 * a + 1]) - (points[2 * b + 1] - points[2 * a + 1]) * (px - points[2 * a]);
	const out = [];
	let v = 0;
	let guard = n * n;
	while (order.length > 3 && guard-- > 0) {
		const m = order.length;
		const a = order[(v + m - 1) % m];
		const b = order[v % m];
		const c = order[(v + 1) % m];
		let ear = cross(a, b, points[2 * c], points[2 * c + 1]) > 0;
		for (let k = 0; ear && k < m; k++) {
			const p = order[k];
			if (p === a || p === b || p === c) continue;
			const px = points[2 * p];
			const py = points[2 * p + 1];
			if (cross(a, b, px, py) >= 0 && cross(b, c, px, py) >= 0 && cross(c, a, px, py) >= 0) ear = false;
		}
		if (ear) {
			out.push(a, b, c);
			order.splice(v % m, 1);
			v %= order.length;
		} else {
			v = (v + 1) % m;
		}
	}
	for (let i = 1; i + 1 < order.length; i++) out.push(order[0], order[i], order[i + 1]);
	return out;
}

function fillMapPolygon(r, points, color, opacity) {
	if (color.a <= 0 || points.length < 6) return;
	r.fillTriangles(points, triangulate(points), r.pack(color, opacity), true);
}

function fillMapDisc(r, x, y, radius, packed) {
	const points = [];
	for (let i = 0; i < 12; i++) {
		const a = (i * Math.PI) / 6;
		points.push(x + radius * Math.cos(a), y + radius * Math.sin(a));
	}
	r.fillPolygon(points, packed, true);
}

// A line of the given width through the points (a closed path also joins the last point with the first).
function strokeMapPath(r, points, closed, width, color, opacity) {
	const n = points.length >> 1;
	if (width <= 0 || color.a <= 0 || n < 2) return;
	const packed = r.pack(color, opacity);
	const segments = closed ? n : n - 1;
	const half = width / 2;
	for (let i = 0; i < segments; i++) {
		const j = (i + 1) % n;
		const x0 = points[2 * i];
		const y0 = points[2 * i + 1];
		const dx = points[2 * j] - x0;
		const dy = points[2 * j + 1] - y0;
		const length = Math.hypot(dx, dy);
		if (length < 1e-6) continue;
		const nx = (-dy / length) * half;
		const ny = (dx / length) * half;
		r.fillPolygon([x0 + nx, y0 + ny, points[2 * j] + nx, points[2 * j + 1] + ny, points[2 * j] - nx, points[2 * j + 1] - ny, x0 - nx, y0 - ny], packed, true);
	}
	// Round joins close the gaps between the segments. Overlapping translucent discs would show, so they are only for opaque lines.
	if (width >= 3 && packed >>> 24 === 255) {
		for (let i = closed ? 0 : 1; i < (closed ? n : n - 1); i++) fillMapDisc(r, points[2 * i], points[2 * i + 1], half, packed);
	}
}

// ----- Map -----

export class MapItem extends Item {
	constructor() {
		super();
		this.$typeName = 'Map';
		this.$clip = true;
		this.$plugin = null;
		this.$center = new Coordinate(0, 0);
		this.$live = null;
		this.$ready = false;
		this.$zoom = 8;
		this.$bearing = 0;
		this.$minZoom = 0;
		this.$maxZoom = MAP_MAX_ZOOM;
		this.$color = MAP_BACKGROUND;
		this.$copyrights = true;
		this.$tiles = new Map();
		this.$template = '';
		this.$tick = 0;
		this.$attribution = null;
		this.$renderer = null;
		this.$warned = false;
	}

	// ----- projection -----

	$world() {
		return MAP_TILE * Math.pow(2, this.$zoom);
	}

	// The map is turned around its middle so that the compass direction `bearing` is at the top: counter-clockwise by
	// `bearing`. $turn gives the offset in the map of an offset in the world, $unturn the offset in the world of an offset
	// in the map.
	$turn(dx, dy) {
		if (this.$bearing === 0) return { x: dx, y: dy };
		const a = geoRad(this.$bearing);
		const c = Math.cos(a);
		const s = Math.sin(a);
		return { x: dx * c + dy * s, y: dy * c - dx * s };
	}

	$unturn(dx, dy) {
		if (this.$bearing === 0) return { x: dx, y: dy };
		const a = geoRad(this.$bearing);
		const c = Math.cos(a);
		const s = Math.sin(a);
		return { x: dx * c - dy * s, y: dx * s + dy * c };
	}

	// The position in the map of a coordinate (the copy of the world nearest to the center).
	$project(coordinate) {
		const size = this.$world();
		let dx = geoX(coordinate.longitude, size) - geoX(this.$center.longitude, size);
		dx -= Math.round(dx / size) * size;
		const dy = geoY(coordinate.latitude, size) - geoY(this.$center.latitude, size);
		const turned = this.$turn(dx, dy);
		return { x: this.$aw / 2 + turned.x, y: this.$ah / 2 + turned.y };
	}

	$fromWorld(x, y) {
		const size = this.$world();
		return new Coordinate(geoLat(clamp(y, 0, size), size), geoWrapLongitude(geoLon(x, size)));
	}

	$coordinateAt(px, py) {
		const size = this.$world();
		const d = this.$unturn(px - this.$aw / 2, py - this.$ah / 2);
		return this.$fromWorld(geoX(this.$center.longitude, size) + d.x, geoY(this.$center.latitude, size) + d.y);
	}

	// Moves the center so that the coordinate is at (px, py).
	$alignCoordinate(coordinate, px, py) {
		const size = this.$world();
		const d = this.$unturn(px - this.$aw / 2, py - this.$ah / 2);
		this.center = this.$fromWorld(geoX(coordinate.longitude, size) - d.x, geoY(coordinate.latitude, size) - d.y);
	}

	// The smallest zoom level: the whole world has to fill the larger side of the map, like in Qt.
	$effectiveMinZoom() {
		const size = Math.max(this.$aw, this.$ah);
		return Math.max(this.$minZoom, size > MAP_TILE ? Math.min(Math.log2(size / MAP_TILE), this.$maxZoom) : 0);
	}

	// ----- children -----

	$arrange() {
		// A map that became smaller than the world at its zoom level has to zoom in.
		const minZoom = this.$effectiveMinZoom();
		if (this.$zoom < minZoom) {
			this.$zoom = minZoom;
			reportMapChange(this, 'zoomLevel');
		}
		// The map is ready once it has a plugin and a size.
		if (!this.$ready && this.$plugin !== null && this.$aw > 0 && this.$ah > 0) {
			this.$ready = true;
			markReaders(this, 'mapReady');
			reportMapChange(this, 'mapReady');
		}
		for (const child of this.$children) {
			if (child instanceof MapObject) child.$place(this);
		}
	}

	$fitPoints(points) {
		if (points.length === 0 || this.$aw <= 0 || this.$ah <= 0) return;
		let minLat = 90;
		let maxLat = -90;
		let minLon = 180;
		let maxLon = -180;
		for (const c of points) {
			minLat = Math.min(minLat, c.latitude);
			maxLat = Math.max(maxLat, c.latitude);
			minLon = Math.min(minLon, c.longitude);
			maxLon = Math.max(maxLon, c.longitude);
		}
		const top = geoY(maxLat, 1);
		const bottom = geoY(minLat, 1);
		let zoom = this.$maxZoom;
		if (maxLon > minLon) zoom = Math.min(zoom, Math.log2(this.$aw / (MAP_TILE * ((maxLon - minLon) / 360))));
		if (bottom > top) zoom = Math.min(zoom, Math.log2(this.$ah / (MAP_TILE * (bottom - top))));
		// Qt shows the items at the whole zoom level that still contains all of them.
		this.zoomLevel = Math.floor(zoom);
		this.center = new Coordinate(geoLat((top + bottom) / 2, 1), (minLon + maxLon) / 2);
	}

	$mapPoints(visibleOnly) {
		const points = [];
		for (const child of this.$children) {
			if (child instanceof MapObject && (!visibleOnly || child.$visible)) child.$collect(points);
		}
		return points;
	}

	get mapItems() {
		return this.$children.filter((child) => child instanceof MapObject);
	}

	fitViewportToMapItems() {
		this.$fitPoints(this.$mapPoints(false));
	}

	fitViewportToVisibleMapItems() {
		this.$fitPoints(this.$mapPoints(true));
	}

	addMapItem(item) {
		if (item instanceof MapObject) this.$adopt(item);
	}

	removeMapItem(item) {
		if (item instanceof MapObject && this.$children.includes(item)) this.$removeChild(item);
	}

	clearMapItems() {
		for (const child of this.$children.slice()) {
			if (child instanceof MapObject) this.$removeChild(child);
		}
	}

	// The coordinate at a position of the map, invalid outside of it when clipToViewPort is true.
	toCoordinate(position, clipToViewPort = true) {
		readUntracked('toCoordinate()');
		this.$ensureGeometry();
		if (position === null || typeof position !== 'object') return new Coordinate();
		const x = Number(position.x);
		const y = Number(position.y);
		if (!Number.isFinite(x) || !Number.isFinite(y)) return new Coordinate();
		if (clipToViewPort && (x < 0 || y < 0 || x > this.$aw || y > this.$ah)) return new Coordinate();
		return this.$coordinateAt(x, y);
	}

	// The position in the map of a coordinate, (NaN, NaN) outside of it when clipToViewPort is true.
	fromCoordinate(coordinate, clipToViewPort = true) {
		readUntracked('fromCoordinate()');
		this.$ensureGeometry();
		const c = asCoordinate(coordinate);
		if (!c.isValid) return { x: NaN, y: NaN };
		const p = this.$project(c);
		if (clipToViewPort && (p.x < 0 || p.y < 0 || p.x > this.$aw || p.y > this.$ah)) return { x: NaN, y: NaN };
		return p;
	}

	alignCoordinateToPoint(coordinate, point) {
		const c = asCoordinate(coordinate);
		if (!c.isValid || point === null || typeof point !== 'object') return;
		this.$alignCoordinate(c, Number(point.x), Number(point.y));
	}

	// Moves the map by (dx, dy) in its own (turned) frame.
	pan(dx, dy) {
		const size = this.$world();
		const d = this.$unturn(Number(dx), Number(dy));
		this.center = this.$fromWorld(geoX(this.$center.longitude, size) + d.x, geoY(this.$center.latitude, size) + d.y);
	}

	clearData() {
		this.$dropTiles();
		this.$update();
	}

	// ----- tiles -----

	$tileTemplate() {
		let host = '';
		for (const parameter of this.$plugin.$params()) {
			if (parameter.$name === 'osm.mapping.custom.host' || parameter.$name === 'osm.mapping.host') host = String(parameter.$value);
		}
		if (host === '') return MAP_DEFAULT_TILES;
		if (/\{z\}|%z/.test(host)) return host.replace(/%z/g, '{z}').replace(/%x/g, '{x}').replace(/%y/g, '{y}');
		return `${host.replace(/\/+$/, '')}/{z}/{x}/{y}.png`;
	}

	$copyrightText() {
		for (const parameter of this.$plugin.$params()) {
			if (parameter.$name === 'osm.mapping.copyright') return String(parameter.$value);
		}
		return this.$template === MAP_DEFAULT_TILES ? MAP_DEFAULT_COPYRIGHT : '';
	}

	$dropTiles() {
		if (this.$renderer !== null) {
			for (const entry of this.$tiles.values()) if (entry.page !== null) this.$renderer.dropPage(entry.page);
		}
		this.$tiles.clear();
	}

	$tile(z, x, y) {
		const key = `${z}/${x}/${y}`;
		let entry = this.$tiles.get(key);
		if (entry === undefined) {
			entry = { status: 2, img: null, page: null, used: 0 };
			this.$tiles.set(key, entry);
			this.$loadTile(entry, this.$template.replace(/\{z\}/g, z).replace(/\{x\}/g, x).replace(/\{y\}/g, y));
		}
		entry.used = this.$tick;
		return entry;
	}

	$loadTile(entry, url) {
		const Picture = globalThis.Image;
		if (typeof Picture !== 'function' || typeof document === 'undefined') {
			entry.status = 3;
			return;
		}
		const picture = new Picture();
		picture.crossOrigin = 'anonymous';
		picture.onload = () => {
			if (this.$destroyed) return;
			entry.img = picture;
			entry.status = 1;
			this.$update();
		};
		picture.onerror = () => {
			entry.status = 3;
		};
		picture.src = url;
	}

	// The texture page of a loaded tile, or null while it is not ready.
	$tilePage(r, entry) {
		if (entry.page !== null) return entry.page;
		if (entry.status !== 1 || entry.img === null || typeof document === 'undefined') return null;
		const size = Math.min(512, entry.img.naturalWidth || MAP_TILE);
		const canvas = document.createElement('canvas');
		canvas.width = size;
		canvas.height = size;
		const context = canvas.getContext('2d');
		context.drawImage(entry.img, 0, 0, size, size);
		try {
			context.getImageData(0, 0, 1, 1);
		} catch (error) {
			if (error.name !== 'SecurityError') throw error;
			const source = entry.img.src;
			entry.status = 3;
			entry.img = null;
			hooks.report(error, `Map tile '${source}'`);
			return null;
		}
		entry.img = null;
		entry.page = { canvas, context: null, texture: null, dirty: true, size, nearest: false };
		return entry.page;
	}

	$drawTile(r, z, x, y, px, py, size, opacity) {
		const entry = this.$tile(z, x, y);
		const page = this.$tilePage(r, entry);
		if (page !== null) {
			r.image(page, px, py, size, size, 0, 0, 1, 1, opacity);
			return;
		}
		// While a tile loads, the part of a tile of a lower zoom level that covers it is shown.
		for (let d = 1; d <= 3 && z - d >= 0; d++) {
			const parent = this.$tiles.get(`${z - d}/${x >> d}/${y >> d}`);
			if (parent === undefined) continue;
			const parentPage = this.$tilePage(r, parent);
			if (parentPage === null) continue;
			parent.used = this.$tick;
			const span = 1 / (1 << d);
			const u = (x & ((1 << d) - 1)) * span;
			const v = (y & ((1 << d) - 1)) * span;
			r.image(parentPage, px, py, size, size, u, v, u + span, v + span, opacity);
			return;
		}
	}

	$paintTiles(r, opacity) {
		const z = clamp(Math.floor(this.$zoom), 0, MAP_MAX_TILE_ZOOM);
		const size = MAP_TILE * Math.pow(2, this.$zoom - z);
		const count = 1 << z;
		const world = this.$world();
		const left = geoX(this.$center.longitude, world) - this.$aw / 2;
		const top = geoY(this.$center.latitude, world) - this.$ah / 2;
		// The tiles that a turned map shows are those under the corners of the map, taken back to the world.
		let minX = left;
		let maxX = left + this.$aw;
		let minY = top;
		let maxY = top + this.$ah;
		if (this.$bearing !== 0) {
			minX = minY = Infinity;
			maxX = maxY = -Infinity;
			for (const [cornerX, cornerY] of [[-1, -1], [1, -1], [1, 1], [-1, 1]]) {
				const d = this.$unturn((cornerX * this.$aw) / 2, (cornerY * this.$ah) / 2);
				minX = Math.min(minX, left + this.$aw / 2 + d.x);
				maxX = Math.max(maxX, left + this.$aw / 2 + d.x);
				minY = Math.min(minY, top + this.$ah / 2 + d.y);
				maxY = Math.max(maxY, top + this.$ah / 2 + d.y);
			}
		}
		const x0 = Math.floor(minX / size);
		const x1 = Math.floor(maxX / size);
		const y0 = Math.max(0, Math.floor(minY / size));
		const y1 = Math.min(count - 1, Math.floor(maxY / size));
		if ((x1 - x0 + 1) * (y1 - y0 + 1) > 400) return;
		const a = r.ma, b = r.mb, c = r.mc, d = r.md, e = r.me, f = r.mf;
		if (this.$bearing !== 0) {
			const angle = geoRad(this.$bearing);
			r.rotateScaleAround(this.$aw / 2, this.$ah / 2, Math.cos(angle), -Math.sin(angle), 1);
		}
		for (let ty = y0; ty <= y1; ty++) {
			for (let tx = x0; tx <= x1; tx++) {
				this.$drawTile(r, z, ((tx % count) + count) % count, ty, tx * size - left, ty * size - top, size, opacity);
			}
		}
		r.setMatrix(a, b, c, d, e, f);
		if (this.$tiles.size > MAP_MAX_TILES) this.$evictTiles(r);
	}

	// Drops the tiles that were not shown for the longest time.
	$evictTiles(r) {
		const old = [...this.$tiles.entries()].filter(([, entry]) => entry.used !== this.$tick).sort((a, b) => a[1].used - b[1].used);
		for (let i = 0; i < old.length && this.$tiles.size > MAP_MAX_TILES * 0.75; i++) {
			if (old[i][1].page !== null) r.dropPage(old[i][1].page);
			this.$tiles.delete(old[i][0]);
		}
	}

	// ----- drawing -----

	$renderContent(r, opacity) {
		const clipToken = r.beginClip(this.$aw, this.$ah);
		if (clipToken === null) return;
		this.$paint(r, opacity);
		const children = this.$childrenByZ();
		for (let i = 0; i < children.length; i++) children[i].$render(r, opacity);
		this.$paintOverlay(r, opacity);
		r.endClip(clipToken);
	}

	$paint(r, opacity) {
		drawRectangle(r, r.pack(this.$color, opacity), 0, 0, 0, false, 0, 0, this.$aw, this.$ah);
		if (this.$plugin === null) return;
		if (this.$plugin.$name !== 'osm') {
			if (!this.$warned) {
				this.$warned = true;
				console.warn(`Map: the plugin '${this.$plugin.$name}' is not supported, only 'osm' is`);
			}
			return;
		}
		this.$renderer = r;
		this.$tick++;
		const template = this.$tileTemplate();
		if (template !== this.$template) {
			this.$dropTiles();
			this.$template = template;
		}
		this.$paintTiles(r, opacity);
	}

	$paintOverlay(r, opacity) {
		if (!this.$copyrights || this.$plugin === null || this.$plugin.$name !== 'osm') return;
		const text = this.$copyrightText();
		if (text === '') return;
		let label = this.$attribution;
		if (label === null) {
			label = this.$attribution = new Text();
			label.$pixelSize = 11;
			label.$color = MAP_ATTRIBUTION_COLOR;
		}
		label.$text = text;
		const metrics = label.$metrics();
		label.$aw = Math.ceil(metrics.implicitWidth);
		label.$ah = Math.ceil(metrics.implicitHeight);
		const w = label.$aw + 8;
		const h = label.$ah + 4;
		const x = this.$aw - w;
		const y = this.$ah - h;
		drawRectangle(r, r.pack(MAP_ATTRIBUTION_BACKGROUND, opacity), 0, 0, 0, false, x, y, w, h);
		const a = r.ma, b = r.mb, c = r.mc, d = r.md, e = r.me, f = r.mf;
		r.translate(x + 4, y + 2);
		label.$paint(r, opacity);
		r.setMatrix(a, b, c, d, e, f);
	}

	$destroy() {
		this.$dropTiles();
		super.$destroy();
	}
}

// A change of a property that the map itself makes (a drag, the wheel) reports `onXChanged` like a script write.
function reportMapChange(map, name) {
	if (hooks.changed !== null && map.$chg !== undefined) hooks.changed(map, name);
}

defineProp(
	MapItem.prototype,
	'center',
	function () {
		if (this.$live === null) {
			this.$live = liveCoordinate(this.$center, () => {
				// The next read returns a new object, so that onCenterChanged sees a change.
				this.$live = null;
				this.$update();
				reportMapChange(this, 'center');
			});
		}
		return this.$live;
	},
	function (v) {
		const c = asCoordinate(v);
		if (!c.isValid) return;
		const next = new Coordinate(clamp(c.latitude, -MAP_MAX_LATITUDE, MAP_MAX_LATITUDE), c.longitude, c.altitude);
		if (next.latitude === this.$center.latitude && next.longitude === this.$center.longitude) return;
		this.$center = next;
		this.$live = null;
		this.$update();
		reportMapChange(this, 'center');
	},
);
defineReadOnly(MapItem.prototype, 'mapReady', function () {
	return this.$ready;
});
defineProp(
	MapItem.prototype,
	'zoomLevel',
	function () {
		return this.$zoom;
	},
	function (v) {
		if (toFloat(v) < 0) return;
		const next = clamp(toFloat(v), this.$effectiveMinZoom(), this.$maxZoom);
		if (next === this.$zoom) return;
		this.$zoom = next;
		this.$update();
		reportMapChange(this, 'zoomLevel');
	},
);
// The compass direction at the top of the map, 0 (north) up to 360 (not included); a value outside is wrapped.
defineProp(
	MapItem.prototype,
	'bearing',
	function () {
		return this.$bearing;
	},
	function (v) {
		const value = toFloat(v);
		if (!Number.isFinite(value)) return;
		const next = ((value % 360) + 360) % 360;
		if (next === this.$bearing) return;
		this.$bearing = next;
		this.$update();
		reportMapChange(this, 'bearing');
	},
);
defineProp(
	MapItem.prototype,
	'minimumZoomLevel',
	function () {
		return this.$effectiveMinZoom();
	},
	function (v) {
		this.$minZoom = clamp(toFloat(v), 0, MAP_MAX_ZOOM);
		if (this.$zoom < this.$minZoom) this.zoomLevel = this.$minZoom;
	},
);
defineProp(
	MapItem.prototype,
	'maximumZoomLevel',
	function () {
		return this.$maxZoom;
	},
	function (v) {
		this.$maxZoom = clamp(toFloat(v), 0, MAP_MAX_ZOOM);
		if (this.$zoom > this.$maxZoom) this.zoomLevel = this.$maxZoom;
	},
);
defineProp(
	MapItem.prototype,
	'plugin',
	function () {
		return this.$plugin;
	},
	function (v) {
		const next = v instanceof PluginItem ? v : null;
		if (next === this.$plugin) return;
		this.$plugin = next;
		this.$warned = false;
		this.$update();
	},
);
defineMapColor(MapItem.prototype, 'color', '$color');
defineField(MapItem.prototype, 'copyrightsVisible', '$copyrights', toBool);

// ----- Pointer handlers (WheelHandler, DragHandler) -----

// What the scene delivers to a handler: the handlers of the items under the pointer, deepest item first.
export const POINTER_DEVICE = Object.freeze({
	UnknownDevice: 0,
	Mouse: 1,
	TouchScreen: 2,
	TouchPad: 4,
	Puck: 8,
	Stylus: 16,
	Airbrush: 32,
	AllDevices: 0x7fffffff,
});
const DRAG_THRESHOLD = 10;

// A change of a property that a handler makes itself reports `onXChanged` like a script write.
function reportHandlerChange(item, name) {
	noteWrite(item, name);
	if (hooks.changed !== null && item.$chg !== undefined) hooks.changed(item, name);
}

function buttonBits(value) {
	const bits = { NoButton: 0, LeftButton: 1, RightButton: 2, MiddleButton: 4, AllButtons: 7 };
	if (typeof value === 'string') return value in bits ? bits[value] : 1;
	return typeof value === 'number' && value !== 0 ? value : 7;
}

class PointerHandler extends Item {
	constructor(type) {
		super();
		this.$typeName = type;
		this.$nonVisual = true;
		this.$targetGiven = false;
		this.$target = null;
		this.$acceptedValue = 'LeftButton';
		this.$buttons = 1;
	}

	// The item that the handler changes: its parent unless `target` was assigned.
	get $targetItem() {
		return this.$targetGiven ? this.$target : this.$parent;
	}

	$acceptsButton(button) {
		return (this.$buttons & (button === 2 ? 2 : button === 1 ? 4 : 1)) !== 0;
	}
}
defineProp(
	PointerHandler.prototype,
	'target',
	function () {
		return this.$targetItem;
	},
	function (v) {
		this.$targetGiven = true;
		this.$target = v instanceof Item ? v : null;
	},
);
defineProp(
	PointerHandler.prototype,
	'acceptedButtons',
	function () {
		return this.$acceptedValue;
	},
	function (v) {
		this.$acceptedValue = v;
		this.$buttons = buttonBits(v);
	},
);

// `WheelHandler { property: "zoomLevel"; rotationScale: 1 / 120 }`: the wheel adds angle * rotationScale to the property
// of the target (one notch is 120).
export class WheelHandler extends PointerHandler {
	constructor() {
		super('WheelHandler');
		this.$property = '';
		this.$rotationScale = 1;
		this.$wheelRotation = 0;
		this.$orientation = 2;
		this.$devices = POINTER_DEVICE.AllDevices;
		this.$declareSignal('wheel', ['event']);
	}

	// True if the handler took the event.
	$wheel(notches, x, y, item) {
		if (!this.$enabled || (this.$devices & 5) === 0) return false;
		const vertical = this.$orientation !== 1;
		const angle = notches * 120;
		const delta = (vertical ? angle : 0) * this.$rotationScale;
		this.$wheelRotation += delta;
		reportHandlerChange(this, 'rotation');
		const target = this.$targetItem;
		if (this.$property !== '' && target !== null && target !== undefined) {
			target[this.$property] = Number(target[this.$property]) + delta;
		}
		const px = x - item.$sx;
		const py = y - item.$sy;
		this.$emit('wheel', [{ x: px, y: py, angleDelta: { x: vertical ? 0 : angle, y: vertical ? angle : 0 }, pixelDelta: { x: 0, y: 0 }, modifiers: pointerState.modifiers, inverted: false, accepted: true, position: { x: px, y: py }, scenePosition: { x, y } }]);
		return true;
	}
}
defineField(WheelHandler.prototype, 'property', '$property', toStr);
defineField(WheelHandler.prototype, 'rotationScale', '$rotationScale', toFloat);
defineField(WheelHandler.prototype, 'acceptedDevices', '$devices', (v) => (typeof v === 'number' ? v : 5));
defineField(WheelHandler.prototype, 'orientation', '$orientation', (v) => (v === 1 || v === 'Horizontal' ? 1 : 2));
defineReadOnly(WheelHandler.prototype, 'rotation', function () {
	return this.$wheelRotation;
});

// An axis of a DragHandler: `xAxis.enabled`, `xAxis.minimum`, `xAxis.maximum`.
class DragAxis {
	constructor(owner, name) {
		this.$owner = owner;
		this.$name = name;
		this.$enabled = true;
		this.$minimum = -Number.MAX_VALUE;
		this.$maximum = Number.MAX_VALUE;
	}
}
DragAxis.prototype.$group = 'axis';
for (const [name, field, coerce] of [
	['enabled', '$enabled', toBool],
	['minimum', '$minimum', toFloat],
	['maximum', '$maximum', toFloat],
]) {
	defineGroupProp(
		DragAxis.prototype,
		'axis',
		name,
		function () {
			return this[field];
		},
		function (v) {
			this[field] = coerce(v);
		},
	);
}

// `DragHandler { target: null; onTranslationChanged: map.pan(-delta.x, -delta.y) }`: a press over the parent that moves
// by more than the drag threshold starts the drag (and takes it from a MouseArea below). The target, the parent unless
// it is null, follows the pointer.
export class DragHandler extends PointerHandler {
	constructor() {
		super('DragHandler');
		this.$threshold = DRAG_THRESHOLD;
		this.$active = false;
		this.$pressed = null;
		this.$item = null;
		this.$persistent = { x: 0, y: 0 };
		this.$translation = { x: 0, y: 0 };
		this.$centroidPoint = { x: 0, y: 0 };
		this.$start = null;
		this.$xAxis = new DragAxis(this, 'xAxis');
		this.$yAxis = new DragAxis(this, 'yAxis');
		this.$declareSignal('translationChanged', ['delta']);
		this.$declareSignal('canceled', []);
	}

	get xAxis() {
		return this.$xAxis;
	}

	get yAxis() {
		return this.$yAxis;
	}

	$press(x, y, item) {
		this.$pressed = { x, y };
		this.$item = item;
		this.$centroidPoint = { x, y };
	}

	$setActive(active) {
		if (this.$active === active) return;
		this.$active = active;
		reportHandlerChange(this, 'active');
	}

	// True when the drag starts with this move.
	$move(x, y) {
		if (this.$pressed === null || !this.$enabled) return false;
		this.$centroidPoint = { x, y };
		const dx = this.$xAxis.$enabled ? x - this.$pressed.x : 0;
		const dy = this.$yAxis.$enabled ? y - this.$pressed.y : 0;
		let started = false;
		if (!this.$active) {
			const over = (this.$xAxis.$enabled && Math.abs(dx) >= this.$threshold) || (this.$yAxis.$enabled && Math.abs(dy) >= this.$threshold);
			if (!over) return false;
			const target = this.$targetItem;
			this.$start = target === null || target === undefined ? null : { x: target.$x, y: target.$y };
			started = true;
			this.$setActive(true);
		}
		const total = { x: this.$persistent.x + dx, y: this.$persistent.y + dy };
		const delta = { x: total.x - this.$translation.x, y: total.y - this.$translation.y };
		this.$translation = total;
		const target = this.$targetItem;
		if (this.$start !== null && target !== null && target !== undefined) {
			if (this.$xAxis.$enabled) target.x = clamp(this.$start.x + dx, this.$xAxis.$minimum, this.$xAxis.$maximum);
			if (this.$yAxis.$enabled) target.y = clamp(this.$start.y + dy, this.$yAxis.$minimum, this.$yAxis.$maximum);
		}
		if (delta.x !== 0 || delta.y !== 0) {
			reportHandlerChange(this, 'translation');
			this.$emit('translationChanged', [delta]);
		}
		return started;
	}

	// The drag is over (the button was released) or another handler took it.
	$release(canceled) {
		this.$pressed = null;
		if (this.$active) {
			this.$persistent = { x: this.$translation.x, y: this.$translation.y };
			this.$start = null;
			this.$setActive(false);
			if (canceled) this.$emit('canceled', []);
		}
	}
}
defineField(DragHandler.prototype, 'dragThreshold', '$threshold', toFloat);
defineReadOnly(DragHandler.prototype, 'active', function () {
	return this.$active;
});
defineReadOnly(DragHandler.prototype, 'translation', function () {
	return this.$translation;
});
defineReadOnly(DragHandler.prototype, 'activeTranslation', function () {
	return this.$active && this.$pressed !== null ? { x: this.$translation.x - this.$persistent.x, y: this.$translation.y - this.$persistent.y } : { x: 0, y: 0 };
});
defineReadOnly(DragHandler.prototype, 'persistentTranslation', function () {
	return this.$persistent;
});
defineReadOnly(DragHandler.prototype, 'centroid', function () {
	const item = this.$item === null ? this.$parent : this.$item;
	const scene = this.$centroidPoint;
	const press = this.$pressed === null ? scene : this.$pressed;
	const ox = item === null || item === undefined ? 0 : item.$sx;
	const oy = item === null || item === undefined ? 0 : item.$sy;
	return {
		position: { x: scene.x - ox, y: scene.y - oy },
		scenePosition: { x: scene.x, y: scene.y },
		pressPosition: { x: press.x - ox, y: press.y - oy },
		scenePressPosition: { x: press.x, y: press.y },
	};
});

// The rows of a model change without a property being written: a binding that reads them runs on every pass.
function readsUntracked(type, names) {
	for (const name of names) {
		const original = type.prototype[name];
		type.prototype[name] = function (...args) {
			readUntracked(`${type.name}.${name}()`);
			return original.apply(this, args);
		};
	}
}
// The rows of a model are read through these methods: a binding that calls one follows the rows (readRows). A script
// that takes a row with `get` may change it, so the readers are marked.
function readsRows(type, names, handsOutRows) {
	for (const name of names) {
		const original = type.prototype[name];
		type.prototype[name] = function (...args) {
			if (hooks.reading !== null) readRows(this);
			else if (handsOutRows) markReaders(this, '$rows');
			return original.apply(this, args);
		};
	}
}
readsRows(ListModel, ['get'], true);
readsRows(TreeItemModel, ['toJson', 'containsKey', 'getData', 'getTreeItemModel', 'getItemsCount', 'getKeys', 'isValidData'], false);
readsRows(TreeItemModel, ['get'], true);
readsUntracked(SdlList, ['get']);

export const BUILTIN_TYPES = new Map([
	['RegularExpressionValidator', RegularExpressionValidator],
	['IntValidator', IntValidator],
	['DoubleValidator', DoubleValidator],
	['Settings', Settings],
	['WebSocket', WebSocketItem],
	['GqlModel', GqlModel],
	['GqlRequest', GqlRequest],
	['RemoteFileController', RemoteFileController],
	['BaseClass', BaseClass],
	['BaseModel', BaseModel],
	['FileDialog', FileDialog],
	['DropArea', DropArea],
	['Instantiator', Instantiator],
	['FolderDialog', FolderDialog],
	['FileIO', FileIO],
	['Item', Item],
	['Rectangle', Rectangle],
	['DropShadow', DropShadow],
	['Text', Text],
	['Canvas', Canvas],
	['MouseArea', MouseArea],
	['GridLayout', GridLayout],
	['StackLayout', StackLayout],
	['FlexboxLayout', FlexboxLayout],
	['LayoutItemProxy', LayoutItemProxy],
	['ListView', ListView],
	['ScrollBar', ScrollBar],
	['FontLoader', FontLoader],
	['Image', ImageItem],
	['WheelHandler', WheelHandler],
	['DragHandler', DragHandler],
	['Map', MapItem],
	['Plugin', PluginItem],
	['PluginParameter', PluginParameter],
	['MapQuickItem', MapQuickItem],
	['MapCircle', MapCircle],
	['MapRectangle', MapRectangle],
	['MapPolyline', MapPolyline],
	['MapPolygon', MapPolygon],
	['MapItemView', MapItemView],
	['Flickable', Flickable],
	['TextEdit', TextEdit],
	['TextInput', TextInput],
	['GridView', GridView],
	['Timer', Timer],
	['QtObject', QtObject],
	['Shortcut', Shortcut],
	['TestCase', TestCase],
	['Gradient', Gradient],
	['GradientStop', GradientStop],
]);
