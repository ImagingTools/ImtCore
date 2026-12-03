// How long tables of 20 columns take: ListView with the kinds of model (ListModel, TreeItemModel, JS array) and of delegate (20 Texts,
// a Repeater of cells, a Loader in every cell), with and without reuseItems, and the Table of imtcontrols. Every operation is timed to
// the last frame it asks for, and the cells in the view are compared with the model after it, so no time is that of work left undone.
// Without a browser: bindings, creation and layout are measured, not the drawing of WebGL nor the fonts.
//
// Every variant runs in a process of its own, so that what the engine compiled and the garbage left by one do not change the times of the
// next. Its first round warms it up and is not counted.
//
//   node test/bench-table.mjs [--rounds 3] [--rows 500] [--filter text]
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { readFile } from 'node:fs/promises';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Engine } from '../src/engine.js';
import { flushLazyViews } from '../src/items.js';
import { Project } from '../src/project.js';
import { Renderer } from '../src/renderer.js';
import { Scene } from '../src/scene.js';
import { Viewer } from '../src/viewer.js';

const option = (name, fallback) => {
	const at = process.argv.indexOf(`--${name}`);
	return at > 0 ? process.argv[at + 1] : fallback;
};
const ROUNDS = Number(option('rounds', 3));
const ROWS = Number(option('rows', 500));
const FILTER = String(option('filter', ''));

const COLUMNS = 20;
const ROW_HEIGHT = 30;
const CELL_WIDTH = 90;
const WIDTH = COLUMNS * CELL_WIDTH;
const HEIGHT = 600;

const imtCore = resolve(dirname(fileURLToPath(import.meta.url)), '..', '..', '..', '..');
// The controls and their singletons (Style is in the module Acf of imtstylecontrolsqml)
const imtQml = join(imtCore, 'Qml');
const modules = [imtQml, join(imtCore, 'Include', 'imtstylecontrolsqml', 'Qml')];
const range = (n) => Array.from({ length: n }, (_, i) => i);

// ----- the application of a variant -----

const MODELS = {
	ListModel: {
		declare: 'ListModel { id: first }\n\tListModel { id: second }',
		role: (name) => `model.${name}`,
		fill: `function fill(target, tag, count) { for (var i = 0; i < count; i++) target.append(root.row(tag, i)) }
	function prepare(count) { root.fill(first, "a", count); root.fill(second, "b", count) }
	function modelOf(second_) { return second_ ? second : first }
	function updateColumn(value) { for (var i = 0; i < view.model.count; i++) view.model.setProperty(i, "c0", value + i) }
	function updateCell(value) { view.model.setProperty(0, "c0", value) }
	function appendRows(count) { for (var i = 0; i < count; i++) view.model.append(root.row("n", i)) }
	function removeRows(count) { view.model.remove(0, count) }
	function valueAt(row, key) { return view.model.get(row)[key] }`,
	},
	TreeItemModel: {
		declare: 'TreeItemModel { id: first }\n\tTreeItemModel { id: second }',
		role: (name) => `model.${name}`,
		fill: `function fill(target, tag, count) {
		var rows = []
		for (var i = 0; i < count; i++) rows.push(root.row(tag, i))
		target.createFromJson(JSON.stringify(rows))
	}
	function prepare(count) { root.fill(first, "a", count); root.fill(second, "b", count) }
	function modelOf(second_) { return second_ ? second : first }
	function updateColumn(value) { for (var i = 0; i < view.model.getItemsCount(); i++) view.model.setData("c0", value + i, i) }
	function updateCell(value) { view.model.setData("c0", value, 0) }
	function appendRows(count) {
		for (var i = 0; i < count; i++) {
			var index = view.model.insertNewItem()
			var row = root.row("n", i)
			for (var key in row) view.model.setData(key, row[key], index)
		}
	}
	function removeRows(count) { for (var i = 0; i < count; i++) view.model.removeItem(0) }
	function valueAt(row, key) { return view.model.getData(key, row) }`,
	},
	// A JS array tells nothing of a change inside it: the array is given to the view again, as an application does it
	Array: {
		declare: 'property var first: []\n\tproperty var second: []',
		role: (name) => `modelData.${name}`,
		fill: `function make(tag, count) { var rows = []; for (var i = 0; i < count; i++) rows.push(root.row(tag, i)); return rows }
	function prepare(count) { root.first = root.make("a", count); root.second = root.make("b", count) }
	function modelOf(second_) { return second_ ? root.second : root.first }
	function change(edit) { var rows = view.model.slice(); edit(rows); view.model = rows }
	function updateColumn(value) { root.change(function(rows) { for (var i = 0; i < rows.length; i++) rows[i] = Object.assign({}, rows[i], { c0: value + i }) }) }
	function updateCell(value) { root.change(function(rows) { rows[0] = Object.assign({}, rows[0], { c0: value }) }) }
	function appendRows(count) { root.change(function(rows) { for (var i = 0; i < count; i++) rows.push(root.row("n", i)) }) }
	function removeRows(count) { root.change(function(rows) { rows.splice(0, count) }) }
	function valueAt(row, key) { return view.model[row][key] }`,
	},
};

