// A binding that runs outside a pass takes the mark it was given, and the next change of what it reads marks it again. The layout
// tells the readers of a Text's height once per emptying of the marked list; CustomTooltip of ImtCore read the height of its hidden,
// wrapped text in evaluateFresh (the page was made in a Loader) while the text was still laid out 3 px wide, one character a line,
// and the correction of the layout that followed was dropped: the tooltip of a button stayed ten lines high.
// `node test/binding-mark-taken.mjs`
import { Engine } from '../src/engine.js';
import { Project } from '../src/project.js';
import { Renderer } from '../src/renderer.js';
import { Scene } from '../src/scene.js';
import { Viewer } from '../src/viewer.js';

const FILES = {
	'main.qml': `
import QtQuick

Item {
	id: root
	width: 400
	height: 300
	property alias label: label
	property int textHeight: label.height

	Text {
		id: label
		width: 30
		font.pixelSize: 10
		wrapMode: Text.WrapAnywhere
		text: "Hellow!!!"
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
let t = 0;
const frames = (n = 4) => {
	for (let i = 0; i < n; i++) scene.drawFrame((t += 0.016));
};
frames();
const root = viewer.content.$children[0];
const label = root.label;
const binding = [...label.$subs.get('height')].find((b) => b.key === 'textHeight');

// Without fonts a character is as wide as the pixel size: three characters a line
check('the binding follows the wrapped text', root.textHeight, label.height);
const threeLines = label.height;

// The layout tells the readers of the height (marked once), the binding runs outside a pass before the next one and reads the
// height of then, then the layout corrects the height in the same round: the binding has to run again.
label.$ah = 20;
label.$gh = 20;
engine.markReaders(label, 'height');
engine.evaluateOne(binding, false);
check('the run outside a pass read the height of then', root.textHeight, 20);
label.width = 100;
frames();
check('the corrected height reaches the binding', root.textHeight, label.height);
check('one line in the wider text', label.height < threeLines, true);

console.log(failures === 0 ? 'All good' : `${failures} failed`);
process.exit(failures === 0 ? 0 : 1);
