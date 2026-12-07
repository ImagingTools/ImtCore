// The names that are bound once instead of looked up through `with` at each use (Engine.bindNames): `Math`, `undefined`, the alias of a
// JavaScript file in a function of a QML file, the globals that a JavaScript module reads. What a script sees must be the same as with
// `with`: also when a model role or an id of the same name comes first in the chain, and in a module that cannot run without `with`.
// `node test/bind-names.mjs`
import { Engine } from '../src/engine.js';
import { flushLazyViews } from '../src/items.js';
import { Project } from '../src/project.js';
import { Renderer } from '../src/renderer.js';
import { Scene } from '../src/scene.js';
import { Viewer } from '../src/viewer.js';

const FILES = {
	'main.qml': `
import QtQuick
import "Lib.js" as Lib
import "Strict.js" as Strict
import "Clash.js" as Clash

Item {
	id: root
	width: 200
	height: 400

	property var missing
	property int counted: 0
	property alias list: list

	function measure(values) {
		var total = 0
		for (var i = 0; i < values.length; i++) {
			if (values[i] === undefined) total += 100
			else total += Math.abs(values[i])
		}
		return String(total) + ":" + Lib.twice(total)
	}

	function count() {
		Lib.counter = Lib.counter + 1
		return Lib.bump()
	}

	function untouched() {
		return missing === undefined && typeof NotDefinedAnywhere === "undefined"
	}

	function strictness() { return Strict.leak() }
	function clash() { return Clash.read() }

	ListModel { id: model }

	ListView {
		id: list
		width: 200
		height: 400
		model: model
		delegate: Item {
			width: 200
			height: 20
			property string shown: Date
			function role() { return String(Date) + "/" + typeof Math.max }
		}
	}

	Component.onCompleted: model.append({ Date: "role" })
}
`,
	'Lib.js': `.pragma library
var counter = 0
function twice(v) { return Math.round(v * 2) + (Qt.point ? "" : "?") }
function bump() { counter += 10; return counter }
`,
	'Strict.js': `"use strict"
var hidden = 1
function leak() { leakedFromStrictJs = hidden; return typeof leakedFromStrictJs }
`,
	'Clash.js': `var Text = "own"
function read() { return typeof Text }
`,
};

class MemoryFS {
	async readText(path) {
		return path in FILES ? FILES[path] : null;
	}

	async readBytes() {
		return null;
	}
}

let failures = 0;
function check(name, actual, expected) {
	const same = JSON.stringify(actual) === JSON.stringify(expected);
	if (!same) failures++;
	console.log(`${same ? '[+]' : '[-]'} ${name}${same ? '' : `: got ${JSON.stringify(actual)}, expected ${JSON.stringify(expected)}`}`);
}

async function run(bind) {
	const engine = new Engine();
	engine.lenient = true;
	engine.bindNames = bind;
	const scene = new Scene(new Renderer(null), engine);
	const viewer = new Viewer(scene, engine, () => {});
	scene.resize(200, 400, 1);
	const project = new Project(new MemoryFS());
	await project.load('main.qml');
	viewer.load(project);
	for (let i = 0; i < 5; i++) {
		scene.drawFrame(0.016 * (i + 1));
		flushLazyViews();
	}
	const root = viewer.content.$children[0];
	const delegate = root.list.itemAtIndex(0);
	const result = {
		measure: root.measure([1, -2, undefined, 3.5]),
		count: [root.count(), root.count()],
		untouched: root.untouched(),
		strict: root.strictness(),
		clash: root.clash(),
		role: delegate === null ? null : [delegate.shown, delegate.role()],
		errors: engine.errors,
	};
	delete globalThis.leakedFromStrictJs;
	return result;
}

const plain = await run(false);
const bound = await run(true);
check('Math, undefined and an alias in a function', bound.measure, '106.5:213');
check('a variable of a module written from QML and by the module', bound.count, [11, 22]);
check('undefined and typeof of an unknown name', bound.untouched, true);
check('"use strict" at the top of a module stays a statement', bound.strict, 'number');
check('a role of a delegate wins over the global of the same name', bound.role, ['role', 'role/function']);
check('a module that declares a global name sees what it saw with `with`', bound.clash, plain.clash);
check('the same as without binding', bound, plain);
check('no errors', bound.errors, []);

if (failures > 0) {
	console.log(`${failures} check(s) failed`);
	process.exit(1);
}
