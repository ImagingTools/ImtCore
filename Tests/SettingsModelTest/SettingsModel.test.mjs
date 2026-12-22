// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
//
// Tests of Include/imtsettings/Js/SettingsModel.js, the settings described by a schema, run as the hosts run it:
// invoke(functionName, schemaText, argumentsText). Run: node --test Tests/SettingsModelTest/SettingsModel.test.mjs

import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import url from "node:url";
import vm from "node:vm";

const folder = path.dirname(url.fileURLToPath(import.meta.url));
const scriptText = fs.readFileSync(path.join(folder, "..", "..", "Include", "imtsettings", "Js", "SettingsModel.js"), "utf8");

const context = vm.createContext({});
vm.runInContext(scriptText, context);

function invoke(functionName, schema, args){
	const answer = JSON.parse(context.SettingsModel.invoke(functionName, JSON.stringify(schema), JSON.stringify(args || {})));

	return answer;
}

function result(functionName, schema, args){
	const answer = invoke(functionName, schema, args);
	assert.equal(answer.successful, true, answer.message);

	return answer.result;
}

const tracingLevel = {
	"id": "TracingLevel",
	"name": "Tracing level",
	"type": "enum",
	"default": "off",
	"legacyPath": "Log/TracingLevel",
	"legacyAttribute": "TracingLevel",
	"options": [
		{"id": "off", "name": "Off", "value": -1},
		{"id": "operations", "name": "Main operations", "value": 0},
		{"id": "steps", "name": "Detailed steps", "value": 1},
		{"id": "details", "name": "All details", "value": 2}
	]
};

const schema = {
	"schemaVersion": 1,
	"file": "Settings.json",
	"parameters": [
		{"id": "Log", "name": "Log", "type": "group", "parameters": [tracingLevel]}
	]
};

function withEnum(changes){
	return {"schemaVersion": 1, "parameters": [Object.assign({}, tracingLevel, changes)]};
}

function legacyText(attribute){
	return `<?xml version="1.0"?><Acf><Parameters><Parameter Id="Log"><Parameters><Parameter Id="TracingLevel" ${attribute}/></Parameters></Parameter></Parameters></Acf>`;
}

test("an enum keeps its default option ID", () => {
	const loaded = result("load", schema, {});
	assert.equal(loaded.source, "defaults");
	assert.equal(loaded.values.Log.TracingLevel, "off");
});

test("an enum without a valid default takes its first option", () => {
	const loaded = result("load", withEnum({"default": undefined}), {});
	assert.equal(loaded.values.TracingLevel, "off");
});

test("the settings file keeps the option ID; an unknown one gives the default with a warning", () => {
	const loaded = result("load", schema, {"fileText": JSON.stringify({"formatVersion": 1, "values": {"Log": {"TracingLevel": "steps"}}})});
	assert.equal(loaded.values.Log.TracingLevel, "steps");

	const unknown = result("load", schema, {"fileText": JSON.stringify({"formatVersion": 1, "values": {"Log": {"TracingLevel": "loud"}}})});
	assert.equal(unknown.values.Log.TracingLevel, "off");
	assert.equal(unknown.warnings.length, 1);
	assert.match(unknown.warnings[0], /Log\/TracingLevel: 'loud' is none of the options off, operations, steps, details/);
});

test("the legacy settings give the option of the value in the attribute", () => {
	assert.equal(result("load", schema, {"legacyText": legacyText('TracingLevel="1"')}).values.Log.TracingLevel, "steps");
	assert.equal(result("load", schema, {"legacyText": legacyText('TracingLevel="-1"')}).values.Log.TracingLevel, "off");
	assert.equal(result("load", schema, {"legacyText": legacyText('TracingLevel="details"')}).values.Log.TracingLevel, "details");

	const unknown = result("load", schema, {"legacyText": legacyText('TracingLevel="7"')});
	assert.equal(unknown.values.Log.TracingLevel, "off");
	assert.equal(unknown.warnings.length, 1);

	// Another attribute is not the value
	assert.equal(result("load", schema, {"legacyText": legacyText('Text="1"')}).values.Log.TracingLevel, "off");
});

test("legacyAttribute takes the value of another type from its attribute too", () => {
	const integerSchema = {"schemaVersion": 1, "parameters": [{"id": "Port", "type": "integer", "default": 1, "min": 1, "max": 65535, "legacyPath": "Port", "legacyAttribute": "Number"}]};
	const text = '<?xml version="1.0"?><Acf><Parameters><Parameter Id="Port" Number="8080" Text="1"/></Parameters></Acf>';
	assert.equal(result("load", integerSchema, {"legacyText": text}).values.Port, 8080);
});

