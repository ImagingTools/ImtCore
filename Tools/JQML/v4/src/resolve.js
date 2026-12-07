// Names of a binding expression without `with`.
//
// The engine runs a script inside `with (globals) { with (...ids, root, context of the outer levels) { with (item) { with (ids) { ... } } } }`
// (Engine.compile), so a name is looked up in the objects one after the other at every use, which is slow and keeps V8 from optimizing
// the function. For an expression this module writes the same lookup out: `x` becomes `("x" in a ? a.x : "x" in b ? b.x : ... : x)`
// over the objects in the order that the `with` chain has, a call `f(...)` keeps the object it was found on as `this`, and the name
// that is nowhere is the bare name at last (the page's own global, or a ReferenceError, as with `with`).
//
// Only what is understood for certain is rewritten: an expression that has an assignment, a function, a declaration, a template with
// `${}`, `typeof name`, `delete name` and the like is left to `with` (resolveExpression gives null).

import { escapeSourceBreaks, tokenize } from './lexer.js';

// Tokens that make the analysis give up.
const GIVE_UP = new Set(['=>', 'function', 'class', 'var', 'let', 'const', 'async', 'await', 'yield', 'super', 'import', 'export', 'with', 'eval', 'arguments', 'delete', 'void', 'typeof']);
const ASSIGNMENT = new Set(['=', '+=', '-=', '*=', '/=', '%=', '**=', '<<=', '>>=', '>>>=', '&=', '|=', '^=', '&&=', '||=', '??=', '++', '--']);
// Names that are not looked up: they are values, or operators of the language.
const LITERALS = new Set(['true', 'false', 'null', 'undefined', 'NaN', 'Infinity', 'this', 'instanceof', 'in', 'new', 'if', 'else', 'return']);

// The objects that a name is looked up in, innermost first, as the names of the arguments of the factory (Engine.compile):
// ids and the item of the level 0, then the root, the context of the level 0, then ids, root and context of each outer level.
export function lookupOrder(depth, contexts) {
	const order = [];
	if (depth === 0) {
		order.push('__self');
		return order;
	}
	order.push('__i0', '__self', '__r0');
	if (contexts[0] === '1') order.push('__c0');
	for (let l = 1; l < depth; l++) {
		order.push(`__i${l}`, `__r${l}`);
		if (contexts[l] === '1') order.push(`__c${l}`);
	}
	return order;
}

const parsed = new Map();

// The tokens of the expression that matter, or null when the expression is not understood.
function analyze(code) {
	const hit = parsed.get(code);
	if (hit !== undefined) return hit;
	let result = null;
	try {
		result = analyzeTokens(escapeSourceBreaks(code));
	} catch {
		result = null;
	}
	parsed.set(code, result);
	return result;
}

function analyzeTokens(source) {
	const tokens = tokenize(source);
	const sites = []; // { s, e, name, kind }: kind 'read', 'call' or 'shorthand'
	const braces = []; // true for the `{` of an object literal, false for a `(`/`[`: the objects whose keys are not names
	for (let i = 0; i < tokens.length; i++) {
		const token = tokens[i];
		if (token.t === 'eof') break;
		if (token.t === 'tpl') {
			if (token.v.includes('${')) return null;
			continue;
		}
		if (token.t === 'p') {
			if (ASSIGNMENT.has(token.v) || GIVE_UP.has(token.v)) return null;
			if (token.v === '{') braces.push(true);
			else if (token.v === '(' || token.v === '[') braces.push(false);
			else if (token.v === '}' || token.v === ')' || token.v === ']') braces.pop();
			continue;
		}
		if (token.t !== 'id') continue;
		if (/^[0-9]/.test(token.v)) continue;
		if (GIVE_UP.has(token.v)) return null;
		if (LITERALS.has(token.v)) continue;
		const prev = i > 0 ? tokens[i - 1] : null;
		const next = tokens[i + 1];
		// a property name after a dot
		if (prev !== null && prev.t === 'p' && (prev.v === '.' || prev.v === '?.')) continue;
		const inObject = braces.length > 0 && braces[braces.length - 1];
		if (inObject && prev !== null && prev.t === 'p' && (prev.v === '{' || prev.v === ',')) {
			// `{ key: value }`, `{ key }`, `{ key() {} }`
			if (next.t === 'p' && next.v === ':') continue;
			if (next.t === 'p' && (next.v === ',' || next.v === '}')) {
				sites.push({ s: token.s, e: token.e, name: token.v, kind: 'shorthand' });
				continue;
			}
			return null;
		}
		if (next.t === 'tpl') return null;
		// `name?.(...)` calls what was found without its object: left to with; `name?.property` is a read
		if (next.t === 'p' && next.v === '?.' && tokens[i + 2].t === 'p' && tokens[i + 2].v === '(') return null;
		if (next.t === 'p' && next.v === '(') sites.push({ s: token.s, e: token.e, name: token.v, kind: 'call' });
		else sites.push({ s: token.s, e: token.e, name: token.v, kind: 'read' });
	}
	if (braces.length !== 0) return null;
	return { source, sites };
}

