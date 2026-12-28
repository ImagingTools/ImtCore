// The scene: the root item, the frame (layout, bindings, painting) and the mouse input.

import { DragHandler, flushLazyViews, updateDrags, getFocusItem, userGestureScope, Item, setDestroyObserver, setFocusItem, setFrameLoop, MouseArea, WheelHandler } from './items.js';

const MAX_PASSES = 10;

// Qt::CursorShape → CSS `cursor` on the host canvas.
const CURSOR_CSS = Object.freeze({
	0: 'default', // ArrowCursor
	1: 'n-resize', // UpArrowCursor
	2: 'crosshair', // CrossCursor
	3: 'wait', // WaitCursor
	4: 'text', // IBeamCursor
	5: 'ns-resize', // SizeVerCursor
	6: 'ew-resize', // SizeHorCursor
	7: 'nesw-resize', // SizeBDiagCursor
	8: 'nwse-resize', // SizeFDiagCursor
	9: 'move', // SizeAllCursor
	10: 'none', // BlankCursor
	11: 'row-resize', // SplitVCursor
	12: 'col-resize', // SplitHCursor
	13: 'pointer', // PointingHandCursor
	14: 'not-allowed', // ForbiddenCursor
	15: 'help', // WhatsThisCursor
	16: 'progress', // BusyCursor
	17: 'grab', // OpenHandCursor
	18: 'grabbing', // ClosedHandCursor
});

function cssCursor(shape) {
	if (typeof shape === 'number' && CURSOR_CSS[shape] !== undefined) return CURSOR_CSS[shape];
	if (typeof shape === 'string') {
		const named = {
			ArrowCursor: 'default',
			PointingHandCursor: 'pointer',
			IBeamCursor: 'text',
			WaitCursor: 'wait',
			BusyCursor: 'progress',
			ForbiddenCursor: 'not-allowed',
			SizeAllCursor: 'move',
			SizeHorCursor: 'ew-resize',
			SizeVerCursor: 'ns-resize',
			SplitHCursor: 'col-resize',
			SplitVCursor: 'row-resize',
			OpenHandCursor: 'grab',
			ClosedHandCursor: 'grabbing',
			CrossCursor: 'crosshair',
			BlankCursor: 'none',
			WhatsThisCursor: 'help',
		};
		if (named[shape] !== undefined) return named[shape];
		if (CURSOR_CSS[shape] !== undefined) return CURSOR_CSS[shape];
	}
	return 'default';
}

export class Scene {
	constructor(renderer, engine) {
		this.renderer = renderer;
		this.engine = engine;
		this.root = new Item();
		this.root.$typeName = 'Scene';
		this.root.$isFocusScope = true;
		this.width = 0;
		this.height = 0;
		this.dpr = 1;
		this.hovered = null;
		this.pressed = null;
		this.pressedButton = 0;
		// The DragHandlers that a press went to: the first one that moves far enough takes the drag.
		this.dragging = [];
		this.flickViews = [];
		this.passedAreas = [];
		this.$cursorCss = '';

		this.frameHandler = null; // (seconds) => void, called before every frame
		this.frames = 0; // painted frames since the last reset of the statistics
		this.layoutMs = 0;
		this.paintMs = 0;
		this.skipNextCount = false; // the next painted frame is not counted

		setDestroyObserver((item) => {
			if (this.hovered === item) this.hovered = null;
			if (this.pressed === item) this.pressed = null;
			if (getFocusItem() === item) setFocusItem(null);
			this.syncCursor();
		});
	}

	resize(width, height, dpr) {
		if (width === this.width && height === this.height && dpr === this.dpr) return;
		this.width = width;
		this.height = height;
		this.dpr = dpr;
		this.root.width = width;
		this.root.height = height;
		this.root.$update();
	}