// The text of a cell is the `shown` of an item whose objectName is the key of its column.
const DELEGATES = {
	'20 Texts': (model) => `Item {
			width: ${WIDTH}; height: ${ROW_HEIGHT}
${range(COLUMNS).map((c) => `			Text { objectName: "c${c}"; x: ${c * CELL_WIDTH}; width: ${CELL_WIDTH}; elide: Text.ElideRight; text: ${model.role(`c${c}`)} }`).join('\n')}
		}`,
	'Repeater of cells': (model) => `Item {
			id: rowItem
			width: ${WIDTH}; height: ${ROW_HEIGHT}
			property var values: [${range(COLUMNS).map((c) => model.role(`c${c}`)).join(', ')}]
			Row {
				Repeater {
					model: ${COLUMNS}
					Rectangle {
						width: ${CELL_WIDTH}; height: ${ROW_HEIGHT}; border.width: 1; border.color: "lightgray"
						Text { objectName: "c" + index; anchors.fill: parent; anchors.margins: 2; elide: Text.ElideRight; text: rowItem.values[index] }
					}
				}
			}
		}`,
	'Loader in a cell': (model) => `Item {
			id: rowItem
			width: ${WIDTH}; height: ${ROW_HEIGHT}
			property var values: [${range(COLUMNS).map((c) => model.role(`c${c}`)).join(', ')}]
			Row {
				Repeater {
					model: ${COLUMNS}
					Loader {
						id: cell
						width: ${CELL_WIDTH}; height: ${ROW_HEIGHT}
						property int column: index
						sourceComponent: Component {
							Text { objectName: "c" + cell.column; elide: Text.ElideRight; text: rowItem.values[cell.column] }
						}
					}
				}
			}
		}`,
};

const ROW_FUNCTION = `function row(tag, i) {
		var result = { id: tag + i }
		for (var c = 0; c < ${COLUMNS}; c++) result["c" + c] = tag + " " + i + " " + c
		return result
	}`;

function listApp(modelName, delegateName, reuse) {
	const model = MODELS[modelName];
	return `
import QtQuick
import Acf 1.0

Item {
	id: root
	width: ${WIDTH}
	height: ${HEIGHT}
	property alias view: view

	${model.declare}

	${ROW_FUNCTION}
	${model.fill}
	function show(second_) { view.model = root.modelOf(second_) }

	ListView {
		id: view
		anchors.fill: parent
		clip: true
		reuseItems: ${reuse}
		delegate: ${DELEGATES[delegateName](model)}
	}
}
`;
}