// The text of the lookup of `name` over `order`: the object it is found on, or the value.
function lookup(name, order, holder) {
	const key = JSON.stringify(name);
	let out = '';
	for (const object of order) out += `${key} in ${object} ? ${holder ? object : `${object}.${name}`} : `;
	out += `${key} in __g ? ${holder ? '__g' : `__g.${name}`} : `;
	// nowhere in the scopes: the page's own name (a ReferenceError if it has none); a call on it is made on the global object
	out += holder ? `(${name}, globalThis)` : name;
	return `(${out})`;
}

// The source of the factory body for `kind: 'expr'` code in a scope of `depth` levels with `contexts` (a string of 0 and 1 per level),
// or null when the expression is left to `with`. The factory takes the same arguments as the `with` one (Engine.compile).
// `bound`: the names that the factory has as constants already (Engine.compile), written as they are.
export function resolveExpression(code, params, depth, contexts, bound = null) {
	const analysis = analyze(code);
	if (analysis === null) return null;
	const order = lookupOrder(depth, contexts);
	let out = '';
	let at = 0;
	for (const site of analysis.sites) {
		out += analysis.source.slice(at, site.s);
		if (bound !== null && bound.includes(site.name)) out += site.name;
		else if (site.kind === 'call') out += `(__h = ${lookup(site.name, order, true)}).${site.name}`;
		else if (site.kind === 'shorthand') out += `${site.name}: ${lookup(site.name, order, false)}`;
		else out += lookup(site.name, order, false);
		at = site.e;
	}
	out += analysis.source.slice(at);
	return `return function (${params}) {\nvar __h;\nreturn (${out}\n);\n};`;
}

// ----- names bound once (Engine.compile, Engine.moduleFor) -----
//
// Inside `with` even `undefined`, `Math` or the alias of a script (`EJ`) is looked up in every object of the chain at every use, which
// costs most of the time of a function that draws text glyph by glyph. A name that cannot be a property of an item nor an id (QML
// names of both start with a lowercase letter) and that names a constant (a value of the globals, a script imported under an alias,
// a built-in of JavaScript) is put into a `const` inside the innermost `with`: V8 then resolves it statically. The engine checks at
// each instantiation that the chain gives these very values, and falls back to the plain `with` form when it does not.

// The built-ins of JavaScript that may be bound when the globals of the engine do not have them.
export const STATIC_GLOBALS = new Set(['undefined', 'NaN', 'Infinity', 'Math', 'JSON', 'Object', 'Array', 'String', 'Number', 'Boolean', 'Date', 'RegExp', 'Error', 'TypeError', 'RangeError', 'SyntaxError', 'ReferenceError', 'Symbol', 'Map', 'Set', 'WeakMap', 'WeakSet', 'Promise', 'Reflect', 'BigInt', 'Intl', 'ArrayBuffer', 'DataView', 'Uint8Array', 'Uint8ClampedArray', 'Int8Array', 'Uint16Array', 'Int16Array', 'Uint32Array', 'Int32Array', 'Float32Array', 'Float64Array', 'parseInt', 'parseFloat', 'isNaN', 'isFinite', 'encodeURIComponent', 'decodeURIComponent', 'encodeURI', 'decodeURI', 'TextDecoder', 'TextEncoder']);
const LOWER_STATIC = new Set([...STATIC_GLOBALS].filter((name) => !/^[A-Z]/.test(name)));
const TEMPLATE_WRITE_RE = /([A-Za-z_$][\w$]*)\s*(?:[-+*/%&|^]|\*\*|<<|>>>?|&&|\|\||\?\?)?=(?!=)|(?:\+\+|--)\s*([A-Za-z_$][\w$]*)|([A-Za-z_$][\w$]*)\s*(?:\+\+|--)/g;
const DECLARING = new Set(['var', 'let', 'const', 'function', 'class']);
const KEYWORDS = new Set(['break', 'case', 'catch', 'continue', 'debugger', 'default', 'do', 'else', 'finally', 'for', 'if', 'in', 'instanceof', 'new', 'return', 'switch', 'this', 'throw', 'try', 'while', 'with', 'true', 'false', 'null', 'typeof', 'void', 'delete', 'of', 'get', 'set', 'static', 'async', 'await', 'yield', 'super', 'import', 'export', 'extends', 'arguments', 'eval']);