	// Runs one frame; returns true if something was painted.
	drawFrame(seconds) {
		// The main font of the Style is read again once in every frame (see Engine.mainFontFamily)
		if (this.engine !== null && this.engine !== undefined) this.engine.fontStamp = -1;
		if (this.frameHandler !== null) this.frameHandler(seconds);
		// An area that was hidden or disabled while its button is down loses the press.
		const pressed = this.pressed;
		if (pressed !== null && typeof pressed.$pressLost === 'function' && pressed.$pressLost()) {
			this.pressed = null;
			this.dragging = [];
			pressed.$cancelPress();
			this.syncCursor();
		}
		const root = this.root;
		if ((!root.$updateRequested && this.engine.dirty.size === 0) || this.width <= 0 || this.height <= 0) {
			this.layoutMs = 0;
			this.paintMs = 0;
			return false;
		}

		const start = performance.now();
		setFrameLoop(true);
		try {
			const engine = this.engine;
			engine.frameId++;
			for (let pass = 0; pass < MAX_PASSES; pass++) {
				root.$updateRequested = false;
				root.$layout();
				if (engine.bindingCount > 0) engine.evaluateBindings();
				if (!root.$updateRequested && engine.dirty.size === 0) break;
			}
			if (engine.dirty.size > 0) root.$updateRequested = true;
			// A list builds the rows of its cache buffer a few in a frame.
			flushLazyViews();
			// A Binding with `delayed: true` has a value left for the next frame.
			if (engine.wantFrame) {
				engine.wantFrame = false;
				root.$updateRequested = true;
			}
			if (engine.auditMode && engine.auditSweep() > 0) root.$updateRequested = true;
			// What the items that are dragged are over (DropArea) is known after the layout.
			updateDrags();
		} finally {
			setFrameLoop(false);
		}
		const layoutDone = performance.now();

		const r = this.renderer;
		r.beginFrame(this.width, this.height, this.dpr, 24, 24, 28);
		root.$render(r, 1);
		r.endFrame();
		const end = performance.now();

		// The frame that only redraws the statistics text must not replace the numbers it shows.
		if (this.skipNextCount) {
			this.skipNextCount = false;
		} else {
			this.layoutMs = layoutDone - start;
			this.paintMs = end - layoutDone;
			this.frames++;
		}
		// Bindings may change cursorShape (e.g. containsPress) during the frame.
		this.syncCursor();
		return true;
	}

	// ----- input (CSS pixel coordinates in the scene) -----

	// A DragHandler that starts takes the drag from the others and from the item that was pressed (a MouseArea).
	moveHandlers(x, y) {
		if (this.dragging.length === 0) return;
		for (const handler of this.dragging.slice()) {
			if (!this.dragging.includes(handler)) continue;
			const wasActive = handler.$active;
			// An item that prevents stealing keeps the press: the handler does not start.
			if (!wasActive && this.pressed !== null && this.pressed.$preventStealing === true) continue;
			if (!handler.$move(x, y) || wasActive) continue;
			for (const other of this.dragging) if (other !== handler) other.$release(true);
			this.dragging = [handler];
			const target = this.pressed;
			if (target !== null && target.$preventStealing !== true) {
				this.pressed = null;
				if (typeof target.$cancelPress === 'function') target.$cancelPress();
				else target.$pressChanged(false);
			}
		}
	}

	// Qt: a Flickable takes the drag from the item that was pressed in it (a MouseArea gets `canceled`), unless that item prevents stealing.
	moveFlickViews(x, y) {
		for (const view of this.flickViews.slice()) {
			if (view === this.pressed || !this.flickViews.includes(view)) continue;
			if (this.pressed !== null && (this.pressed.$preventStealing === true || this.pressed.$dragsTarget === true)) return;
			view.$mouseMoveAt(x, y);
			if (!view.$flags.dragging) continue;
			const target = this.pressed;
			for (const other of this.flickViews) if (other !== view) other.$pressChanged(false);
			this.flickViews = [view];
			this.pressed = view;
			if (target !== null) {
				if (typeof target.$cancelPress === 'function') target.$cancelPress();
				else target.$pressChanged(false);
			}
		}
	}

	pointerMove(x, y) {
		this.moveHandlers(x, y);
		this.moveFlickViews(x, y);
		if (this.pressed !== null) this.pressed.$mouseMoveAt(x, y);
		this.setHovered(this.root.$itemAt(x, y));
		// a view that waits for the drag of the press below it is moved by moveFlickViews only
		if (this.hovered !== null && this.hovered !== this.pressed && !this.flickViews.includes(this.hovered)) this.hovered.$mouseMoveAt(x, y);
		this.syncCursor();
	}

