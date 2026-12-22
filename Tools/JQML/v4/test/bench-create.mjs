// What making an object costs, here and in Qt: test/bench-create/Main.qml makes 3000 cells (an Item with a Rectangle and a Text, the
// bindings and the handler of a table cell) with createObject() and prints how long it took. Run with QT_QML_RUNNER (the path of
// qml.exe) the same file runs in Qt too.
//
//   node test/bench-create.mjs
import { spawnSync } from 'node:child_process';
import { readFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Engine } from '../src/engine.js';
import { Project } from '../src/project.js';
import { Renderer } from '../src/renderer.js';
import { Scene } from '../src/scene.js';
import { Viewer } from '../src/viewer.js';

const folder = join(dirname(fileURLToPath(import.meta.url)), 'bench-create');
const text = await readFile(join(folder, 'Main.qml'), 'utf8');
const lines = [];
for (let round = 0; round < 4; round++) {
	const engine = new Engine();
	engine.lenient = true;
	engine.onLog = (message) => {
		if (String(message).startsWith('created')) lines.push(String(message));
	};
	const scene = new Scene(new Renderer(null), engine);
	const viewer = new Viewer(scene, engine, () => {});
	scene.resize(800, 600, 1);
	const project = new Project({ readText: async (path) => (path === 'Main.qml' ? text : null), readBytes: async () => null }, {});
	await project.load('Main.qml');
	viewer.load(project);
	scene.drawFrame(0.016);
}
// the first round compiles
console.log(`JQML: ${lines.slice(1).join('; ')}`);
const qml = process.env.QT_QML_RUNNER;
if (qml) {
	const runs = [];
	for (let round = 0; round < 3; round++) {
		const result = spawnSync(qml, ['Main.qml'], { cwd: folder, env: { ...process.env, QT_FORCE_STDERR_LOGGING: '1', QT_QPA_PLATFORM: 'offscreen' }, encoding: 'utf8', timeout: 60000 });
		const found = /created .*/.exec(`${result.stdout}${result.stderr}`);
		if (found !== null) runs.push(found[0]);
	}
	console.log(`Qt:   ${runs.join('; ')}`);
}
