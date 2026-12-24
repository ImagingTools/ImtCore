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

test("legacyElement takes the value from an element inside the legacy parameter", () => {
	const element = (id, type, extra) => Object.assign({"id": id, "type": type, "legacyPath": "Server/ServerConnectionInterface"}, extra);
	const serverSchema = {"schemaVersion": 1, "parameters": [{"id": "Server", "type": "group", "parameters": [
		element("Host", "text", {"default": "localhost", "legacyElement": "Host"}),
		element("HttpPort", "integer", {"default": 7788, "min": 1, "max": 65535, "legacyElement": "Interfaces/Interface[Protocol=http]", "legacyAttribute": "Port"}),
		element("WebSocketPort", "integer", {"default": 8788, "min": 1, "max": 65535, "legacyElement": "Interfaces/Interface[Protocol=websocket]", "legacyAttribute": "Port"})
	]}]};
	const legacy = (inner) => '<?xml version="1.0"?><Acf><Parameters><Parameter Id="Server"><Parameters>'
			+ '<Parameter Id="ServerConnectionInterface">' + inner + '</Parameter></Parameters></Parameter></Parameters></Acf>';

	// The text of an element, the attribute of the element with the condition, whatever the order of the elements
	const loaded = result("load", serverSchema, {"legacyText": legacy('<Host>srv &amp; co</Host><ConnectionFlags>default</ConnectionFlags>'
			+ '<Interfaces><Interface Protocol="websocket" Port="9001"/><Interface Protocol="http" Port="9000"/></Interfaces><Paths/>')});
	assert.equal(loaded.source, "legacy");
	assert.deepEqual(loaded.values.Server, {"Host": "srv & co", "HttpPort": 9000, "WebSocketPort": 9001});
	assert.deepEqual(loaded.warnings, []);

	// No element of this protocol there: the default
	const withoutWebSocket = result("load", serverSchema, {"legacyText": legacy('<Host>srv</Host><Interfaces><Interface Protocol="http" Port="9000"/></Interfaces>')});
	assert.deepEqual(withoutWebSocket.values.Server, {"Host": "srv", "HttpPort": 9000, "WebSocketPort": 8788});

	// An element in a nested parameter is not the element of this parameter
	const nested = result("load", serverSchema, {"legacyText": legacy('<Parameters><Parameter Id="Other"><Host>other</Host></Parameter></Parameters>')});
	assert.equal(nested.values.Server.Host, "localhost");

	// A port out of the range: refused with a warning, the default is used
	const outOfRange = result("load", serverSchema, {"legacyText": legacy('<Interfaces><Interface Protocol="http" Port="70000"/></Interfaces>')});
	assert.equal(outOfRange.values.Server.HttpPort, 7788);
	assert.equal(outOfRange.warnings.length, 1);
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

// Paths

const backupFolder = {
	"id": "BackupFolder",
	"name": "Backup folder",
	"type": "path",
	"pathType": "directory",
	"default": "Puma\\Puma Server\\Backups",
	"legacyPath": "Backup/BackupFolder"
};

const dataLocation = "C:/Users/Public/ImagingTools";
const legacyFolder = "C:/Users/Public/ImagingTools/Puma/Puma Server";

function withPath(changes){
	return {"schemaVersion": 1, "parameters": [{"id": "Backup", "type": "group", "parameters": [Object.assign({}, backupFolder, changes)]}]};
}

function setPath(changes, value, args){
	return invoke("setValue", withPath(changes), Object.assign({"values": {}, "path": "Backup/BackupFolder", "value": value}, args));
}

function legacyPathText(value){
	return `<?xml version="1.0"?><Acf><Parameters><Parameter Id="Backup"><Parameters><Parameter Id="BackupFolder" Path="${value}"/></Parameters></Parameter></Parameters></Acf>`;
}

test("a path keeps its default relative to the settings location, with /", () => {
	const loaded = result("load", withPath({}), {});
	assert.equal(loaded.values.Backup.BackupFolder, "Puma/Puma Server/Backups");
	assert.equal(result("parameterInfo", withPath({}), {"path": "Backup/BackupFolder"}).default, "Puma/Puma Server/Backups");
});

test("a path in the settings location is kept relative to it, also given absolute in another case", () => {
	const cases = [
		["Puma/./Puma Server//Backups/", "Puma/Puma Server/Backups"],
		["Puma/Other/../Puma Server/Backups", "Puma/Puma Server/Backups"],
		["c:\\users\\public\\imagingtools\\Puma\\Backups", "Puma/Backups"],
		["C:/Users/Public/ImagingTools", "."]
	];
	for (const [value, expected] of cases){
		const answer = setPath({}, value, {"dataLocation": dataLocation});
		assert.equal(answer.successful, true, answer.message);
		assert.equal(answer.result.Backup.BackupFolder, expected, value);
	}
});

test("a path out of the settings location needs allowAbsolute, a network path allowNetwork", () => {
	const refused = [
		[{}, "D:/Backups", /is out of the settings location/],
		[{}, "../Backups", /is out of the settings location/],
		[{}, "C:/Users/Public/ImagingToolsOther/Backups", /is out of the settings location/],
		[{"allowAbsolute": true}, "\\\\server\\share\\Backups", /is a network path, it is not allowed/],
		[{"allowAbsolute": true}, "\\\\server", /is not a complete network path/],
		[{"allowAbsolute": true}, "C:Backups", /is relative to the current folder of the drive C:/],
		[{"allowAbsolute": true}, "C:/../Backups", /leads out of the root C:\//],
		[{}, "Back|ups", /has a character not allowed in a path/],
		[{}, "  ", /no path is given/],
		[{}, 5, /is not a path/]
	];
	for (const [changes, value, expression] of refused){
		const answer = setPath(changes, value, {"dataLocation": dataLocation});
		assert.equal(answer.successful, false, String(value));
		assert.match(answer.message, expression);
	}

	const allowed = [
		[{"allowAbsolute": true}, "d:\\Backups\\", "D:/Backups"],
		[{"allowAbsolute": true}, "../Backups", "C:/Users/Public/Backups"],
		[{"allowNetwork": true}, "\\\\server\\share\\Backups", "//server/share/Backups"],
		[{"allowEmpty": true}, " ", ""]
	];
	for (const [changes, value, expected] of allowed){
		const answer = setPath(changes, value, {"dataLocation": dataLocation});
		assert.equal(answer.successful, true, answer.message);
		assert.equal(answer.result.Backup.BackupFolder, expected, value);
	}
});

test("paths without a drive are compared with their case", () => {
	const location = {"dataLocation": "/var/lib/imagingtools"};
	assert.equal(setPath({}, "/var/lib/imagingtools/Puma/Backups", location).result.Backup.BackupFolder, "Puma/Backups");
	assert.equal(setPath({}, "/VAR/lib/imagingtools/Puma/Backups", location).successful, false);
	assert.equal(setPath({"allowAbsolute": true}, "/srv/backups/", location).result.Backup.BackupFolder, "/srv/backups");
});

test("the settings file keeps the path; a path not allowed there gives the default with a warning", () => {
	const fileText = (value) => JSON.stringify({"formatVersion": 1, "values": {"Backup": {"BackupFolder": value}}});

	const kept = result("load", withPath({}), {"fileText": fileText("Backups/Daily"), "dataLocation": dataLocation});
	assert.equal(kept.values.Backup.BackupFolder, "Backups/Daily");
	assert.equal(kept.warnings.length, 0);

	const absolute = result("load", withPath({}), {"fileText": fileText("C:/Users/Public/ImagingTools/Backups"), "dataLocation": dataLocation});
	assert.equal(absolute.values.Backup.BackupFolder, "Backups");

	const refused = result("load", withPath({}), {"fileText": fileText("D:/Backups"), "dataLocation": dataLocation});
	assert.equal(refused.values.Backup.BackupFolder, "Puma/Puma Server/Backups");
	assert.equal(refused.warnings.length, 1);
	assert.match(refused.warnings[0], /^Backup\/BackupFolder: 'D:\/Backups' is out of the settings location, the default is used$/);
});

test("a relative path of the legacy settings is relative to their folder", () => {
	const args = {"dataLocation": dataLocation, "legacyFolder": legacyFolder};

	const relative = result("load", withPath({}), Object.assign({"legacyText": legacyPathText("../../Backups")}, args));
	assert.equal(relative.source, "legacy");
	assert.equal(relative.values.Backup.BackupFolder, "Backups");

	// As ACF stored it relative to the temporary folder of the user, of the same depth
	const viaRoot = result("load", withPath({}), Object.assign({"legacyText": legacyPathText("../../../../Public/ImagingTools/Logs")}, args));
	assert.equal(viaRoot.values.Backup.BackupFolder, "Logs");

	const absolute = result("load", withPath({}), Object.assign({"legacyText": legacyPathText("C:\\Users\\Public\\ImagingTools\\Puma\\Backups")}, args));
	assert.equal(absolute.values.Backup.BackupFolder, "Puma/Backups");

	const empty = result("load", withPath({}), Object.assign({"legacyText": legacyPathText("")}, args));
	assert.equal(empty.values.Backup.BackupFolder, "Puma/Puma Server/Backups");
	assert.equal(empty.warnings.length, 0);

	const outside = result("load", withPath({}), Object.assign({"legacyText": legacyPathText("D:/Backups")}, args));
	assert.equal(outside.values.Backup.BackupFolder, "Puma/Puma Server/Backups");
	assert.match(outside.warnings[0], /is out of the settings location in the legacy settings, the default is used/);

	const unknownFolder = result("load", withPath({}), {"legacyText": legacyPathText("../../Backups"), "dataLocation": dataLocation});
	assert.equal(unknownFolder.values.Backup.BackupFolder, "Puma/Puma Server/Backups");
	assert.match(unknownFolder.warnings[0], /is relative to the unknown folder of the legacy settings/);

	const otherAttribute = result("load", withPath({"legacyAttribute": "Folder"}), Object.assign({"legacyText": legacyPathText("x\" Folder=\"Backups/Other")}, args));
	assert.equal(otherAttribute.values.Backup.BackupFolder, "Puma/Puma Server/Backups/Other");
});

test("the representation is a FileNameParam with the absolute path", () => {
	const values = {"Backup": {"BackupFolder": "Backups"}};
	const data = (representation) => JSON.parse(JSON.parse(representation.parameters[0].data).parameters[0].data);

	const representation = result("toRepresentation", withPath({}), {"values": values, "dataLocation": dataLocation});
	const parameter = JSON.parse(representation.parameters[0].data).parameters[0];
	assert.equal(parameter.typeId, "FileNameParam");
	assert.deepEqual(data(representation), {"__typename": "FileNameParam", "path": "C:/Users/Public/ImagingTools/Backups", "pathType": 2});

	// Without the settings location: as the settings file keeps it
	assert.equal(data(result("toRepresentation", withPath({"pathType": "file"}), {"values": values})).path, "Backups");
	assert.equal(data(result("toRepresentation", withPath({"pathType": "file"}), {"values": values})).pathType, 1);
	assert.equal(data(result("toRepresentation", withPath({"allowAbsolute": true}), {"values": {"Backup": {"BackupFolder": "D:/Backups"}}, "dataLocation": dataLocation})).path, "D:/Backups");
});

test("applyRepresentation takes the path of the FileNameParam", () => {
	const representation = (value) => ({"__typename": "ParamsSet", "parameters": [{
		"id": "Backup", "typeId": "ParamsSet",
		"data": JSON.stringify({"__typename": "ParamsSet", "parameters": [{"id": "BackupFolder", "typeId": "FileNameParam", "data": JSON.stringify({"__typename": "FileNameParam", "path": value, "pathType": 2})}]})
	}]});

	const applied = result("applyRepresentation", withPath({}), {"values": {}, "representation": representation("C:/Users/Public/ImagingTools/Backups/Daily"), "dataLocation": dataLocation});
	assert.equal(applied.values.Backup.BackupFolder, "Backups/Daily");

	const refused = invoke("applyRepresentation", withPath({}), {"values": {}, "representation": representation("D:/Backups"), "dataLocation": dataLocation});
	assert.equal(refused.successful, false);
	assert.match(refused.message, /^Backup folder: 'D:\/Backups' is out of the settings location$/);
});

test("describe refuses a path of an unknown type or with a default not allowed", () => {
	assert.equal(result("describe", withPath({})).parametersCount, 1);
	assert.equal(result("describe", withPath({"default": "D:/Backups", "allowAbsolute": true})).parametersCount, 1);
	assert.equal(result("describe", withPath({"default": undefined, "allowEmpty": true})).parametersCount, 1);

	const cases = [
		[withPath({"pathType": "url"}), /has the path type 'url', not file or directory/],
		[withPath({"default": "D:/Backups"}), /the default of the path 'Backup\/BackupFolder' is not allowed: 'D:\/Backups' is out of the settings location/],
		[withPath({"default": undefined}), /the default of the path 'Backup\/BackupFolder' is not allowed: no path is given/],
		[withPath({"default": "../Backups", "allowAbsolute": true}), /is out of the settings location/]
	];
	for (const [badSchema, expression] of cases){
		const refused = invoke("describe", badSchema);
		assert.equal(refused.successful, false);
		assert.match(refused.message, expression);
	}
});

test("a parameter missing in the settings file is taken from the legacy settings once", () => {
	const twoParameters = {"schemaVersion": 1, "parameters": [
		{"id": "Log", "type": "group", "parameters": [tracingLevel]},
		{"id": "Backup", "type": "group", "parameters": [backupFolder]}
	]};
	const fileText = JSON.stringify({"formatVersion": 1, "values": {"Log": {"TracingLevel": "details"}}});
	const legacy = `<?xml version="1.0"?><Acf><Parameters><Parameter Id="Log"><Parameters><Parameter Id="TracingLevel" TracingLevel="1"/></Parameters></Parameter>`
				+ `<Parameter Id="Backup"><Parameters><Parameter Id="BackupFolder" Path="../Backups"/></Parameters></Parameter></Parameters></Acf>`;
	const args = {"dataLocation": dataLocation, "legacyFolder": legacyFolder};

	// Without the legacy settings: the parameter has its default, the host is told to read them
	const first = result("load", twoParameters, Object.assign({"fileText": fileText}, args));
	assert.equal(first.source, "file");
	assert.deepEqual(first.legacyMissing, ["Backup/BackupFolder"]);
	assert.deepEqual(first.legacyAdded, []);
	assert.equal(first.values.Backup.BackupFolder, "Puma/Puma Server/Backups");

	// With them: the missing parameter only; the value of the settings file is kept
	const second = result("load", twoParameters, Object.assign({"fileText": fileText, "legacyText": legacy}, args));
	assert.equal(second.source, "file");
	assert.deepEqual(second.legacyMissing, []);
	assert.deepEqual(second.legacyAdded, ["Backup/BackupFolder"]);
	assert.equal(second.values.Log.TracingLevel, "details");
	assert.equal(second.values.Backup.BackupFolder, "Puma/Backups");

	// Not in the legacy settings either: the default, added all the same, so that the file holds it
	const notThere = result("load", twoParameters, Object.assign({"fileText": fileText, "legacyText": legacyText('TracingLevel="0"')}, args));
	assert.deepEqual(notThere.legacyAdded, ["Backup/BackupFolder"]);
	assert.equal(notThere.values.Backup.BackupFolder, "Puma/Puma Server/Backups");

	// Written: nothing is missing any more
	const written = result("serialize", twoParameters, {"values": second.values});
	const third = result("load", twoParameters, Object.assign({"fileText": written}, args));
	assert.deepEqual(third.legacyMissing, []);
	assert.equal(third.values.Backup.BackupFolder, "Puma/Backups");
});

test("a parameter without a legacy path is not looked for in the legacy settings", () => {
	const fileText = JSON.stringify({"formatVersion": 1, "values": {}});
	const loaded = result("load", withPath({"legacyPath": undefined}), {"fileText": fileText, "dataLocation": dataLocation});
	assert.deepEqual(loaded.legacyMissing, []);
});

// Schedules

const scheduler = {
	"id": "SchedulerParams",
	"name": "Scheduler",
	"type": "schedule",
	"default": {"startTime": "2020-01-01T04:00", "interval": 86400},
	"legacyPath": "Backup/SchedulerParams"
};

function withSchedule(changes){
	return {"schemaVersion": 1, "parameters": [{"id": "Backup", "type": "group", "parameters": [Object.assign({}, scheduler, changes)]}]};
}

function setSchedule(changes, value){
	return invoke("setValue", withSchedule(changes), {"values": {}, "path": "Backup/SchedulerParams", "value": value});
}

function legacyScheduleText(attributes){
	return `<?xml version="1.0"?><Acf><Parameters><Parameter Id="Backup"><Parameters><Parameter Id="SchedulerParams" ${attributes}/></Parameters></Parameter></Parameters></Acf>`;
}

test("a schedule keeps its default", () => {
	const loaded = result("load", withSchedule({}), {});
	assert.deepEqual(loaded.values.Backup.SchedulerParams, {"startTime": "2020-01-01T04:00", "interval": 86400});

	const withoutDefault = result("load", withSchedule({"default": undefined}), {});
	assert.deepEqual(withoutDefault.values.Backup.SchedulerParams, {"startTime": "", "interval": 0});
});

test("the legacy settings give the schedule of imtapp::CSchedulerParams", () => {
	const loaded = result("load", withSchedule({}), {"legacyText": legacyScheduleText('Interval="604800" StartTime="15-03-2021 02:30"')});
	assert.equal(loaded.source, "legacy");
	assert.deepEqual(loaded.warnings, []);
	assert.deepEqual(loaded.values.Backup.SchedulerParams, {"startTime": "2021-03-15T02:30", "interval": 604800});

	// Not a time: the default with a warning
	const wrong = result("load", withSchedule({}), {"legacyText": legacyScheduleText('Interval="3600" StartTime="2021"')});
	assert.equal(wrong.warnings.length, 1);
	assert.match(wrong.warnings[0], /in the legacy settings, the default is used/);
	assert.deepEqual(wrong.values.Backup.SchedulerParams, {"startTime": "2020-01-01T04:00", "interval": 86400});
});

test("setValue takes both forms of the start time and keeps yyyy-MM-ddTHH:mm", () => {
	const value = {"Backup": {"SchedulerParams": {"startTime": "2000-01-01T05:15", "interval": 0}}};
	assert.deepEqual(result("setValue", withSchedule({}), {"values": {}, "path": "Backup/SchedulerParams", "value": {"startTime": "01-01-2000 05:15", "interval": 0}}), value);
	assert.deepEqual(result("setValue", withSchedule({}), {"values": {}, "path": "Backup/SchedulerParams", "value": {"startTime": "2000-01-01T05:15", "interval": "0"}}), value);
});

test("setValue refuses an interval without a start time, a negative or too long interval and an invalid time", () => {
	assert.match(setSchedule({}, {"startTime": "", "interval": 3600}).message, /needs a start time/);
	assert.match(setSchedule({}, {"startTime": "2000-01-01T05:15", "interval": -1}).message, /is negative/);
	assert.match(setSchedule({}, {"startTime": "2000-01-01T05:15", "interval": 1.5}).message, /is not an integer/);
	assert.match(setSchedule({"maxInterval": 86400}, {"startTime": "2000-01-01T05:15", "interval": 604800}).message, /greater than the maximal interval 86400/);
	assert.match(setSchedule({}, {"startTime": "29-02-2021 05:15", "interval": 0}).message, /is neither/);
	assert.match(setSchedule({}, {"startTime": "2000-01-01T24:00", "interval": 0}).message, /is neither/);
	assert.match(setSchedule({}, "2000-01-01T05:15").message, /is not a schedule/);

	// Off without a start time; a leap day
	assert.equal(setSchedule({}, {"startTime": "", "interval": 0}).successful, true);
	assert.equal(setSchedule({}, {"startTime": "29-02-2024 05:15", "interval": 0}).successful, true);
});

test("the representation is a SchedulerParam with the start time as dd-MM-yyyy HH:mm, applied back", () => {
	const values = {"Backup": {"SchedulerParams": {"startTime": "2021-03-15T02:30", "interval": 604800}}};
	const representation = result("toRepresentation", withSchedule({}), {"values": values});
	const group = JSON.parse(representation.parameters[0].data);
	assert.equal(group.parameters[0].typeId, "SchedulerParam");
	assert.deepEqual(JSON.parse(group.parameters[0].data), {"__typename": "SchedulerParam", "interval": 604800, "startTime": "15-03-2021 02:30"});

	const changed = {"parameters": [{"id": "Backup", "data": JSON.stringify({"parameters": [
		{"id": "SchedulerParams", "data": JSON.stringify({"startTime": "01-01-2000 06:00", "interval": 2592000})}
	]})}]};
	const applied = result("applyRepresentation", withSchedule({}), {"values": values, "representation": changed});
	assert.deepEqual(applied.values.Backup.SchedulerParams, {"startTime": "2000-01-01T06:00", "interval": 2592000});

	// Refused: nothing is changed
	const refused = {"parameters": [{"id": "Backup", "data": JSON.stringify({"parameters": [
		{"id": "SchedulerParams", "data": JSON.stringify({"startTime": "", "interval": 3600})}
	]})}]};
	const answer = invoke("applyRepresentation", withSchedule({}), {"values": values, "representation": refused});
	assert.equal(answer.successful, false);
	assert.match(answer.message, /Scheduler: a schedule with an interval needs a start time/);
});

test("describe refuses a schedule with a default not allowed or a wrong maximal interval", () => {
	assert.match(invoke("describe", withSchedule({"default": {"startTime": "", "interval": 5}}), {}).message, /the default of the schedule 'Backup\/SchedulerParams' is not allowed/);
	assert.match(invoke("describe", withSchedule({"maxInterval": -1}), {}).message, /the maximal interval '-1'/);
	assert.equal(invoke("describe", withSchedule({"maxInterval": 604800}), {}).successful, true);
});

// A running application is restarted only for a changed parameter it takes at its start (Agentino)
const restartSchema = {
	"schemaVersion": 1,
	"parameters": [
		{"id": "Server", "name": "Server", "type": "group", "parameters": [
			{"id": "HttpPort", "name": "HTTP port", "type": "integer", "default": 7788, "min": 1, "max": 65535},
			{"id": "Threads", "name": "Threads", "type": "integer", "default": 4, "min": 1, "max": 64, "restart": true},
			{"id": "Password", "name": "Password", "type": "password", "secret": "ServerPassword", "restart": true}
		]}
	]
};

function serverRepresentation(parameters){
	return {"parameters": [{"id": "Server", "typeId": "ParamsSet", "data": JSON.stringify({"parameters": parameters})}]};
}

test("applyRepresentation gives the changed parameters and those needing a restart", () => {
	const values = {"Server": {"HttpPort": 7790, "Threads": 4}};

	const port = result("applyRepresentation", restartSchema, {"values": values, "representation": serverRepresentation([
		{"id": "HttpPort", "data": JSON.stringify({"value": 7791})}
	])});
	assert.deepEqual(port.changed, ["Server/HttpPort"]);
	assert.deepEqual(port.restart, []);

	const threads = result("applyRepresentation", restartSchema, {"values": values, "representation": serverRepresentation([
		{"id": "HttpPort", "data": JSON.stringify({"value": 7790})},
		{"id": "Threads", "data": JSON.stringify({"value": 8})}
	])});
	assert.deepEqual(threads.changed, ["Server/Threads"]);
	assert.deepEqual(threads.restart, ["Server/Threads"]);
});

test("a value equal to the current one or to the default of a missing one is no change", () => {
	const same = result("applyRepresentation", restartSchema, {"values": {}, "representation": serverRepresentation([
		{"id": "Threads", "data": JSON.stringify({"value": 4})}
	])});
	assert.deepEqual(same.changed, []);
	assert.deepEqual(same.restart, []);
});

test("a new secret is a change, an empty one is not", () => {
	const secret = result("applyRepresentation", restartSchema, {"values": {}, "representation": serverRepresentation([
		{"id": "Password", "data": JSON.stringify({"text": "new"})}
	])});
	assert.deepEqual(secret.restart, ["Server/Password"]);

	const empty = result("applyRepresentation", restartSchema, {"values": {}, "representation": serverRepresentation([
		{"id": "Password", "data": JSON.stringify({"text": ""})}
	])});
	assert.deepEqual(empty.changed, []);
});

test("a schedule in another order of its keys is no change", () => {
	const values = {"Backup": {"SchedulerParams": {"startTime": "2021-03-15T02:30", "interval": 604800}}};
	const representation = {"parameters": [{"id": "Backup", "data": JSON.stringify({"parameters": [
		{"id": "SchedulerParams", "data": JSON.stringify({"interval": 604800, "startTime": "15-03-2021 02:30"})}
	]})}]};
	assert.deepEqual(result("applyRepresentation", withSchedule({}), {"values": values, "representation": representation}).changed, []);
});

test("describe refuses a restart that is not true or false", () => {
	assert.match(invoke("describe", withEnum({"restart": "yes"}), {}).message, /the parameter 'TracingLevel' has the restart 'yes'/);
	assert.equal(invoke("describe", withEnum({"restart": true}), {}).successful, true);
});

// Defaults changed in a new version of the schema (replacesDefaults)

const sessionLifetime = {
	"id": "SessionLifetime",
	"name": "Session lifetime (s)",
	"type": "integer",
	"default": 28800,
	"min": 60,
	"max": 31536000,
	"replacesDefaults": [86400],
	"legacyPath": "Sessions/SessionLifetime"
};

function withSessions(...nodes){
	return {"schemaVersion": 1, "parameters": [{"id": "Sessions", "type": "group", "parameters": nodes}]};
}

function sessionsFile(values){
	return JSON.stringify({"formatVersion": 1, "values": {"Sessions": values}});
}

test("a value equal to a former default gets the current default, other values are kept", () => {
	const accessTokenLifetime = {"id": "AccessTokenLifetime", "type": "integer", "default": 3600, "replacesDefaults": [1800]};
	const sessions = withSessions(sessionLifetime, accessTokenLifetime);

	const former = result("load", sessions, {"fileText": sessionsFile({"SessionLifetime": 86400, "AccessTokenLifetime": 1800})});
	assert.equal(former.source, "file");
	assert.deepEqual(former.values.Sessions, {"SessionLifetime": 28800, "AccessTokenLifetime": 3600});
	assert.deepEqual(former.defaultsReplaced, ["Sessions/SessionLifetime", "Sessions/AccessTokenLifetime"]);
	assert.deepEqual(former.warnings, []);

	// Changed by the user: kept
	const changed = result("load", sessions, {"fileText": sessionsFile({"SessionLifetime": 7200, "AccessTokenLifetime": 3600})});
	assert.deepEqual(changed.values.Sessions, {"SessionLifetime": 7200, "AccessTokenLifetime": 3600});
	assert.deepEqual(changed.defaultsReplaced, []);

	// Written with the new defaults: nothing is replaced any more
	const written = result("serialize", sessions, {"values": former.values});
	const again = result("load", sessions, {"fileText": written});
	assert.deepEqual(again.values.Sessions, former.values.Sessions);
	assert.deepEqual(again.defaultsReplaced, []);
});

test("without a settings file nothing is replaced: the defaults are the current ones", () => {
	const loaded = result("load", withSessions(sessionLifetime), {});
	assert.equal(loaded.source, "defaults");
	assert.equal(loaded.values.Sessions.SessionLifetime, 28800);
	assert.deepEqual(loaded.defaultsReplaced, []);
});

test("a value of the legacy settings equal to a former default gets the current default", () => {
	const legacy = `<?xml version="1.0"?><Acf><Parameters><Parameter Id="Sessions"><Parameters><Parameter Id="SessionLifetime" Value="86400"/></Parameters></Parameter></Parameters></Acf>`;

	// All the settings from the legacy file
	const all = result("load", withSessions(sessionLifetime), {"legacyText": legacy});
	assert.equal(all.source, "legacy");
	assert.equal(all.values.Sessions.SessionLifetime, 28800);
	assert.deepEqual(all.defaultsReplaced, ["Sessions/SessionLifetime"]);

	// A parameter missing in the settings file, taken from the legacy file
	const missing = result("load", withSessions(sessionLifetime), {"fileText": sessionsFile({}), "legacyText": legacy});
	assert.deepEqual(missing.legacyAdded, ["Sessions/SessionLifetime"]);
	assert.deepEqual(missing.defaultsReplaced, ["Sessions/SessionLifetime"]);
	assert.equal(missing.values.Sessions.SessionLifetime, 28800);
});

test("former defaults are compared as the settings file keeps the values", () => {
	// A schedule with the start time in the other form and another order of its keys
	const schedule = withSchedule({
		"default": {"startTime": "2020-01-01T02:00", "interval": 604800},
		"replacesDefaults": [{"interval": 86400, "startTime": "01-01-2020 04:00"}]
	});
	const scheduleFile = JSON.stringify({"formatVersion": 1, "values": {"Backup": {"SchedulerParams": {"startTime": "2020-01-01T04:00", "interval": 86400}}}});
	const loadedSchedule = result("load", schedule, {"fileText": scheduleFile});
	assert.deepEqual(loadedSchedule.values.Backup.SchedulerParams, {"startTime": "2020-01-01T02:00", "interval": 604800});
	assert.deepEqual(loadedSchedule.defaultsReplaced, ["Backup/SchedulerParams"]);

	// A path with \ and a trailing / against the path kept relative to the settings location
	const folder = withPath({"default": "Puma/Backups", "replacesDefaults": ["Puma\\Puma Server\\Backups\\"]});
	const folderFile = JSON.stringify({"formatVersion": 1, "values": {"Backup": {"BackupFolder": "Puma/Puma Server/Backups"}}});
	const loadedFolder = result("load", folder, {"fileText": folderFile, "dataLocation": dataLocation});
	assert.equal(loadedFolder.values.Backup.BackupFolder, "Puma/Backups");
	assert.deepEqual(loadedFolder.defaultsReplaced, ["Backup/BackupFolder"]);

	// An enum by its option ID
	const level = withEnum({"default": "operations", "replacesDefaults": ["off"]});
	const loadedLevel = result("load", level, {"fileText": JSON.stringify({"formatVersion": 1, "values": {"TracingLevel": "off"}})});
	assert.equal(loadedLevel.values.TracingLevel, "operations");
	assert.deepEqual(loadedLevel.defaultsReplaced, ["TracingLevel"]);
});

test("describe refuses replacesDefaults that is no list of former values of the type", () => {
	const describeSessions = (changes) => invoke("describe", withSessions(Object.assign({}, sessionLifetime, changes)), {});

	assert.equal(describeSessions({}).successful, true);
	assert.match(describeSessions({"replacesDefaults": 86400}).message, /the replacesDefaults of 'Sessions\/SessionLifetime' is not a list of values/);
	assert.match(describeSessions({"replacesDefaults": []}).message, /is not a list of values/);
	assert.match(describeSessions({"replacesDefaults": ["86400"]}).message, /the former default "86400" of 'Sessions\/SessionLifetime' is not an integer/);
	assert.match(describeSessions({"replacesDefaults": [86400, 28800]}).message, /the former default 28800 of 'Sessions\/SessionLifetime' is its current default/);

	// Out of the current limits: allowed, the settings file may still keep it
	assert.equal(describeSessions({"replacesDefaults": [10]}).successful, true);

	// The current default in another form
	const schedule = withSchedule({"replacesDefaults": [{"startTime": "01-01-2020 04:00", "interval": 86400}]});
	assert.match(invoke("describe", schedule, {}).message, /is its current default/);
	assert.match(invoke("describe", withSchedule({"replacesDefaults": [86400]}), {}).message, /is not a schedule/);
	assert.match(invoke("describe", withEnum({"replacesDefaults": [1]}), {}).message, /is not a text/);

	// A password is not kept in the settings file
	const password = {"schemaVersion": 1, "secretStore": {"storeFile": "Secrets/secrets.json", "masterKeyFile": "Keys/master.key"},
				"parameters": [{"id": "Password", "type": "password", "secret": "Password", "replacesDefaults": [""]}]};
	assert.match(invoke("describe", password, {}).message, /the parameter 'Password' has replacesDefaults: a password is not kept in the settings file/);
});

const sslSchema = {
	"schemaVersion": 1,
	"file": "Settings.json",
	"parameters": [
		{"id": "SslConfiguration", "name": "SSL Configuration", "type": "group", "parameters": [
			{"id": "EnableSsl", "name": "Enable SSL", "type": "boolean", "default": false},
			{"id": "LocalCert", "name": "Local Certificate", "type": "group", "parameters": [
				{"id": "FilePath", "name": "File path", "type": "path", "default": "", "allowEmpty": true, "allowAbsolute": true,
					"requiredWhen": "SslConfiguration/EnableSsl"}
			]},
			{"id": "PrivateKey", "name": "Private Key", "type": "group", "parameters": [
				{"id": "FilePath", "name": "File path", "type": "path", "default": "", "allowEmpty": true, "allowAbsolute": true,
					"requiredWhen": "SslConfiguration/EnableSsl"}
			]},
			{"id": "Note", "name": "Note", "type": "text", "default": ""}
		]}
	]
};

// The representation of the SSL group with the given parameters: {"EnableSsl": true, "LocalCert": "C:/cert.pem", "Note": "x"}
function sslRepresentation(changes){
	const group = (parameters) => ({"__typename": "ParamsSet", "parameters": parameters});
	const parameter = (id, typeId, data) => ({"id": id, "typeId": typeId, "data": JSON.stringify(data)});
	const parameters = [];
	if (changes.EnableSsl !== undefined){
		parameters.push(parameter("EnableSsl", "EnableableParam", {"value": changes.EnableSsl}));
	}
	for (const id of ["LocalCert", "PrivateKey"]){
		if (changes[id] !== undefined){
			parameters.push(parameter(id, "ParamsSet", group([parameter("FilePath", "FileNameParam", {"path": changes[id]})])));
		}
	}
	if (changes.Note !== undefined){
		parameters.push(parameter("Note", "TextParam", {"text": changes.Note}));
	}

	return group([parameter("SslConfiguration", "ParamsSet", group(parameters))]);
}

function sslValues(enabled, cert, key){
	return {"SslConfiguration": {"EnableSsl": enabled, "LocalCert": {"FilePath": cert}, "PrivateKey": {"FilePath": key}, "Note": ""}};
}

test("SSL cannot be switched on without the certificate and the key", () => {
	const refused = invoke("applyRepresentation", sslSchema, {"values": sslValues(false, "", ""), "representation": sslRepresentation({"EnableSsl": true})});
	assert.equal(refused.successful, false);
	assert.equal(refused.message, "Local Certificate / File path: needed while 'Enable SSL' is on; Private Key / File path: needed while 'Enable SSL' is on");

	const withCertificateOnly = invoke("applyRepresentation", sslSchema,
				{"values": sslValues(false, "", ""), "representation": sslRepresentation({"EnableSsl": true, "LocalCert": "C:/ssl/cert.pem"})});
	assert.equal(withCertificateOnly.successful, false);
	assert.equal(withCertificateOnly.message, "Private Key / File path: needed while 'Enable SSL' is on");

	const applied = result("applyRepresentation", sslSchema, {"values": sslValues(false, "", ""),
				"representation": sslRepresentation({"EnableSsl": true, "LocalCert": "C:/ssl/cert.pem", "PrivateKey": "C:/ssl/key.pem"})});
	assert.deepEqual(applied.values, sslValues(true, "C:/ssl/cert.pem", "C:/ssl/key.pem"));

	// Off, the files may be empty
	const off = result("applyRepresentation", sslSchema, {"values": sslValues(true, "C:/ssl/cert.pem", "C:/ssl/key.pem"),
				"representation": sslRepresentation({"EnableSsl": false, "LocalCert": "", "PrivateKey": ""})});
	assert.deepEqual(off.values, sslValues(false, "", ""));
});

test("the certificate of SSL that is on cannot be removed", () => {
	const refused = invoke("applyRepresentation", sslSchema, {"values": sslValues(true, "C:/ssl/cert.pem", "C:/ssl/key.pem"),
				"representation": sslRepresentation({"LocalCert": "  "})});
	assert.equal(refused.successful, false);
	assert.equal(refused.message, "Local Certificate / File path: needed while 'Enable SSL' is on");
});

test("settings already lacking a required value can still be changed elsewhere", () => {
	const applied = result("applyRepresentation", sslSchema, {"values": sslValues(true, "", ""), "representation": sslRepresentation({"Note": "changed"})});
	assert.equal(applied.values.SslConfiguration.Note, "changed");
	assert.deepEqual(applied.changed, ["SslConfiguration/Note"]);

	// Giving one of them is no new lack
	const certificate = result("applyRepresentation", sslSchema, {"values": sslValues(true, "", ""), "representation": sslRepresentation({"LocalCert": "C:/ssl/cert.pem"})});
	assert.equal(certificate.values.SslConfiguration.LocalCert.FilePath, "C:/ssl/cert.pem");
});

test("settings read lacking a required value are kept with a warning", () => {
	const fileText = JSON.stringify({"formatVersion": 1, "values": sslValues(true, "C:/ssl/cert.pem", "")});
	const loaded = result("load", sslSchema, {"fileText": fileText});
	assert.deepEqual(loaded.values, sslValues(true, "C:/ssl/cert.pem", ""));
	assert.deepEqual(loaded.warnings, ["SslConfiguration/PrivateKey/FilePath: empty while SslConfiguration/EnableSsl is on"]);

	assert.deepEqual(result("load", sslSchema, {"fileText": JSON.stringify({"formatVersion": 1, "values": sslValues(false, "", "")})}).warnings, []);
	assert.deepEqual(result("load", sslSchema, {}).warnings, []);
});

test("describe refuses a requiredWhen that is no boolean parameter or not on a text or a path", () => {
	const withRequired = (requiredWhen, type) => {
		const changed = JSON.parse(JSON.stringify(sslSchema));
		const note = changed.parameters[0].parameters[3];
		note.requiredWhen = requiredWhen;
		if (type !== undefined){
			note.type = type;
			note.default = type === "integer" ? 0 : note.default;
		}

		return invoke("describe", changed, {});
	};

	assert.equal(withRequired("SslConfiguration/EnableSsl").successful, true);
	assert.match(withRequired("SslConfiguration/Enable").message, /the requiredWhen of 'SslConfiguration\/Note' is not the path of a boolean parameter: "SslConfiguration\/Enable"/);
	assert.match(withRequired("SslConfiguration/LocalCert/FilePath").message, /is not the path of a boolean parameter/);
	assert.match(withRequired(true).message, /is not the path of a boolean parameter: true/);
	assert.match(withRequired("SslConfiguration/EnableSsl", "integer").message, /the parameter 'SslConfiguration\/Note' has requiredWhen: only a text or a path can be required/);
});

test("describe refuses a tree of nodes the hosts cannot work with", () => {
	const describeNodes = (parameters, extra) => invoke("describe", Object.assign({"schemaVersion": 1, "parameters": parameters}, extra || {}), {});
	const group = (parameters) => ({"id": "Group", "name": "Group", "type": "group", "parameters": parameters});

	assert.equal(describeNodes([group([{"id": "Port", "type": "integer", "min": 1, "max": 65535, "default": 80}])]).successful, true);
	assert.equal(describeNodes([group([])]).successful, true);

	assert.match(describeNodes([group([{"id": "Color", "type": "colour"}])]).message, /the type 'colour' of 'Group\/Color' is not supported/);
	assert.match(describeNodes([group([{"id": "Color"}])]).message, /the type 'undefined' of 'Group\/Color' is not supported/);
	assert.match(describeNodes([group([{"type": "text"}])]).message, /the parameter 1 of 'Group' has no ID or one with "\/": undefined/);
	assert.match(describeNodes([{"id": "A/B", "type": "text"}]).message, /the parameter 1 of the schema has no ID or one with "\/": "A\/B"/);
	assert.match(describeNodes([group([{"id": "Name", "type": "text"}, {"id": "Name", "type": "integer"}])]).message, /there are two parameters 'Group\/Name'/);
	assert.match(describeNodes([{"id": "Group", "type": "group"}]).message, /the parameters of the group 'Group' are not a list/);
	assert.match(describeNodes({"id": "Group"}).message, /the parameters of the schema are not a list/);
	assert.match(describeNodes([group(["text"])]).message, /the parameter 1 of 'Group' is not an object/);

	assert.match(describeNodes([{"id": "Port", "type": "integer", "default": "80"}]).message, /the default of the integer 'Port' is not an integer: "80"/);
	assert.match(describeNodes([{"id": "Port", "type": "integer", "min": 1.5}]).message, /the min of the integer 'Port' is not an integer: 1.5/);
	assert.match(describeNodes([{"id": "Port", "type": "integer", "min": 10, "max": 1}]).message, /the integer 'Port' has the minimum 10 above its maximum 1/);
	assert.match(describeNodes([{"id": "Port", "type": "integer", "min": 1, "max": 10, "default": 80}]).message, /the default 80 of the integer 'Port' is out of its limits/);
	assert.match(describeNodes([{"id": "On", "type": "boolean", "default": "true"}]).message, /the default of the boolean 'On' is not true or false: "true"/);
	assert.match(describeNodes([{"id": "Name", "type": "text", "default": 5}]).message, /the default of the text 'Name' is not a text: 5/);

	// A password needs its secret and the secret store of the schema
	const store = {"secretStore": {"storeFile": "Secrets/secrets.json", "masterKeyFile": "Keys/master.key"}};
	assert.equal(describeNodes([group([{"id": "Password", "type": "password", "secret": "group/password"}])], store).successful, true);
	assert.match(describeNodes([{"id": "Password", "type": "password"}], store).message, /the password 'Password' has no secret/);
	assert.match(describeNodes([group([{"id": "Password", "type": "password", "secret": "group/password"}])]).message,
				/the schema has passwords, but no secretStore with storeFile and masterKeyFile/);
	assert.match(describeNodes([{"id": "Password", "type": "password", "secret": "password"}], {"secretStore": {"storeFile": "Secrets/secrets.json"}}).message,
				/no secretStore with storeFile and masterKeyFile/);
});
