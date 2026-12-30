#!/usr/bin/env node
/**
	Setup step: authorizes at a receiver the server of a product that registered itself there, as an administrator would.

	A product server gets its server token from a receiver (Puma, or a product server with the ServerTokenReceiver
	composite) only after it is authorized. The test databases are fresh, so every run authorizes again:
	- on Puma it creates the superuser of the collection environment, unless an earlier step did,
	- it waits for the servers of the product to appear and authorizes them with every permission the receiver offers,
	- and waits until a server that is asking now has got its token. The test compositions poll every second.
	The server must run already, so the step belongs to the "setup" of that server or of a service started after it.
	The collection environment holds suMail, suPassword and productId; --client names another product.
	Usage: node authorize-server.mjs --http <receiver URL> --env <environment.json> --out <file>
		[--client <product>] [--receiver <product, default Puma>]
	In suite.json: "setup": { "name": "...", "kit": "authorize-server.mjs",
		"arguments": { "http": "http://127.0.0.1:<port of the receiver>", "client": "<product>" } };
	"http" is needed only when the receiver is not the program the step is listed under.
*/

import fs from 'node:fs';
import { setTimeout as Sleep } from 'node:timers/promises';
import { parseArgs } from 'node:util';


const { values: options } = parseArgs({
	options: {
		'http': { type: 'string' },
		'env': { type: 'string' },
		'out': { type: 'string' },
		'client': { type: 'string' },
		'receiver': { type: 'string', default: 'Puma' },
	},
});

const environment = JSON.parse(fs.readFileSync(options.env, 'utf8'));
const variables = Object.fromEntries(environment.values.map((value) => [value.key, value.value]));
const receiverProductId = options.receiver;
const clientProductId = options.client ?? variables.productId;
const timeoutSeconds = 90;


function Log(message)
{
	console.log(`[authorize-server] ${message}`);
}


/**
	The operation is named by the caller and not cut out of the query: the query holds the password, and a message made
	from it would leak it into the log.
*/
async function Request(operation, query, token)
{
	const headers = { 'Content-Type': 'application/json', 'productid': receiverProductId };
	if (token !== undefined){
		headers['x-authentication-token'] = token;
	}

	const response = await fetch(`${options.http}/${receiverProductId}/graphql`, { method: 'POST', headers, body: JSON.stringify({ query }) });
	const json = await response.json();
	if (json.errors !== undefined){
		throw new Error(`${operation} failed: ${JSON.stringify(json.errors)}`);
	}

	return json.data;
}


async function Main()
{
	/** The superuser exists when another step created it first: the answer is then a refusal, not an error. */
	if (receiverProductId === 'Puma'){
		await Request('CreateSuperuser', `mutation { CreateSuperuser(input: { name: "Super User", mail: ${JSON.stringify(variables.suMail)}, password: ${JSON.stringify(variables.suPassword)} }) { success message } }`);
	}

	const login = await Request('Authorization', `query { Authorization(input: { login: "su", password: ${JSON.stringify(variables.suPassword)}, productId: "${receiverProductId}" }) { token } }`);
	const superuserToken = login.Authorization.token;

	const receiver = await Request('GetServerTokenReceiver', 'query { GetServerTokenReceiver { groups { entries { permissionId } } } }', superuserToken);
	const scopes = (receiver.GetServerTokenReceiver.groups ?? [])
		.flatMap((group) => group.entries ?? [])
		.map((entry) => JSON.stringify(entry.permissionId));

	/** The last request of each server when it was first listed: a change shows that the server is asking now. */
	const firstSeen = new Map();
	const deadline = Date.now() + timeoutSeconds * 1000;
	while (Date.now() < deadline){
		/**
			All servers are listed and those of the product picked here: a receiver with ClientProductPerInstance gives every
			server its own client ID, <product>-<instance>, so a filter by the client ID of the product finds none.
		*/
		const list = await Request('GetServerInstanceList', 'query { GetServerInstanceList(input: {}) { instances { id productId status lastSeenAt tokenCreatedAt } } }', superuserToken);
		let isServed = false;
		for (const instance of (list.GetServerInstanceList.instances ?? []).filter((entry) => entry.productId === clientProductId)){
			if (instance.status !== 'Authorized'){
				const result = await Request('AuthorizeServerInstance', `mutation { AuthorizeServerInstance(input: { id: "${instance.id}", scopes: [${scopes.join(', ')}] }) { success } }`, superuserToken);
				if (!result.AuthorizeServerInstance.success){
					throw new Error(`${receiverProductId} could not authorize the server of ${clientProductId}`);
				}
			}

			if (!firstSeen.has(instance.id)){
				firstSeen.set(instance.id, instance.lastSeenAt);
			}
			else if (firstSeen.get(instance.id) !== instance.lastSeenAt && instance.status === 'Authorized' && instance.tokenCreatedAt){
				isServed = true;
			}
		}

		if (isServed){
			/** The token reaches the server in the answer to its request: give it the moment to take it. */
			await Sleep(1000);
			fs.writeFileSync(options.out, JSON.stringify({ environment: {} }));
			Log(`the server of ${clientProductId} is authorized at ${receiverProductId} (${scopes.length} permissions)`);

			return;
		}

		await Sleep(1500);
	}

	throw new Error(`No server of ${clientProductId} got its token at ${receiverProductId} within ${timeoutSeconds} seconds`);
}


Main().catch((error) => {
	Log(error.message);
	process.exit(1);
});
