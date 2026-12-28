// GqlRequest, the analog of the C++ type of com.imtcore.imtqml for the browser (a class of the engine): GqlSdlRequestSender is made of it.
// Without it every sender of an application is a placeholder and the client stays at "Connecting".
// `node test/gql-request.mjs`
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
	property alias sender: sender
	property alias other: other
	property var log: []

	Sender { id: sender; command: "First"; onStateChanged: { root.log.push(sender.state + ":" + sender.replyRequestId) } }
	GqlRequest { id: other }
}
`,
	'Sender.qml': `
import QtQuick
import com.imtcore.imtqml 1.0

GqlRequest {
	id: base
	property string command
	property string answer
	onStateChanged: { if (base.state === "Ready") base.answer = JSON.parse(base.json).data }
	function send(id) { base.setGqlQuery("query " + base.command, { "X-Request-ID": id, "productId": "P" }) }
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

const requests = [];
globalThis.XMLHttpRequest = class {
	static DONE = 4;
	headers = {};

	open(method, url) {
		this.address = [method, url];
	}

	setRequestHeader(name, value) {
		this.headers[name] = value;
	}

	send(body) {
		this.body = body;
		// XmlHttpRequestProxy takes the handler that is there when send() is called
		this.hadHandler = typeof this.onreadystatechange === 'function';
		requests.push(this);
	}

	answer(status, text = '') {
		Object.assign(this, { readyState: 4, status, responseText: text });
		this.onreadystatechange();
	}
};

const engine = new Engine();
engine.lenient = true;
const scene = new Scene(new Renderer(null), engine);
const viewer = new Viewer(scene, engine, () => {});
scene.resize(100, 100, 1);
const project = new Project(new MemoryFS());
await project.load('main.qml');
viewer.load(project);
for (let i = 0; i < 3; i++) scene.drawFrame(i * 0.016);
const root = viewer.content.$children[0];
const { sender } = root;

check("the properties before a request", [sender.state, sender.json, sender.replyRequestId], ["", "", ""]);
sender.send('r1');
check('the request', [requests[0].address, requests[0].body, requests[0].headers, requests[0].hadHandler], [['POST', '../../graphql'], 'query First', { 'X-Request-ID': 'r1', productId: 'P' }, true]);
check('the request names its sender', requests[0].gqlRequest === sender, true);
requests[0].answer(200, '{"data":"one"}');
check('the reply', [sender.state, sender.answer, sender.replyRequestId, root.log.splice(0)], ['Ready', 'one', 'r1', ['Loading:', 'Ready:r1']]);

sender.send('r2');
sender.send('r3');
root.log.splice(0);
requests[2].answer(200, '{"data":"three"}');
requests[1].answer(200, '{"data":"two"}');
check('replies in another order: each is told with its request', [root.log.splice(0), sender.answer], [['Ready:r3', 'Loading:r2', 'Ready:r2'], 'two']);

for (const [status, state] of [[401, 'Unauthorized'], [403, 'Forbidden'], [500, 'Error'], [0, 'Error']]) {
	root.other.setGqlQuery('query', null);
	requests.at(-1).answer(status);
	check(`status ${status}`, [root.other.state, root.other.httpStatus], [state, status]);
}

root.other.setGqlQuery('query', null);
root.other.destroy();
requests.at(-1).answer(200, '{}');
check('no errors', engine.errors.map(String), []);
console.log(failures === 0 ? 'All good' : `${failures} failed`);
process.exit(failures === 0 ? 0 : 1);