test("setValue takes an option ID and refuses anything else", () => {
	assert.equal(result("setValue", schema, {"values": {}, "path": "Log/TracingLevel", "value": "details"}).Log.TracingLevel, "details");

	const refused = invoke("setValue", schema, {"values": {}, "path": "Log/TracingLevel", "value": 2});
	assert.equal(refused.successful, false);
	assert.match(refused.message, /Tracing level: '2' is none of the options/);
});

test("the representation is a SelectionParam with the options and the selected index", () => {
	const representation = result("toRepresentation", schema, {"values": {"Log": {"TracingLevel": "steps"}}});
	const log = representation.parameters[0];
	assert.equal(log.typeId, "ParamsSet");
	const parameter = JSON.parse(log.data).parameters[0];
	assert.equal(parameter.typeId, "SelectionParam");
	assert.equal(parameter.name, "Tracing level");

	const data = JSON.parse(parameter.data);
	assert.equal(data.__typename, "SelectionParam");
	assert.equal(data.selectedIndex, 2);
	assert.deepEqual(data.constraints.options.map((option) => option.id), ["off", "operations", "steps", "details"]);
	assert.deepEqual(data.constraints.options.map((option) => option.name), ["Off", "Main operations", "Detailed steps", "All details"]);
	assert.equal(data.constraints.options[0].__typename, "Option");
	assert.equal(data.constraints.options[0].enabled, true);
});

function selection(selectedIndex){
	const data = {"__typename": "SelectionParam", "selectedIndex": selectedIndex};
	const group = {"__typename": "ParamsSet", "parameters": [{"id": "TracingLevel", "typeId": "SelectionParam", "data": JSON.stringify(data)}]};

	return {"__typename": "ParamsSet", "parameters": [{"id": "Log", "typeId": "ParamsSet", "data": JSON.stringify(group)}]};
}

test("applyRepresentation takes the option of the selected index", () => {
	const applied = result("applyRepresentation", schema, {"values": {"Log": {"TracingLevel": "off"}}, "representation": selection(3)});
	assert.equal(applied.values.Log.TracingLevel, "details");
});

test("applyRepresentation refuses an index out of the options and changes nothing", () => {
	for (const index of [4, -1, 1.5, "1"]){
		const refused = invoke("applyRepresentation", schema, {"values": {"Log": {"TracingLevel": "off"}}, "representation": selection(index)});
		assert.equal(refused.successful, false, "index " + index);
		assert.match(refused.message, /Tracing level: no option is selected/);
	}
});

test("applyRepresentation without the index keeps the value", () => {
	const data = {"__typename": "SelectionParam"};
	const group = {"__typename": "ParamsSet", "parameters": [{"id": "TracingLevel", "typeId": "SelectionParam", "data": JSON.stringify(data)}]};
	const representation = {"__typename": "ParamsSet", "parameters": [{"id": "Log", "typeId": "ParamsSet", "data": JSON.stringify(group)}]};
	assert.equal(result("applyRepresentation", schema, {"values": {"Log": {"TracingLevel": "steps"}}, "representation": representation}).values.Log.TracingLevel, "steps");
});

test("serialize keeps the option ID", () => {
	const text = result("serialize", schema, {"values": {"Log": {"TracingLevel": "operations"}}});
	assert.equal(JSON.parse(text).values.Log.TracingLevel, "operations");
});

test("parameterInfo gives the options with their values", () => {
	const info = result("parameterInfo", schema, {"path": "Log/TracingLevel"});
	assert.equal(info.type, "enum");
	assert.equal(info.default, "off");
	assert.deepEqual(info.options.map((option) => option.value), [-1, 0, 1, 2]);
});

test("describe refuses an enum without options, with doubled IDs or with an unknown default", () => {
	assert.equal(result("describe", schema).parametersCount, 1);

	const cases = [
		[withEnum({"options": []}), /has no options/],
		[withEnum({"options": [{"id": "a"}, {"id": "a"}]}), /the ID of another one/],
		[withEnum({"options": [{"name": "A"}]}), /without an ID/],
		[withEnum({"default": "loud"}), /the default 'loud' of the enum 'TracingLevel' is none of its options/]
	];
	for (const [badSchema, expression] of cases){
		const refused = invoke("describe", badSchema);
		assert.equal(refused.successful, false);
		assert.match(refused.message, expression);
	}
});
