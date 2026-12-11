// Fonts and the glyph atlas. Text is measured with the 2D canvas context of the browser and its
// glyphs are rasterized into atlas pages (canvases) that the renderer uploads as textures.
//
// Without a font family the 8x8 look of SDL's debug font is emulated: every character occupies
// a square cell of `pixelSize` and is drawn with the generic monospace font of the browser. A family
// that is not installed is drawn with the sans-serif font of the browser.

const PAGE_SIZE = 1024;
const MAX_PAGES = 4;
const GLYPH_PAD = 1;
export const MAX_RASTER_PX = 256;
// Horizontal subpixel positions of a glyph: the pen lands on a device pixel plus 0, 1/4, 2/4 or 3/4 of one, and each of these has its own
// raster, so the glyphs of a text keep the spacing of their fractional advances instead of each being rounded to a whole pixel.
export const GLYPH_PHASES = 4;

// The raster size of a font size in device pixels: a quarter of a pixel, so that a zoom that goes in small steps shares the rasters.
export function rasterPixels(devicePx) {
	return Math.min(MAX_RASTER_PX, Math.max(1, Math.round(devicePx * 4) / 4));
}
const GENERIC_FAMILIES = new Set(['serif', 'sans-serif', 'monospace', 'cursive', 'fantasy', 'system-ui', 'ui-monospace']);
// The family of text whose families are not installed (Segoe UI on macOS or Linux)
const FALLBACK_FAMILY = 'sans-serif';

function makeCanvas(width, height) {
	if (typeof OffscreenCanvas !== 'undefined') {
		return new OffscreenCanvas(width, height);
	}
	if (typeof document !== 'undefined') {
		const canvas = document.createElement('canvas');
		canvas.width = width;
		canvas.height = height;
		return canvas;
	}
	return null;
}