	pointerDown(x, y, button = 0) {
		this.showKeyboardFocus(false);
		let target = this.root.$itemAt(x, y, false, button);
		this.setHovered(button === 0 ? target : this.root.$itemAt(x, y));
		this.pressed = target;
		this.pressedButton = button;
		this.dragging = [];
		this.flickViews = [];
		let eaten = null;
		// a scroll bar keeps its press: the Flickable it lies on does not drag along
		if (button === 0 && !(target !== null && target.$keepsMouseGrab === true)) {
			for (let p = target === null ? null : target.$parent; p !== null && p !== undefined; p = p.$parent) {
				if (p.$isFlickView === true && p.$acceptsMouse) {
					if (p.$mousePressAt(x, y) === true && eaten === null) eaten = p;
					this.flickViews.push(p);
				}
			}
		}
		// the press that stopped a flick is the view's: the item below the pointer does not get it
		if (eaten !== null) {
			this.flickViews = this.flickViews.filter((view) => view !== eaten);
			this.pressed = eaten;
			this.syncCursor();
			return;
		}
		const hits = [];
		this.root.$handlerItems(x, y, DragHandler, hits);
		for (const item of hits) {
			for (const handler of item.$handlers(DragHandler)) {
				if (!handler.$acceptsButton(button)) continue;
				handler.$press(x, y, item);
				this.dragging.push(handler);
			}
		}
		if (target !== null) {
			target.$pressButton = button;
			target.$pressChanged(true);
			userGestureScope(() => target.$mousePressAt(x, y));
		}
		// A MouseArea whose onPressed rejected the press (`mouse.accepted = false`) hands it to the item below (Qt).
		this.passedAreas = [];
		while (target !== null && target.$pressRejected === true) {
			target.$rejectPress();
			target.$pressPassed = true;
			this.passedAreas.push(target);
			target = this.root.$itemAt(x, y, false, button);
			this.pressed = target;
			if (target !== null) {
				target.$pressButton = button;
				target.$pressChanged(true);
				userGestureScope(() => target.$mousePressAt(x, y));
			}
		}
		for (const area of this.passedAreas) area.$pressPassed = false;
		this.syncCursor();
	}

	pointerUp(x, y) {
		for (const handler of this.dragging) handler.$release(false);
		this.dragging = [];
		const target = this.pressed;
		this.pressed = null;
		for (const view of this.flickViews) if (view !== target) view.$pressChanged(false);
		this.flickViews = [];
		if (target !== null) {
			target.$pressChanged(false);
			const passed = this.passedAreas;
			this.passedAreas = [];
			for (const area of passed) area.$pressPassed = true;
			const over = this.root.$itemAt(x, y, false, this.pressedButton);
			for (const area of passed) area.$pressPassed = false;
			if (over === target) userGestureScope(() => target.$mouseClicked());
		}
		this.syncCursor();
	}

	pointerDoubleClick(x, y, button = 0) {
		const target = this.root.$itemAt(x, y, false, button);
		if (target !== null && typeof target.$mouseDoubleClicked === 'function') target.$mouseDoubleClicked(button);
	}

	pointerLeave() {
		this.setHovered(null);
		this.syncCursor();
	}

	// Applies MouseArea.cursorShape to the host canvas (pressed area wins over hover).
	syncCursor() {
		const el = this.renderer !== null ? this.renderer.canvas : null;
		if (el === null || el.style === undefined) return;
		const target = this.pressed !== null ? this.pressed : this.hovered;
		const shape = target !== null && target.$cursorShape !== undefined ? target.$cursorShape : 0;
		const css = cssCursor(shape);
		if (css === this.$cursorCss) return;
		this.$cursorCss = css;
		el.style.cursor = css;
	}

	// `notches` is the vertical wheel, `horizontalNotches` the horizontal one; positive scrolls towards the start. The event goes
	// to the innermost view under the pointer and on to the one around it while a view hands it on (see wheelAxis in items.js).
	wheel(x, y, notches, horizontalNotches = 0) {
		const hits = [];
		this.root.$handlerItems(x, y, WheelHandler, hits);
		let taken = false;
		for (const item of hits) {
			for (const handler of item.$handlers(WheelHandler)) taken = handler.$wheel(notches, x, y, item) || taken;
			if (taken) break;
		}
		if (taken) return;
		// A MouseArea that does not accept the event hands it to what is below it, a sibling underneath as well (Qt).
		const passed = [];
		let target = this.root.$itemAt(x, y, true);
		while (target instanceof MouseArea) {
			if (target.$mouseWheel(notches, x, y, horizontalNotches)) {
				target = null;
				break;
			}
			target.$wheelPassed = true;
			passed.push(target);
			target = this.root.$itemAt(x, y, true);
		}
		for (let item = target; item !== null; item = item.$parent) {
			if (item.$mouseWheel(notches, x, y, horizontalNotches)) break;
		}
		for (const area of passed) area.$wheelPassed = false;
	}

	// Key events go to the item with the active focus; true if a handler accepted the event.
	keyDown(event, native = false) {
		if (event.key === 'Tab') this.showKeyboardFocus(true);
		return this.engine.dispatchKey(event, true, native);
	}

	// Tab and Shift+Tab show the keyboard focus, a press of the mouse or a touch hides it
	showKeyboardFocus(shown) {
		if (this.engine !== null && this.engine !== undefined) this.engine.globals.KeyboardFocus.isShown = shown;
	}

	keyUp(event, native = false) {
		return this.engine.dispatchKey(event, false, native);
	}

	setHovered(target) {
		if (target === this.hovered) return;
		const previous = this.hovered;
		this.hovered = target;
		if (previous !== null) previous.$hoverChanged(false);
		if (target !== null) target.$hoverChanged(true);
	}
}
