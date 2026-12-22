// The device table of IotPlatform (the Table control, 24 columns, 40 px rows, cache buffer 500) with 500 rows: what the engine costs
// for it without a browser. The numbers to compare between versions of the engine:
//   build   - the page with the table is made and shows its 500 rows (the first time: the components are compiled)
//   reload  - the 500 rows are put into the model again and shown
//   step    - one notch of the wheel, to the end of the frame it asks for (mean of 120 steps through the list)
//   jump    - the scroll bar moved to a random place (mean of 40)
//   redraw  - a frame that is asked for while nothing changed (layout, bindings and painting walk what they walk)
//   heap    - the memory the page holds after it was built (needs --expose-gc)
// and the shape of the objects: how many items there are, how many of them V8 keeps as dictionaries (needs --allow-natives-syntax).
//
// --profile writes the CPU profile of the last round's phase to the temporary folder.
//
//   node --expose-gc --allow-natives-syntax test/bench-iot.mjs [--rounds 5] [--profile build|reload|step|jump|redraw] [--json]
import { existsSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { readFile } from 'node:fs/promises';
import { Session } from 'node:inspector/promises';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Engine } from '../src/engine.js';
import { Project } from '../src/project.js';
import { Renderer } from '../src/renderer.js';
import { Scene } from '../src/scene.js';
import { Viewer } from '../src/viewer.js';

const option = (name, fallback) => {
	const at = process.argv.indexOf(`--${name}`);
	return at > 0 ? process.argv[at + 1] : fallback;
};
const ROUNDS = Number(option('rounds', 7));
const PROFILE = option('profile', '');
const JSON_OUT = process.argv.includes('--json');
const ROWS = 500;

const here = dirname(fileURLToPath(import.meta.url));
const imtCore = resolve(here, '..', '..', '..', '..');
const modules = [join(imtCore, 'Qml'), join(imtCore, '..', 'IotPlatform', 'Include', 'iotqml', 'Qml')];
if (!modules.every((dir) => existsSync(dir))) {
	console.log(`The table needs the folders ${modules.join(' and ')}: skipped`);
	process.exit(0);
}

const COLUMNS = [
	'n', 'deviceNumber', 'modemNumber', 'accountNumber', 'fullAddress', 'readingsDate', 'charge', 'modelName', 'systemType', 'resourceType',
	'serialNumber', 'status', 'rssi_snr', 'valveState', 'waterTemperature', 'primaryValue', 'readings', 'installDate', 'verifDate',
	'nextVerifDate', 'abonentName', 'abonentPhone', 'manufacturer', 'imei',
];

const MAIN = `
import QtQuick
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

Item {
	id: root
	width: 1500
	height: 900
	property alias table: table
	property alias headers: headerModel
	property alias rows: rowModel

	TreeItemModel { id: headerModel }
	TreeItemModel { id: rowModel }

	Table {
		id: table
		anchors.fill: parent
		itemHeight: 40
		headerHeight: 40
		headerGap: 16
		isFlickable: true
		enableAlternating: true
		cacheBuffer: 500
		elements: rowModel
	}
}
`;