// The Table of imtcontrols takes a TreeItemModel and has its own delegates (reuseItems is on inside it).
function tableApp() {
	const model = MODELS.TreeItemModel;
	return `
import QtQuick
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

Item {
	id: root
	width: ${WIDTH}
	height: ${HEIGHT}
	property alias view: proxy
	property alias table: table

	${model.declare}
	TreeItemModel { id: headers }

	QtObject {
		id: proxy
		property var model: table.elements
		property real contentY: table.elementsList.contentY
		property real contentHeight: table.elementsList.contentHeight
	}

	${ROW_FUNCTION}
	${model.fill.replace(/view\.model/g, 'table.elements')}
	function show(second_) { table.elements = root.modelOf(second_) }
	function scrollTo(y) { table.elementsList.contentY = y }

	Table {
		id: table
		anchors.fill: parent
		itemHeight: ${ROW_HEIGHT}
		headerHeight: ${ROW_HEIGHT}
	}

	Component.onCompleted: {
		var columns = []
		for (var c = 0; c < ${COLUMNS}; c++) columns.push({ id: "c" + c, name: "Column " + c })
		headers.createFromJson(JSON.stringify(columns))
		table.headers = headers
	}
}
`;
}

// ----- running -----

class DirFS {
	constructor(main) {
		this.main = main;
	}

	async readText(path) {
		if (path === 'Main.qml') return this.main;
		try {
			return await readFile(path, 'utf8');
		} catch {
			return null;
		}
	}

	async readBytes(path) {
		try {
			const data = await readFile(path);
			return data.buffer.slice(data.byteOffset, data.byteOffset + data.byteLength);
		} catch {
			return null;
		}
	}
}

async function load(source, withModules) {
	const engine = new Engine();
	engine.lenient = true;
	const scene = new Scene(new Renderer(null), engine);
	const viewer = new Viewer(scene, engine, () => {});
	scene.resize(WIDTH, HEIGHT, 1);
	const project = new Project(new DirFS(source), { importPaths: withModules ? modules : [] });
	await project.load('Main.qml');
	viewer.load(project);
	let time = 0;
	// The frames until nothing asks for another one: the work that an operation left for later is part of it
	const settle = () => {
		for (let i = 0; i < 100; i++) {
			scene.root.$updateRequested = false;
			scene.drawFrame((time += 0.016));
			flushLazyViews();
			if (i >= 1 && !scene.root.$updateRequested) return;
		}
	};
	settle();
	return { engine, root: viewer.content.$children[0], settle };
}

// The texts of the cells inside an item, by the key of their column
function cellsOf(item, found = new Map()) {
	const name = item.objectName;
	if (/^c\d+$/.test(name) && typeof item.text === 'string') found.set(name, item.text);
	for (const child of item.$children) cellsOf(child, found);
	return found;
}

// A row in the middle of the view shows what the model holds, in the first and the last column
function verifyList(root, title) {
	const view = root.view;
	const index = Math.floor((view.contentY + HEIGHT / 2) / ROW_HEIGHT);
	const item = view.itemAtIndex(index);
	if (item === null) throw new Error(`${title}: no delegate for row ${index}`);
	const cells = cellsOf(item);
	for (const key of ['c0', `c${COLUMNS - 1}`]) {
		const expected = String(root.valueAt(index, key));
		if (cells.get(key) !== expected) throw new Error(`${title}: row ${index} shows ${cells.get(key)} in ${key}, the model has ${expected}`);
	}
}

// The Table has cells of its own: a text with the value of the model must be somewhere in it
function verifyTable(root, title) {
	const index = Math.floor((root.view.contentY + HEIGHT / 2) / ROW_HEIGHT);
	const expected = String(root.valueAt(index, 'c0'));
	const has = (item) => item.text === expected || item.$children.some(has);
	if (!has(root.table)) throw new Error(`${title}: nothing shows "${expected}" of row ${index}`);
}

const OPERATIONS = ['create', 'scroll', 'jump', 'replace model', 'update column', 'update cell', 'append 100', 'remove 100'];

