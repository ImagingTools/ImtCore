#!/usr/bin/env node
/**
	Setup step of the Puma service: gives the server under test the server token Puma needs to serve it.

	Puma serves the server of a product only with a server token (ServerTokensEnabled of its test composition): without it
	the server cannot sign a user in. The step runs on the fresh Puma database before the server starts, as the CI runners
	of ProLife do (ProLife/Tests/ProLifeApiPostman/ServerTokens.ps1):
	- it creates the superuser with the credentials of the collection environment, so folder 00 finds it; a superuser that
	  exists already (a suite whose Puma has an earlier setup step) is left as it is,
	- the superuser makes the product a client of Puma,
	- and Puma issues the token of that client with every permission it offers the product.
	The token is passed as IMT_PUMA_SERVER_CREDENTIAL, which the server reads (imtclientgql::IServerCredentialProvider).
	The collection environment holds suMail and suPassword, and productId, the product of the server; --client names another
	product, for a suite that starts the servers of two products.
	Usage: node puma-server-credential.mjs --http <Puma URL> --env <environment.json> --out <file> [--client <product>] [--receiver <product>]
	In suite.json: "setup": { "name": "puma-server-credential", "kit": "puma-server-credential.mjs" }, or a list of steps
	when the service has more; "arguments": { "client": "<product>" } names the product of the token.
*/

import fs from 'node:fs';
import { parseArgs } from 'node:util';


const { values: options } = parseArgs({
	options: {
		'http': { type: 'string' },
		'env': { type: 'string' },
		'out': { type: 'string' },
		'client': { type: 'string' },
		'receiver': { type: 'string' },
	},
});

const environment = JSON.parse(fs.readFileSync(options.env, 'utf8'));
const variables = Object.fromEntries(environment.values.map((value) => [value.key, value.value]));
const receiverProductId = options.receiver ?? 'Puma';
const graphqlUrl = `${options.http}/${receiverProductId}/graphql`;
const clientProductId = options.client ?? variables.productId;


function Log(message)
{
	console.log(`[puma-server-credential] ${message}`);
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

	const response = await fetch(graphqlUrl, { method: 'POST', headers, body: JSON.stringify({ query }) });
	const json = await response.json();
	if (json.errors !== undefined){
		throw new Error(`${operation} failed: ${JSON.stringify(json.errors)}`);
	}

	return json.data;
}


async function Main()
{
	/**
		The superuser exists when another setup step created it first: the answer is then a refusal, not an error.
		Only Puma holds the users: another receiver signs the superuser in through Puma.
	*/
	if (receiverProductId === 'Puma'){
		await Request('CreateSuperuser', `mutation { CreateSuperuser(input: { name: "Super User", mail: ${JSON.stringify(variables.suMail)}, password: ${JSON.stringify(variables.suPassword)} }) { success message } }`);
	}

	const login = await Request('Authorization', `query { Authorization(input: { login: "su", password: ${JSON.stringify(variables.suPassword)}, productId: "${receiverProductId}" }) { token } }`);
	const superuserToken = login.Authorization.token;

	const client = await Request('AddServerTokenClient', `mutation { AddServerTokenClient(input: { clientProductId: "${clientProductId}", name: "${clientProductId}" }) { success } }`, superuserToken);
	if (!client.AddServerTokenClient.success){
		throw new Error(`${receiverProductId} could not make ${clientProductId} its client`);
	}

	const receiver = await Request('GetServerTokenReceiver', `query { GetServerTokenReceiver(input: { clientProductId: "${clientProductId}" }) { groups { entries { permissionId } } } }`, superuserToken);
	const scopes = (receiver.GetServerTokenReceiver.groups ?? [])
		.flatMap((group) => group.entries ?? [])
		.map((entry) => JSON.stringify(entry.permissionId));

	const token = await Request('CreateServerToken', `mutation { CreateServerToken(input: { clientProductId: "${clientProductId}", name: "${clientProductId} for ${receiverProductId}", scopes: [${scopes.join(', ')}] }) { token success } }`, superuserToken);
	if (!token.CreateServerToken.success || !token.CreateServerToken.token){
		throw new Error(`${receiverProductId} could not issue the server token of ${clientProductId}`);
	}

	fs.writeFileSync(options.out, JSON.stringify({ environment: { [`IMT_${receiverProductId.toUpperCase()}_SERVER_CREDENTIAL`]: token.CreateServerToken.token } }));
	Log(`superuser and the server token of ${clientProductId} are created (${scopes.length} permissions)`);
}


Main().catch((error) => {
	Log(error.message);
	process.exit(1);
});