class DirFS {
	async readText(path) {
		if (path === 'Main.qml') return MAIN;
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

function rowsJson(tag) {
	const rows = new Array(ROWS);
	for (let i = 0; i < ROWS; i++) {
		const row = {};
		for (let c = 0; c < COLUMNS.length; c++) row[COLUMNS[c]] = c === 0 ? String(i + 1) : `${COLUMNS[c]} ${tag}${i}`;
		row.id = `device${i}`;
		rows[i] = row;
	}
	return JSON.stringify(rows);
}

let session = null;
async function profiled(phase, work) {
	if (PROFILE !== phase) return work();
	if (session === null) {
		session = new Session();
		session.connect();
		await session.post('Profiler.enable');
		await session.post('Profiler.setSamplingInterval', { interval: 100 });
	}
	await session.post('Profiler.start');
	const result = work();
	const { profile } = await session.post('Profiler.stop');
	const file = join(tmpdir(), `bench-iot-${phase}.cpuprofile`);
	writeFileSync(file, JSON.stringify(profile));
	console.log(`the profile of ${phase}: ${file}`);
	return result;
}

function findAll(item, test, out = [], seen = new Set()) {
	if (item === null || item === undefined || seen.has(item)) return out;
	seen.add(item);
	if (test(item)) out.push(item);
	for (const child of item.$children || []) findAll(child, test, out, seen);
	return out;
}

function firstRowTexts(table) {
	const list = table.elementsList;
	const first = list.$delegates.get(0);
	return first === undefined ? [] : findAll(first, (item) => item.$typeName === 'Text').map((item) => String(item.text));
}

const hasFast = (() => {
	try {
		return new Function('o', 'return %HasFastProperties(o)');
	} catch {
		return null;
	}
})();

async function round(index) {
	const result = {};
	let t = 0;
	let scene = null;
	const frames = (n) => {
		const times = [];
		for (let i = 0; i < n; i++) {
			const start = performance.now();
			scene.drawFrame((t += 0.016));
			times.push(performance.now() - start);
		}
		return times;
	};
	const engine = new Engine();
	engine.lenient = true;
	const project = new Project(new DirFS(), { importPaths: modules });
	await project.load('Main.qml');
	const headers = JSON.stringify(COLUMNS.map((id) => ({ id, name: id })));
	const json = rowsJson('a');
	const json2 = rowsJson('b');

	let root = null;
	result.build = await profiled(index === ROUNDS - 1 ? 'build' : '-', () => {
		const start = performance.now();
		scene = new Scene(new Renderer(null), engine);
		const viewer = new Viewer(scene, engine, () => {});
		scene.resize(1500, 900, 1);
		viewer.load(project);
		frames(2);
		root = viewer.content.$children[0];
		root.headers.createFromJson(headers);
		root.table.headers = root.headers;
		frames(2);
		root.rows.createFromJson(json);
		frames(12);
		return performance.now() - start;
	});
	const table = root.table;
	const list = table.elementsList;
	result.shows = firstRowTexts(table).includes('deviceNumber a0');

	result.reload = await profiled(index === ROUNDS - 1 ? 'reload' : '-', () => {
		const start = performance.now();
		root.rows.clear();
		root.rows.createFromJson(json2);
		frames(12);
		return performance.now() - start;
	});
	result.shows = result.shows && firstRowTexts(table).includes('deviceNumber b0');

	list.contentY = 0;
	frames(3);
	result.step = await profiled(index === ROUNDS - 1 ? 'step' : '-', () => {
		let total = 0;
		for (let i = 0; i < 120; i++) {
			const start = performance.now();
			scene.wheel(600, 300, i < 60 ? -1 : 1);
			frames(1);
			total += performance.now() - start;
		}
		return total / 120;
	});

	const maxY = list.contentHeight - list.height;
	let seed = 12345;
	const random = () => (seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff;
	result.jump = await profiled(index === ROUNDS - 1 ? 'jump' : '-', () => {
		let total = 0;
		for (let i = 0; i < 40; i++) {
			const start = performance.now();
			list.contentY = random() * maxY;
			frames(1);
			total += performance.now() - start;
			frames(2);
		}
		return total / 40;
	});
	list.contentY = 0;
	frames(3);
	result.scrolledShows = firstRowTexts(table).includes('deviceNumber b0');

	result.redraw = await profiled(index === ROUNDS - 1 ? 'redraw' : '-', () => {
		let total = 0;
		for (let i = 0; i < 60; i++) {
			scene.root.$updateRequested = true;
			const start = performance.now();
			frames(1);
			total += performance.now() - start;
		}
		return total / 60;
	});

	result.errors = engine.errors.filter((error) => !/ImtbaseSettingsSdlCommandIds/.test(String(error))).length;
	if (index === ROUNDS - 1) {
		const items = findAll(scene.root, () => true);
		result.items = items.length;
		result.bindings = engine.bindings.size;
		result.ownProps = items.reduce((sum, item) => sum + Object.getOwnPropertyNames(item).length, 0) / items.length;
		if (hasFast !== null) result.dictionary = items.filter((item) => !hasFast(item)).length;
		if (typeof gc === 'function') {
			gc();
			const withPage = process.memoryUsage().heapUsed;
			result.heapMB = withPage / 1048576;
		}
	}
	return result;
}

const all = [];
for (let i = 0; i < ROUNDS; i++) all.push(await round(i));
// The first round compiles: its build is the cold one; the others are warm.
// The median of the warm rounds: a round that a collection of the garbage of the one before fell into does not move it.
const mean = (key, from = 1) => {
	const values = all.slice(from).map((r) => r[key]).sort((a, b) => a - b);
	return values[Math.floor(values.length / 2)];
};
const last = all[all.length - 1];
const summary = {
	buildCold: all[0].build,
	build: mean('build'),
	reload: mean('reload'),
	step: mean('step'),
	jump: mean('jump'),
	redraw: mean('redraw'),
	items: last.items,
	bindings: last.bindings,
	ownProps: last.ownProps,
	dictionary: last.dictionary,
	heapMB: last.heapMB,
	ok: all.every((r) => r.shows && r.scrolledShows && r.errors === 0),
};
if (JSON_OUT) console.log(JSON.stringify(summary));
else {
	const f = (v, unit = ' ms') => (v === undefined ? '-' : `${v.toFixed(2)}${unit}`);
	console.log(`build ${f(summary.build)} (cold ${f(summary.buildCold)}), reload ${f(summary.reload)}, step ${f(summary.step)}, jump ${f(summary.jump)}, redraw ${f(summary.redraw)}`);
	console.log(`items ${summary.items}, bindings ${summary.bindings}, own properties ${f(summary.ownProps, '')}, dictionaries ${summary.dictionary ?? '-'}, heap ${f(summary.heapMB, ' MB')}`);
	console.log(summary.ok ? 'the rows show their data' : 'THE ROWS DO NOT SHOW THEIR DATA, OR ERRORS');
}
process.exit(summary.ok ? 0 : 1);
