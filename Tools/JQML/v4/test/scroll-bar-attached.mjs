// ScrollBar as Qt Quick Controls attaches it, and as a bar placed outside its view:
//   ScrollBar.vertical: ScrollBar {}     written in a ListView or a Flickable: a child of the view itself (not of its content),
//                                        along its right edge, above the delegates; it does not scroll with the content
//   ScrollBar.horizontal: ScrollBar {}   the same along the bottom edge
//   position, size                       the part of the content that is seen, as in Qt
//   dragging the bar                     scrolls the view, and does not drag the view along
//   policy                               AsNeeded, AlwaysOff, AlwaysOn
//   ScrollBar { target: list }           a bar outside the view follows it as before
// `node test/scroll-bar-attached.mjs`
import { Engine } from '../src/engine.js';
import { Project } from '../src/project.js';
import { Renderer } from '../src/renderer.js';
import { Scene } from '../src/scene.js';
import { Viewer } from '../src/viewer.js';

const FILES = {
	'main.qml': `
import QtQuick
import QtQuick.Controls

Item {
	id: root
	width: 700
	height: 450
	property alias list: list
	property alias vbar: vbar
	property alias flick: flick
	property alias hbar: hbar
	property alias always: always
	property alias outside: outside
	property real seen: vbar.position

	ListView {
		id: list
		x: 20; y: 20; width: 300; height: 400
		model: 100
		delegate: Rectangle { width: list.width; height: 40; color: index % 2 ? "#222" : "#333" }
		ScrollBar.vertical: ScrollBar { id: vbar }
	}
	Flickable {
		id: flick
		x: 360; y: 20; width: 300; height: 200
		contentWidth: 900; contentHeight: 600
		Rectangle { width: 900; height: 600; color: "#335" }
		ScrollBar.vertical: ScrollBar { id: always; policy: ScrollBar.AlwaysOff }
		ScrollBar.horizontal: ScrollBar { id: hbar }
	}
	ListView {
		id: other
		x: 360; y: 250; width: 300; height: 180
		model: 50
		delegate: Rectangle { width: other.width; height: 30 }
	}
	ScrollBar {
		id: outside
		target: other
		x: 670; y: 250; width: 12; height: 180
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
const near = (value, expected, delta = 0.01) => Math.abs(value - expected) <= delta;

const engine = new Engine();
engine.lenient = true;
const scene = new Scene(new Renderer(null), engine);
const viewer = new Viewer(scene, engine, () => {});
scene.resize(700, 450, 1);
const project = new Project(new MemoryFS(), {});
await project.load('main.qml');
viewer.load(project);
let time = 0;
const frame = (n = 2) => {
	for (let i = 0; i < n; i++) scene.drawFrame((time += 0.016));
};
frame(4);
const root = viewer.content.$children[0];
const { list, vbar, flick, hbar, always, outside } = root;

check('ScrollBar.vertical is the bar', list.ScrollBar.vertical === vbar, true);
check('the bar is a child of the view', vbar.$parent === list, true);
check('its target is the view', vbar.target === list, true);
check('its parent is the view, not the content item', vbar.parent === list, true);
check('the content item does not list it', list.contentItem.children.includes(vbar), false);
check('it lies along the right edge, 10 px thick', [vbar.$ax, vbar.$ay, vbar.$aw, vbar.$ah], [290, 0, 10, 400]);
check('vertical', [vbar.orientation, vbar.vertical, vbar.horizontal], [2, true, false]);
check('size: the part that is seen', near(vbar.size, 400 / 4000), true);
check('position at the start', vbar.position, 0);

list.contentY = 1800;
frame();
check('position follows contentY', near(vbar.position, 0.45), true);
check('a binding of position follows it', near(root.seen, 0.45), true);
check('the bar stays on the edge of the view', [vbar.$sx, vbar.$sy], [list.$sx + 290, list.$sy]);

// drag the thumb to the end: the view scrolls, and the view itself does not drag along
const x = vbar.$sx + 5;
scene.pointerDown(x, vbar.$sy + 200);
scene.pointerMove(x, vbar.$sy + 300);
scene.pointerMove(x, vbar.$sy + 400);
frame();
check('pressed while dragged', vbar.pressed, true);
scene.pointerUp(x, vbar.$sy + 400);
frame();
check('dragged to the end', list.contentY, 3600);
check('released', vbar.pressed, false);
check('the view did not move', list.moving || list.dragging, false);

// a Flickable: the bars are children of the Flickable, not of its content, and do not scroll with it
check('ScrollBar.horizontal of a Flickable', [flick.ScrollBar.horizontal === hbar, hbar.$parent === flick], [true, true]);
check('along the bottom edge', [hbar.$ax, hbar.$ay, hbar.$aw, hbar.$ah], [0, 190, 300, 10]);
flick.contentX = 300;
flick.contentY = 200;
frame();
check('it stays where it was while the content scrolls', [hbar.$sx, hbar.$sy], [flick.$sx, flick.$sy + 190]);
check('its position', near(hbar.position, 0.5 * (1 - 300 / 900)), true);
const hx = hbar.$sx;
scene.pointerDown(hx + 1, hbar.$sy + 5);
scene.pointerMove(hx + 1, hbar.$sy + 5);
frame();
scene.pointerUp(hx + 1, hbar.$sy + 5);
frame();
check('dragged to the start', flick.contentX, 0);
check('policy AlwaysOff: no press', always.$acceptsMouse, false);
check('ScrollBar enums', [always.policy, list.ScrollBar.AlwaysOn, list.ScrollBar.AsNeeded], [1, 2, 0]);

// a bar outside its view
check('a bar with a target', [outside.$parent === root, outside.target !== null, near(outside.size, 180 / 1500)], [true, true, true]);
scene.pointerDown(outside.$sx + 5, outside.$sy + 175);
scene.pointerUp(outside.$sx + 5, outside.$sy + 175);
frame();
check('dragging it scrolls its view', root.$children[2].contentY, 1320);

check('nothing failed', engine.errors.length, 0);
if (engine.errors.length) console.log(engine.errors);
console.log(failures === 0 ? 'All good' : `${failures} failed`);
process.exit(failures === 0 ? 0 : 1);