function splitFamilies(list) {
	return list
		.split(',')
		.map((name) => name.trim().replace(/^["']+|["']+$/g, '').trim())
		.filter((name) => name.length > 0);
}

// Offset of the first font in a TrueType/OpenType file (or the first face of a 'ttcf' collection).
function fontTableBase(view) {
	return view.getUint32(0) === 0x74746366 ? view.getUint32(12) : 0;
}

function findTable(view, base, tag) {
	const tableCount = view.getUint16(base + 4);
	for (let t = 0; t < tableCount; t++) {
		const record = base + 12 + 16 * t;
		if (view.getUint32(record) === tag) return view.getUint32(record + 8);
	}
	return 0;
}

// The family name stored in the 'name' table of a TrueType/OpenType file.
export function parseFontFamily(buffer) {
	try {
		const view = new DataView(buffer);
		const base = fontTableBase(view);
		const nameOffset = findTable(view, base, 0x6e616d65);
		if (nameOffset === 0) return null;

		const count = view.getUint16(nameOffset + 2);
		const stringsOffset = nameOffset + view.getUint16(nameOffset + 4);
		let best = null;
		let bestScore = -1;
		for (let k = 0; k < count; k++) {
			const record = nameOffset + 6 + 12 * k;
			const platform = view.getUint16(record);
			const nameId = view.getUint16(record + 6);
			if (nameId !== 1 && nameId !== 16) continue;
			const length = view.getUint16(record + 8);
			const offset = stringsOffset + view.getUint16(record + 10);
			let text = '';
			if (platform === 1) {
				for (let i = 0; i < length; i++) text += String.fromCharCode(view.getUint8(offset + i));
			} else {
				for (let i = 0; i + 1 < length; i += 2) text += String.fromCharCode(view.getUint16(offset + i));
			}
			const score = (nameId === 1 ? 2 : 0) + (platform === 3 ? 1 : 0);
			if (text.length > 0 && score > bestScore) {
				best = text;
				bestScore = score;
			}
		}
		return best;
	} catch {
		return null;
	}
}

// OS/2.usWeightClass (100–900). FontFace defaults to 400; without this, Bold.ttf registered as
// family "Ubuntu" steals the regular face and every label looks heavy.
export function parseFontWeight(buffer) {
	try {
		const view = new DataView(buffer);
		const os2 = findTable(view, fontTableBase(view), 0x4f532f32);
		if (os2 === 0) return 400;
		const weight = view.getUint16(os2 + 4);
		return weight >= 100 && weight <= 900 ? weight : 400;
	} catch {
		return 400;
	}
}

// Texture pages the glyphs are packed into (shelf packing).
export class GlyphAtlas {
	// onReset: called after the pages are emptied (the font manager drops the glyph entries of every font).
	constructor(onReset = null) {
		this.pages = [];
		// The pages a reset took out of `pages`; newPage() takes them again, so there are never more than MAX_PAGES canvases
		// (and textures), whatever still refers to an old page.
		this.spare = [];
		this.generation = 0;
		// Functions that are called before the pages are emptied: a renderer that has queued draws of these pages submits them.
		this.beforeReset = new Set();
		this.onReset = onReset;
		this.newPage();
	}

	newPage() {
		const spare = this.spare.pop();
		if (spare !== undefined) {
			this.clearPage(spare);
			this.pages.push(spare);
			return spare;
		}
		const canvas = makeCanvas(PAGE_SIZE, PAGE_SIZE);
		const context = canvas ? canvas.getContext('2d') : null;
		// `coverage`: renderer applies luminance-aware stem gamma (dark text thins, light text keeps fringes).
		const page = {
			canvas,
			context,
			texture: null,
			dirty: true,
			coverage: true,
			cursorX: 0,
			cursorY: 4,
			rowHeight: 0,
			size: PAGE_SIZE,
		};
		this.clearPage(page);
		this.pages.push(page);
		return page;
	}

	clearPage(page) {
		page.cursorX = 0;
		page.cursorY = 4;
		page.rowHeight = 0;
		page.dirty = true;
		const c = page.context;
		if (c) {
			c.clearRect(0, 0, page.size, page.size);
			c.fillStyle = '#fff';
			c.fillRect(0, 0, 4, 4); // an opaque white block for untextured geometry
			c.textBaseline = 'alphabetic';
			c.textAlign = 'left';
		}
	}

	// Reserves a w x h rectangle; returns null if it does not fit on a single page, or { page, x, y }.
	// When all pages are full the atlas is emptied (see `generation`).
	alloc(w, h) {
		if (w > PAGE_SIZE || h > PAGE_SIZE - 4) return null;
		for (let attempt = 0; attempt < 2; attempt++) {
			const page = this.pages[this.pages.length - 1];
			if (page.cursorX + w > page.size) {
				page.cursorY += page.rowHeight;
				page.cursorX = 0;
				page.rowHeight = 0;
			}
			if (page.cursorY + h <= page.size) {
				const slot = { page, x: page.cursorX, y: page.cursorY };
				page.cursorX += w;
				page.rowHeight = Math.max(page.rowHeight, h);
				page.dirty = true;
				return slot;
			}
			if (this.pages.length < MAX_PAGES) {
				this.newPage();
			} else {
				this.reset();
			}
		}
		return null;
	}

	// Empties every page; all glyph entries become invalid (see `generation`).
	reset() {
		for (const submit of this.beforeReset) submit();
		this.generation++;
		// the first page is emptied now, the others when newPage() takes them again
		this.clearPage(this.pages[0]);
		for (let i = this.pages.length - 1; i > 0; i--) this.spare.push(this.pages[i]);
		this.pages.length = 1;
		if (this.onReset !== null) this.onReset();
	}
}

class FontStyle {
	constructor(manager, family, bold, italic) {
		this.manager = manager;
		this.family = family;
		this.bold = bold;
		this.italic = italic;
		this.advances = new Map();
		this.metrics = null;
	}

	css(px) {
		const family = /[\s,]/.test(this.family) && !GENERIC_FAMILIES.has(this.family) ? `"${this.family}"` : this.family;
		return `${this.italic ? 'italic ' : ''}${this.bold ? 'bold ' : ''}${px}px ${family}`;
	}

	// Advance width of a character at a font size of 100 pixels.
	advance100(ch) {
		let value = this.advances.get(ch);
		if (value === undefined) {
			const context = this.manager.measureContext();
			if (context === null) {
				value = 55;
			} else {
				context.font = this.css(100);
				value = context.measureText(ch).width;
			}
			this.advances.set(ch, value);
		}
		return value;
	}

	// Ascent, descent at a font size of 100 pixels.
	metrics100() {
		if (this.metrics === null) {
			const context = this.manager.measureContext();
			let ascent = 90;
			let descent = 25;
			if (context !== null) {
				context.font = this.css(100);
				const m = context.measureText('Hg');
				ascent = m.fontBoundingBoxAscent ?? m.actualBoundingBoxAscent ?? ascent;
				descent = m.fontBoundingBoxDescent ?? m.actualBoundingBoxDescent ?? descent;
			}
			this.metrics = { ascent, descent };
		}
		return this.metrics;
	}
}

// A font at a size: metrics and the glyphs of the atlas.
export class FontInfo {
	constructor(manager, style, size) {
		this.manager = manager;
		this.style = style; // null: the built-in look
		this.size = size;
		this.glyphs = new Map();
		// rasters of other device sizes and subpixel phases: `${ch}|${px}|${phase}` -> entry (see FontManager.rasterize)
		this.variants = new Map();
		this.generation = manager.atlas ? manager.atlas.generation : 0;

		if (style === null) {
			this.ascent = 0;
			this.lineHeight = size;
			// Qt's built-in box font (used when no fonts are installed): the line spacing, measured for every size from 8 to 60, is 8/7 of the
			// pixel size rounded up.
			this.lineSpacing = Math.ceil((size * 8) / 7);
			this.underlineY = size - Math.max(1, size * 0.08);
			this.strikeY = size * 0.5;
			this.lineWidth = Math.max(1, size * 0.08);
		} else {
			const m = style.metrics100();
			this.ascent = (m.ascent * size) / 100;
			this.lineHeight = Math.round(((m.ascent + m.descent) * size) / 100);
			this.lineSpacing = this.lineHeight;
			this.underlineY = this.ascent + Math.max(1, size * 0.1);
			this.strikeY = this.ascent - size * 0.3;
			this.lineWidth = Math.max(1, size * 0.07);
		}
	}

	advance(ch) {
		return this.style === null ? this.size : (this.style.advance100(ch) * this.size) / 100;
	}

	syncAtlas() {
		if (this.generation !== (this.manager.atlas ? this.manager.atlas.generation : 0)) {
			this.glyphs.clear();
			this.variants.clear();
			this.generation = this.manager.atlas.generation;
		}
	}

	// The atlas entry of a character, or null if there is nothing to draw.
	glyph(ch) {
		this.syncAtlas();
		let glyph = this.glyphs.get(ch);
		if (glyph === undefined) {
			glyph = this.manager.rasterize(this, ch);
			this.glyphs.set(ch, glyph);
		}
		return glyph;
	}

	// The entry of a character rasterized at `px` device pixels (see rasterPixels) with the pen `phase` / GLYPH_PHASES of a device
	// pixel right of a whole pixel; null if there is nothing to draw. The renderer maps it 1:1 onto the device pixels.
	variant(ch, px, phase) {
		this.syncAtlas();
		const key = `${ch}|${px}|${phase}`;
		let glyph = this.variants.get(key);
		if (glyph === undefined) {
			glyph = this.manager.rasterize(this, ch, px, phase);
			this.variants.set(key, glyph);
		}
		return glyph;
	}
}

export class FontManager {
	constructor() {
		this.dpr = 1;
		this.atlas = null;
		this.version = 0; // incremented when fonts get registered
		this.registered = new Set();
		this.styles = new Map();
		this.infos = new Map();
		this.resolved = new Map();
		this.measure = undefined;
		this.warned = new Set();
		this.onWarning = null;
		// () => string: the family of text that names none (the main font of the style); '' selects the built-in look.
		this.defaultFamily = () => '';
	}

	setDevicePixelRatio(dpr) {
		if (dpr !== this.dpr) {
			this.dpr = dpr;
			// the reset first: the fonts that are dropped from `infos` also drop their glyphs, if something still holds them
			if (this.atlas) this.atlas.reset();
			this.infos.clear();
		}
	}

	measureContext() {
		if (this.measure === undefined) {
			const canvas = makeCanvas(4, 4);
			this.measure = canvas ? canvas.getContext('2d') : null;
		}
		return this.measure;
	}

	ensureAtlas() {
		if (this.atlas === null && this.measureContext() !== null) {
			// The glyphs of an emptied atlas are no use: every cached font drops them now, not only when it is used again
			// (a zoom makes a font for each size it passes, most of them are not used again).
			this.atlas = new GlyphAtlas(() => {
				const generation = this.atlas.generation;
				for (const info of this.infos.values()) {
					info.glyphs.clear();
					info.variants.clear();
					info.generation = generation;
				}
			});
		}
		return this.atlas;
	}

	// Registers font data (a TrueType/OpenType file). Returns the family name or '' on failure.
	async registerFont(buffer, fallbackName) {
		const family = parseFontFamily(buffer) || fallbackName;
		if (!family) return '';
		const weight = parseFontWeight(buffer);
		if (typeof FontFace !== 'undefined' && typeof document !== 'undefined') {
			try {
				const face = new FontFace(family, buffer, { weight: String(weight) });
				await face.load();
				document.fonts.add(face);
			} catch {
				return '';
			}
		}
		this.registered.add(family.toLowerCase());
		this.version++;
		this.resolved.clear();
		this.infos.clear();
		return family;
	}

	isAvailable(name) {
		const lower = name.toLowerCase();
		if (GENERIC_FAMILIES.has(lower) || this.registered.has(lower)) return true;
		const context = this.measureContext();
		if (context === null) return true;
		// A family is installed if the text is measured differently than with two unrelated fallbacks.
		const sample = 'mmmmmmmmmmlli WwQ@';
		const widths = [];
		for (const fallback of ['monospace', 'serif']) {
			context.font = `72px "${name}", ${fallback}`;
			widths.push(context.measureText(sample).width);
			context.font = `72px ${fallback}`;
			widths.push(context.measureText(sample).width);
		}
		return widths[0] !== widths[1] || widths[2] !== widths[3];
	}

	// The first available family of a comma-separated list. When none is installed, the sans-serif font of the browser: Qt
	// takes a font of the system for a family that is missing (the built-in look of Qt is only for a system without fonts).
	resolveFamily(list) {
		if (this.resolved.has(list)) return this.resolved.get(list);
		let result = null;
		for (const name of splitFamilies(list)) {
			if (this.isAvailable(name)) {
				result = name;
				break;
			}
		}
		if (result === null) {
			result = FALLBACK_FAMILY;
			if (!this.warned.has(list)) {
				this.warned.add(list);
				if (this.onWarning) this.onWarning(`Font family '${list}' not found, using ${FALLBACK_FAMILY}`);
			}
		}
		this.resolved.set(list, result);
		return result;
	}

	get(family, pixelSize, bold, italic) {
		const size = pixelSize > 0 ? pixelSize : 16;
		const resolved = family ? this.resolveFamily(family) : null;
		const key = `${resolved ?? ''}|${size}|${bold ? 1 : 0}${italic ? 1 : 0}`;
		let info = this.infos.get(key);
		if (info === undefined) {
			let style = null;
			if (resolved !== null) {
				const styleKey = `${resolved}|${bold ? 1 : 0}${italic ? 1 : 0}`;
				style = this.styles.get(styleKey);
				if (style === undefined) {
					style = new FontStyle(this, resolved, bold, italic);
					this.styles.set(styleKey, style);
				}
			}
			info = new FontInfo(this, style, size);
			this.infos.set(key, info);
		}
		return info;
	}

	// Draws a character into the atlas. Entry fields (in CSS pixels relative to the pen position on
	// the baseline): x0, y0, w, h; texture coordinates u0, v0, u1, v1; page. A font with a family also gives the raster in device
	// pixels: its size `px`, `phase`, the pen in the box (ox, oy: whole pixels) and the box (bw, bh).
	// `px`: the raster size in device pixels (default: the size of the font at the pixel ratio); `phase`: the subpixel position
	// of the pen, in GLYPH_PHASES of a pixel.
	rasterize(info, ch, px = undefined, phase = 0) {
		if (ch === ' ' || ch === '\t' || ch === '\u00a0') return null;
		const atlas = this.ensureAtlas();
		if (atlas === null) return null;

		if (px === undefined) {
			px = info.style === null ? Math.min(MAX_RASTER_PX, Math.max(1, Math.round(info.size * this.dpr))) : rasterPixels(info.size * this.dpr);
		}
		const scale = px / info.size;
		const shift = phase / GLYPH_PHASES;
		let boxW;
		let boxH;
		let originX;
		let originY;
		let draw;

		if (info.style === null) {
			// A square cell: the character is scaled to fit it horizontally.
			const fontPx = Math.max(1, Math.round(px * 0.9));
			const measure = this.measureContext();
			measure.font = `${fontPx}px monospace`;
			const mWidth = measure.measureText('M').width || fontPx * 0.6;
			const sx = (px * 0.875) / mWidth;
			boxW = px + 2 * GLYPH_PAD;
			boxH = px + 2 * GLYPH_PAD;
			originX = GLYPH_PAD;
			originY = GLYPH_PAD;
			draw = (c, x, y) => {
				c.save();
				c.font = `${fontPx}px monospace`;
				c.translate(x + GLYPH_PAD + px * 0.0625, y + GLYPH_PAD + Math.round(px * 0.8));
				c.scale(sx, 1);
				c.fillText(ch, 0, 0);
				c.restore();
			};
		} else {
			const measure = this.measureContext();
			const css = info.style.css(px);
			measure.font = css;
			const m = measure.measureText(ch);
			const left = Math.ceil(m.actualBoundingBoxLeft || 0);
			const right = Math.ceil(m.actualBoundingBoxRight || m.width);
			const up = Math.ceil(m.actualBoundingBoxAscent || 0);
			const down = Math.ceil(m.actualBoundingBoxDescent || 0);
			// a shifted pen moves the ink up to a pixel to the right
			boxW = left + right + 2 * GLYPH_PAD + (shift > 0 ? 1 : 0);
			boxH = up + down + 2 * GLYPH_PAD;
			if (right + left <= 0 || up + down <= 0) return null; // blank
			originX = GLYPH_PAD + left;
			originY = GLYPH_PAD + up;
			draw = (c, x, y) => {
				c.font = css;
				c.fillText(ch, x + originX + shift, y + originY);
			};
		}

		const slot = atlas.alloc(boxW, boxH);
		if (slot === null) return null;
		// Black, not white: the renderer only takes the coverage (alpha), and the browser rasterizes light text heavier than dark text
		// (Chrome on macOS: the glyphs of white text are emboldened as light-on-dark text), so white glyphs made every label look bold.
		slot.page.context.fillStyle = '#000';
		draw(slot.page.context, slot.x, slot.y);

		const size = slot.page.size;
		let y0;
		if (info.style === null) {
			y0 = -GLYPH_PAD / scale;
		} else {
			y0 = -originY / scale;
		}
		const entry = {
			page: slot.page,
			x0: -(originX + shift) / scale,
			y0,
			w: boxW / scale,
			h: boxH / scale,
			u0: slot.x / size,
			v0: slot.y / size,
			u1: (slot.x + boxW) / size,
			v1: (slot.y + boxH) / size,
		};
		if (info.style !== null) {
			entry.px = px;
			entry.phase = phase;
			entry.ox = originX;
			entry.oy = originY;
			entry.bw = boxW;
			entry.bh = boxH;
			entry.ch = ch;
			entry.info = info;
		}
		return entry;
	}
}

export const fonts = new FontManager();