// The names that a script reads without a `.` before them, and the ones it assigns or declares, from its tokens (templates included).
function nameUses(tokens, reads, writes) {
	// For each open `[`: whether it begins an array (literal or pattern) rather than an index (`list[i]`)
	const brackets = [];
	for (let k = 0; k < tokens.length; k++) {
		const token = tokens[k];
		if (token.t === 'tpl') {
			// One token: the names its `${}` reads stay with `with`; any that it may assign is not bound.
			if (token.v.includes('${')) for (const match of token.v.matchAll(TEMPLATE_WRITE_RE)) writes.add(match[1] || match[2] || match[3]);
			continue;
		}
		if (token.t === 'p') {
			if (token.v === '[') {
				const before = tokens[k - 1];
				const index = before !== undefined && ((before.t === 'id' && !KEYWORDS.has(before.v)) || before.t === 'num' || before.t === 'str' || before.t === 'tpl' || (before.t === 'p' && (before.v === ')' || before.v === ']' || before.v === '?.')));
				brackets.push(!index);
			} else if (token.v === ']' || token.v === '}') {
				// `[a, B] = list`, `({ B } = object)`: what the pattern assigns is not worked out, so nothing is bound
				const array = token.v === ']' ? brackets.pop() !== false : true;
				const after = tokens[k + 1];
				if (array && after !== undefined && after.t === 'p' && after.v === '=') return false;
			}
			continue;
		}
		if (token.t !== 'id' || KEYWORDS.has(token.v)) continue;
		const before = tokens[k - 1];
		if (before !== undefined && before.t === 'p' && (before.v === '.' || before.v === '?.')) continue;
		const after = tokens[k + 1];
		if ((after !== undefined && after.t === 'p' && ASSIGNMENT.has(after.v)) || (after !== undefined && after.t === 'id' && (after.v === 'in' || after.v === 'of')) || (before !== undefined && before.t === 'p' && (before.v === '++' || before.v === '--')) || (before !== undefined && before.t === 'id' && DECLARING.has(before.v))) {
			writes.add(token.v);
		} else {
			reads.add(token.v);
		}
	}
	return true;
}

const candidates = new Map();

// The names of `code` (a script of a QML file) that may be bound once: they start with an uppercase letter or are built-ins, and the
// script neither assigns nor declares them. Null when the script cannot be read or has none.
export function staticCandidates(code) {
	if (candidates.has(code)) return candidates.get(code);
	let result = null;
	try {
		const reads = new Set();
		const writes = new Set();
		const understood = nameUses(tokenize(escapeSourceBreaks(code)), reads, writes);
		const names = !understood ? [] : [...reads].filter((name) => !writes.has(name) && (/^[A-Z]/.test(name) || LOWER_STATIC.has(name)));
		if (names.length > 0) result = names;
	} catch {
		result = null;
	}
	candidates.set(code, result);
	return result;
}

// The names that a JavaScript module reads and assigns, from its tokens (see Engine.moduleFor); null when it assigns through a pattern.
export function moduleNameUses(tokens) {
	const reads = new Set();
	const writes = new Set();
	if (!nameUses(tokens, reads, writes)) return null;
	return { reads, writes };
}
