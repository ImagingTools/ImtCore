// KeyboardFocus, the analog of the C++ singleton of com.imtcore.imtqml: the frame around the focused item is for those who move with the keyboard.
// `node test/keyboard-focus.mjs`
import { Engine } from '../src/engine.js';
import { Project } from '../src/project.js';
import { Renderer } from '../src/renderer.js';
import { Scene } from '../src/scene.js';
import { Viewer } from '../src/viewer.js';

const FILES = {
	'main.qml': `
import QtQuick
import com.imtcore.imtqml 1.0

Item {
	id: root
	width: 100
	height: 100
	property int changes: 0
	property bool shown: KeyboardFocus.isShown
	onShownChanged: { root.changes++ }
}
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

const engine = new Engine();
engine.lenient = true;
const scene = new Scene(new Renderer(null), engine);
const viewer = new Viewer(scene, engine, () => {});
scene.resize(100, 100, 1);
const project = new Project(new MemoryFS());
await project.load('main.qml');
viewer.load(project);
let time = 0;
const frame = () => scene.drawFrame((time += 0.016));
frame();
const root = viewer.content.$children[0];
let failures = 0;
function check(name, act, expected) {
	act();
	frame();
	const actual = [root.shown, root.changes];
	const same = JSON.stringify(actual) === JSON.stringify(expected);
	if (!same) failures++;
	console.log(`${same ? '[+]' : '[-]'} ${name}${same ? '' : `: got ${JSON.stringify(actual)}, expected ${JSON.stringify(expected)}`}`);
}

check('at the start', () => {}, [false, 0]);
check('another key', () => scene.keyDown({ key: 'ArrowDown', code: 'ArrowDown' }), [false, 0]);
check('Tab', () => scene.keyDown({ key: 'Tab', code: 'Tab' }), [true, 1]);
check('Tab again', () => scene.keyDown({ key: 'Tab', code: 'Tab', shiftKey: true }), [true, 1]);
check('a press', () => scene.pointerDown(10, 10), [false, 2]);
if (engine.errors.length > 0) {
	failures++;
	console.log(engine.errors.join('\n'));
}
console.log(failures === 0 ? 'All good' : `${failures} failed`);
process.exit(failures === 0 ? 0 : 1);
