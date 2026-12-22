// Inline components, as Qt has them since 5.15:
//   component Button: Rectangle { ... }   a type of the document, declared in any of its objects and usable anywhere in it (before the
//                                         declaration as well), in another inline component of it, as a delegate
//   Palette.Swatch { }                    the inline component Swatch of the document Palette.qml, from another file
//   ids                                   an instance has its own ids, as an instance of a component file
//   packed documents                      a compiled application carries them (src/packed.js)
// `node test/inline-components.mjs`
import { Engine } from '../src/engine.js';
import { packDocument, unpackDocument } from '../src/packed.js';
import { parseQmlDocument } from '../src/parser.js';
import { Project } from '../src/project.js';
import { Renderer } from '../src/renderer.js';
import { Scene } from '../src/scene.js';
import { Viewer } from '../src/viewer.js';

const FILES = {
	'Palette.qml': `
import QtQuick
Item {
	component Swatch: Rectangle {
		property string label: ""
		width: 90; height: 30
	}
}
`,
	'main.qml': `
import QtQuick

Rectangle {
	id: root
	width: 400
	height: 300
	property int clicks: 0
	property alias first: first
	property alias badge: badge
	property alias swatch: swatch
	property alias row: row
	property alias list: list

	Column {
		Button { id: first; label: "first"; onClicked: root.clicks++ }
		Badge { id: badge; value: root.clicks }
		Row {
			id: row
			Repeater { model: 3; Button { label: "rep " + index } }
		}
		ListView {
			id: list
			width: 300; height: 40; orientation: ListView.Horizontal
			model: 2
			delegate: Button { label: "row " + index }
		}
		Palette.Swatch { id: swatch; label: "swatch" }
	}

	component Button: Rectangle {
		id: button
		property alias label: caption.text
		signal clicked()
		width: 80; height: 30
		Text { id: caption }
		MouseArea { anchors.fill: parent; onClicked: button.clicked() }
	}

	component Badge: Item {
		property int value: 0
		property alias inner: inner
		width: 200; height: 30
		Button { id: inner; label: "clicks " + value }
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
scene.resize(400, 300, 1);
const project = new Project(new MemoryFS(), {});
await project.load('main.qml');
viewer.load(project);
let time = 0;
const frame = (n = 2) => {
	for (let i = 0; i < n; i++) scene.drawFrame((time += 0.016));
};
frame(4);
const root = viewer.content.$children[0];

check('an inline component used before its declaration', [root.first.$typeName, root.first.width, root.first.label], ['Rectangle', 80, 'first']);
check('one inline component in another', root.badge.inner.label, 'clicks 0');
check('in a Repeater', root.row.$children.filter((item) => item.label !== undefined).map((item) => item.label), ['rep 0', 'rep 1', 'rep 2']);
check('as the delegate of a ListView', root.list.itemAtIndex(1).label, 'row 1');
check('Other.Name from another file', [root.swatch.width, root.swatch.label], [90, 'swatch']);

// its signal and its handler
scene.pointerDown(root.first.$sx + 10, root.first.$sy + 10);
scene.pointerUp(root.first.$sx + 10, root.first.$sy + 10);
frame();
check('a signal declared in it', root.clicks, 1);
check('a binding through it', root.badge.inner.label, 'clicks 1');
check('nothing failed', engine.errors.length, 0);
if (engine.errors.length) console.log(engine.errors.map((e) => e.message || String(e)));

// the parser
const fails = (source) => {
	try {
		parseQmlDocument(source);
		return '';
	} catch (error) {
		return error.message;
	}
};
check('a name in lower case is an error', fails('Item { component button: Item {} }'), 'The name of a component must start with an upper case letter');
check('a name declared twice is an error', fails('Item { component A: Item {}\ncomponent A: Rectangle {} }'), "Component 'A' is declared twice");

// packed: the tree of a compiled application keeps the inline components
const tree = parseQmlDocument(FILES['main.qml']);
const unpacked = unpackDocument(JSON.parse(JSON.stringify(packDocument(tree))));
// the same tree, whatever the order of the keys
const canonical = (value) =>
	Array.isArray(value) ? value.map(canonical) : value !== null && typeof value === 'object' ? Object.fromEntries(Object.keys(value).sort().map((key) => [key, canonical(value[key])])) : value;
check('packed and unpacked', JSON.stringify(canonical(unpacked)) === JSON.stringify(canonical(tree)), true);
check('the inline components are in the packed tree', unpacked.inlineComponents.map((entry) => entry.name), ['Button', 'Badge']);

console.log(failures === 0 ? 'All good' : `${failures} failed`);
process.exit(failures === 0 ? 0 : 1);
