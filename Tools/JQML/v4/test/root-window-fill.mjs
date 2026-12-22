// The root Window of an application takes the size of the page, also with `anchors.fill: parent` in it: a Window has no
// parent, so that binding gives no anchor (IronBillWeb.qml, IotPlatformWeb.qml).
// `node test/root-window-fill.mjs`
import { Engine } from '../src/engine.js';
import { Project } from '../src/project.js';
import { Renderer } from '../src/renderer.js';
import { Scene } from '../src/scene.js';
import { Viewer } from '../src/viewer.js';

const FILES = {
	'main.qml': `
import QtQuick

Window {
	id: window
	anchors.fill: parent
	property real boundWidth: width
	property string completedSize
	Component.onCompleted: completedSize = boundWidth + "x" + height

	Item {
		anchors.fill: parent
	}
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

let failures = 0;
function check(name, actual, expected) {
	const same = JSON.stringify(actual) === JSON.stringify(expected);
	if (!same) failures++;
	console.log(`${same ? '[+]' : '[-]'} ${name}${same ? '' : `: got ${JSON.stringify(actual)}, expected ${JSON.stringify(expected)}`}`);
}

const engine = new Engine();
engine.lenient = true;
const scene = new Scene(new Renderer(null), engine);
const viewer = new Viewer(scene, engine, () => {});
scene.resize(200, 100, 1);
const project = new Project(new MemoryFS(), {});
await project.load('main.qml');
viewer.load(project);
for (let i = 0; i < 4; i++) scene.drawFrame(i * 0.016);
const root = viewer.content.$children[0];
const size = (item) => [item.width, item.height];

check('the bindings have the size of the page on completion', root.completedSize, size(viewer.content).join('x'));
check('the window fills the page', size(root), size(viewer.content));
check('the item fills the window', size(root.$children[0]), size(viewer.content));

scene.resize(300, 150, 1);
for (let i = 0; i < 4; i++) scene.drawFrame((i + 4) * 0.016);

check('the window follows the size of the page', size(root), size(viewer.content));

console.log(failures === 0 ? 'All good' : `${failures} failed`);
process.exit(failures === 0 ? 0 : 1);