async function run(variant) {
	const { engine, root, settle } = await load(variant.source, variant.table);
	root.prepare(ROWS);
	settle();
	const scrollTo = (y) => {
		if (variant.table) root.scrollTo(y);
		else root.view.contentY = y;
	};
	const verify = variant.table ? verifyTable : verifyList;
	const times = {};
	const measure = (name, action) => {
		globalThis.gc?.();
		const start = performance.now();
		action();
		settle();
		times[name] = performance.now() - start;
		verify(root, `${variant.title}, ${name}`);
	};
	const bottom = ROWS * ROW_HEIGHT - HEIGHT;
	measure('create', () => root.show(false));
	// 30 steps of 3 rows, as with the wheel
	measure('scroll', () => {
		for (let i = 1; i <= 30; i++) {
			scrollTo(Math.min(bottom, i * 3 * ROW_HEIGHT));
			settle();
		}
	});
	// 10 places far from each other, as with the scroll bar
	measure('jump', () => {
		for (let i = 0; i < 10; i++) {
			scrollTo(Math.floor(bottom * ((i * 7) % 10) / 10));
			settle();
		}
	});
	scrollTo(0);
	settle();
	// 4 changes of the model object, as a page that gets a new answer of the server
	measure('replace model', () => {
		for (let i = 1; i <= 4; i++) {
			root.show(i % 2 === 1);
			settle();
		}
	});
	measure('update column', () => root.updateColumn('u'));
	measure('update cell', () => root.updateCell('one'));
	measure('append 100', () => root.appendRows(100));
	measure('remove 100', () => root.removeRows(100));
	return { times, errors: engine.errors };
}

const variants = [];
for (const model of Object.keys(MODELS)) {
	for (const delegate of Object.keys(DELEGATES)) {
		for (const reuse of [false, true]) {
			const title = `${model}, ${delegate}, ${reuse ? 'reuse' : 'no reuse'}`;
			variants.push({ title, source: listApp(model, delegate, reuse), table: false });
		}
	}
}
if (existsSync(imtQml)) variants.push({ title: 'imtcontrols Table (TreeItemModel)', source: tableApp(), table: true });
else console.log(`The Table of imtcontrols needs the folder ${imtQml}: skipped`);

// A child process: the rounds of one variant, the answer as a line of JSON
const only = option('only', null);
if (only !== null) {
	const variant = variants.find((entry) => entry.title === only);
	let answer;
	try {
		const rounds = [];
		let errors = [];
		for (let i = 0; i <= ROUNDS; i++) {
			const result = await run(variant);
			if (i > 0) rounds.push(result.times);
			errors = result.errors;
		}
		answer = { rounds, errors };
	} catch (error) {
		answer = { failure: error.message };
	}
	process.stdout.write(`\nRESULT ${JSON.stringify(answer)}\n`, () => process.exit(0));
} else {
	const selected = variants.filter((variant) => variant.title.toLowerCase().includes(FILTER.toLowerCase()));
	const median = (list) => [...list].sort((a, b) => a - b)[list.length >> 1];
	const nameWidth = Math.max(...selected.map((variant) => variant.title.length), 7);
	console.log(`${COLUMNS} columns, ${ROWS} rows, view ${WIDTH}x${HEIGHT}, median of ${ROUNDS} rounds, ms`);
	console.log(`${'variant'.padEnd(nameWidth)} | ${OPERATIONS.join(' | ')}`);
	let failures = 0;
	for (const variant of selected) {
		const child = spawnSync(process.execPath, ['--expose-gc', fileURLToPath(import.meta.url), '--rounds', String(ROUNDS), '--rows', String(ROWS), '--only', variant.title], { encoding: 'utf8', maxBuffer: 64 * 1024 * 1024 });
		const line = String(child.stdout).split('\n').find((text) => text.startsWith('RESULT '));
		const answer = line !== undefined ? JSON.parse(line.slice(7)) : { failure: `the process ended with ${child.status}: ${String(child.stderr).slice(-300)}` };
		if (answer.failure !== undefined) {
			failures++;
			console.log(`${variant.title.padEnd(nameWidth)} | FAILED: ${answer.failure}`);
			continue;
		}
		const cells = OPERATIONS.map((name) => median(answer.rounds.map((times) => times[name])).toFixed(1).padStart(name.length));
		const errors = answer.errors.length > 0 ? `  (${answer.errors.length} QML errors: ${answer.errors[0]})` : '';
		console.log(`${variant.title.padEnd(nameWidth)} | ${cells.join(' | ')}${errors}`);
	}
	process.exit(failures === 0 ? 0 : 1);
}
