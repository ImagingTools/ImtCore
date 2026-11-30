// The elision of a plain Text as in Qt (measured, test/qt-measure/text-elide): which characters stay, that a wrapped text of several lines
// is not cut, and that a long text is cut in a time that grows with its length and not with its square; `node test/text-elide.mjs`
import { Engine } from '../src/engine.js';
import { Project } from '../src/project.js';
import { Renderer } from '../src/renderer.js';
import { Scene } from '../src/scene.js';
import { Viewer } from '../src/viewer.js';

const FILES = {
	'main.qml': `
import QtQuick

Item {
	width: 400
	height: 300

	property alias label: label

	Text { id: label; width: 100; font.pixelSize: 10 }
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
const project = new Project(new MemoryFS());
await project.load('main.qml');
viewer.load(project);
const frame = () => scene.drawFrame(0.016);
frame();
const { label } = viewer.content.$children[0];
const lines = () => label.$measure().lines;

const ELIDE = { Left: 0, Right: 1, Middle: 2, None: 3 };
const WRAP = { NoWrap: 0, WordWrap: 1, WrapAnywhere: 3, Wrap: 4 };

// Without fonts every character, the ellipsis too, is as wide as the pixel size: a width of 100 holds less than 10 columns
const SOLID = 'abcdefghijklmnopqrstuvwxyz0123456789';
const CUT = [
	[5, '', '', ''],
	[10, '…', '…', '…'],
	[30, '…9', 'a…', '…'],
	[50, '…789', 'abc…', 'a…9'],
	[100.5, '…123456789', 'abcdefghi…', 'abcd…6789'],
	[110, '…123456789', 'abcdefghi…', 'abcd…6789'],
];

label.text = SOLID;
for (const [width, ...expected] of CUT) {
	label.width = width;
	['Left', 'Right', 'Middle'].forEach((mode, i) => {
		label.elide = ELIDE[mode];
		frame();
		check(`Elide${mode} in ${width}`, [lines(), label.truncated, label.contentWidth], [[expected[i]], true, expected[i].length * 10]);
	});
}

label.width = 360;
frame();
check('a text as wide as the item is not cut', [lines(), label.truncated], [[SOLID], false]);
label.elide = ELIDE.None;
label.width = 100;
frame();
check('without elide the text is whole', [lines(), label.truncated, label.contentWidth], [[SOLID], false, 360]);

const WORDS = 'one two three four five six seven eight';
label.text = WORDS;
for (const mode of ['WordWrap', 'WrapAnywhere', 'Wrap']) {
	for (const elide of ['Left', 'Right', 'Middle']) {
		label.wrapMode = WRAP[mode];
		label.elide = ELIDE[elide];
		frame();
		check(`${mode} with Elide${elide}: the wrapped lines are not cut`, [lines().join('').includes('…'), label.truncated, label.lineCount > 1], [false, false, true]);
	}
}

label.text = SOLID;
label.wrapMode = WRAP.WordWrap;
label.elide = ELIDE.Right;
frame();
check('a word that WordWrap cannot break is cut', [lines(), label.truncated, label.contentWidth, label.lineCount], [['abcdefgh…'], true, 90, 1]);
label.text = 'one abcdefghijklmnopqrstuvwxyz two';
frame();
check('but not among other lines', [label.truncated, label.contentWidth, label.lineCount], [false, 260, 3]);

label.wrapMode = WRAP.NoWrap;
label.text = 'abcdefghijklmnopqrstu\nsecond';
frame();
check('a text with an explicit break is not cut', [label.truncated, label.contentWidth, label.lineCount], [false, 210, 2]);

label.text = SOLID;
frame();
check('cut to the end', lines(), ['abcdefgh…']);
label.elide = ELIDE.Left;
frame();
check('a change of the mode cuts the text again', lines(), ['…23456789']);

// maximumLineCount and the height: which characters stay on the lines (test/desktop/Text_013_line_limits compares the sizes with Qt)
const limited = () => [lines(), label.truncated, label.lineCount];
label.wrapMode = WRAP.WordWrap;
label.elide = ELIDE.Right;
label.text = WORDS;
label.width = 100;
label.maximumLineCount = 2;
frame();
check('the last line of maximumLineCount goes on with the next words', limited(), [['one two', 'three fo…'], true, 2]);
check('and the implicit height is that of the lines left', label.implicitHeight, 20);
label.elide = ELIDE.Left;
frame();
check('ElideLeft only leaves the other lines out', limited(), [['one two', 'three four'], true, 2]);
label.maximumLineCount = 1;
label.elide = ELIDE.Right;
frame();
check('one line takes a part of the next word', limited(), [['one two …'], true, 1]);
label.maximumLineCount = undefined;
label.height = 10;
frame();
check('the line that the height holds gets the ellipsis after its words', limited(), [['one two…'], true, 1]);
check('and the implicit height stays that of the whole text', label.implicitHeight, 50);
label.elide = ELIDE.None;
frame();
check('without ElideRight the height cuts nothing', [label.truncated, label.lineCount], [false, 5]);
label.elide = ELIDE.Right;
label.height = 50;
frame();
check('a height that holds every line cuts nothing', [label.truncated, label.lineCount], [false, 5]);
label.maximumLineCount = 2;
label.text = 'ab\ncd\nef';
frame();
check('no ellipsis after an explicit break', limited(), [['ab', 'cd'], true, 2]);
label.maximumLineCount = undefined;
label.height = 0;
label.wrapMode = WRAP.NoWrap;

// A long value in a table cell: the sizes are read many times while a page is built. Cutting one character at a time and measuring the
// rest again took tens of seconds here.
const LONG = '0a '.repeat(20000);
label.width = 600;
const started = performance.now();
for (let i = 0; i < 20; i++) {
	label.elide = i % 3;
	label.text = `${i} ${LONG}`;
	for (let read = 0; read < 5; read++) void [label.implicitWidth, label.implicitHeight, label.contentWidth, label.truncated];
}
const elapsed = performance.now() - started;
check(`20 texts of 60000 characters are cut quickly (${elapsed.toFixed(0)} ms)`, elapsed < 5000, true);
check('and the cut fits the width', [label.truncated, label.contentWidth < 600], [true, true]);
check('no errors', engine.errors, []);

if (failures > 0) {
	console.log(`${failures} check(s) failed`);
	process.exit(1);
}
