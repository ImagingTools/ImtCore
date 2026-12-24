// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
//
// Settings of an application described by a schema (settings/schema.json in <binary>.settingsResources.zip).
// One implementation for every program working with the settings: the application itself (imtsettings,
// QJSEngine), its configurator and Agentino. They all run this file from the settings resources of the
// application, so the settings file is always read and written by the code of the version of the application.
//
// Plain ECMAScript, no QML and no host objects: the hosts read and write the files and the secrets.
//
// Schema:
//	{
//		"schemaVersion": 1,
//		"file": "<relative path of the settings file>",
//		"legacyFile": "<relative path of the ACF settings file the values are taken from once>",
//		"secretStore": {"storeFile": "<relative path>", "masterKeyFile": "<relative path>"},
//		"parameters": [<node>, ...]
//	}
//	The paths are relative to the settings location of the application (e.g. its company data folder).
//	Node: {"id", "name", "description", "type", ...}
//		group:		"parameters": [<node>, ...]
//		integer:	"default", "min", "max"
//		boolean:	"default"
//		text:		"default"
//		enum:		"options": [{"id", "name", "description", "value"}, ...], "default": "<option id>"; the settings
//					file keeps the option ID, "value" is for the adapters of the application (e.g. a tracing level)
//		password:	"secret": name of the secret in the secret store; never in the settings file
//		path:		"pathType": "file" (default) or "directory", "default", "allowEmpty", "allowAbsolute" (a path out
//					of the settings location), "allowNetwork" (a network path \\server\share); the settings file keeps
//					a path in the settings location relative to it, any other path absolute, both with "/"
//		schedule:	"default": {"startTime", "interval"}, "maxInterval"; the settings file keeps
//					{"startTime": "yyyy-MM-ddTHH:mm" or "", "interval": <seconds, 0: off>}; a schedule with an
//					interval needs a start time. The GUI and the ACF settings give the start time as "dd-MM-yyyy HH:mm"
//		Any value node: "legacyPath": "<Id>/<Id>/..." of the parameter in the ACF settings file, "legacyAttribute":
//		its attribute there when it is not the usual one (Text or Value, IsEnabled, Path; a schedule has StartTime and
//		Interval); for an enum the attribute holds the option ID or the "value" of an option; a relative path there is
//		relative to the folder of that file. "legacyElement": an element inside the parameter there holding the value,
//		"<Name>/<Name>..." with a condition on an attribute of the last one, e.g. "Host" (its text) or
//		"Interfaces/Interface[Protocol=http]" with "legacyAttribute": "Port". "restart": true when the application takes a
//		new value only when it is started again (e.g. it reads it once at its start): a running application is
//		restarted for it (Agentino)
//		"replacesDefaults": [<value>, ...]: defaults of earlier versions of the schema. The settings file keeps every
//		value, also a default nobody changed, so a new default would not reach the installed applications: a value
//		equal to one of these is taken as the old default and replaced by the current one when the settings are
//		read (the host writes the settings file then). Not for a password; none of them may be the current default
//		"requiredWhen": "<Id>/<Id>/...": a text or a path that must not be empty while this boolean parameter is on
//		(e.g. the certificate of a server while its SSL is on). A change of the settings (applyRepresentation) that
//		leaves it empty is refused, unless it was empty before; settings read that way give a warning
//
// Settings file: {"formatVersion": 1, "values": {"<group id>": {"<parameter id>": <value>, ...}, ...}}
//
// The hosts call invoke(functionName, schemaText, argumentsText) and get the JSON text
// {"successful": true, "result": ...} or {"successful": false, "message": "..."}.
// The arguments of every call can give "dataLocation", the absolute settings location of the application, and
// "legacyFolder", the absolute folder of its ACF settings file: the paths are resolved by them.

var SettingsModel = (function(){
	"use strict";

	var formatVersion = 1;

	// Values of the schema nodes

	function isGroup(node){
		return node.type === "group";
	}

	function forEachValueNode(nodes, prefix, callback){
		for (var index = 0; index < nodes.length; ++index){
			var node = nodes[index];
			var path = prefix === "" ? node.id : prefix + "/" + node.id;
			if (isGroup(node)){
				forEachValueNode(node.parameters || [], path, callback);
			}
			else{
				callback(node, path);
			}
		}
	}

	function findNode(schema, path){
		var ids = path.split("/");
		var nodes = schema.parameters || [];
		var node = null;
		for (var index = 0; index < ids.length; ++index){
			node = null;
			for (var nodeIndex = 0; nodeIndex < nodes.length; ++nodeIndex){
				if (nodes[nodeIndex].id === ids[index]){
					node = nodes[nodeIndex];
					break;
				}
			}

			if (node === null){
				return null;
			}

			nodes = node.parameters || [];
		}

		return node;
	}

	// Whether the value is kept in the settings file (a password is kept in the secret store)
	function isStored(node){
		return node.type !== "password";
	}

	// Index of the option of an enum node; -1 if there is none of this ID
	function findOption(node, id){
		var options = node.options || [];
		for (var index = 0; index < options.length; ++index){
			if (options[index].id === id){
				return index;
			}
		}

		return -1;
	}

	// Paths: "/" as separator, as the hosts (Qt) give and take them

	// {"kind": "relative" | "absolute" | "network", "root": ..., "segments": [...]} or {"error": "..."}; the segments
	// without "." and resolved "..": a relative path keeps the ".." leading out of its folder
	function parsePath(text){
		var path = String(text).replace(/\\/g, "/");
		var kind = "relative";
		var root = "";
		var rest = path;
		if (/^\/\//.test(path)){
			var names = path.replace(/^\/+/, "").split("/");
			if (names.length < 2 || names[0] === "" || names[1] === ""){
				return {"error": "is not a complete network path (\\\\server\\share)"};
			}

			kind = "network";
			root = "//" + names[0] + "/" + names[1];
			rest = names.slice(2).join("/");
		}
		else if (/^[A-Za-z]:/.test(path)){
			if (path.length > 2 && path.charAt(2) !== "/"){
				return {"error": "is relative to the current folder of the drive " + path.substring(0, 2)};
			}

			kind = "absolute";
			root = path.charAt(0).toUpperCase() + ":";
			rest = path.substring(2);
		}
		else if (path.charAt(0) === "/"){
			kind = "absolute";
		}

		var segments = [];
		var parts = rest.split("/");
		for (var index = 0; index < parts.length; ++index){
			var part = parts[index];
			if (part === "" || part === "."){
				continue;
			}

			if (/[\u0000-\u001f<>:"|?*]/.test(part)){
				return {"error": "has a character not allowed in a path"};
			}

			if (part === ".."){
				if (segments.length > 0 && segments[segments.length - 1] !== ".."){
					segments.pop();
					continue;
				}

				if (kind !== "relative"){
					return {"error": "leads out of the root " + (root === "" ? "/" : root + "/")};
				}
			}

			segments.push(part);
		}

		return {"kind": kind, "root": root, "segments": segments};
	}

	function formatPath(parsed){
		if (parsed.kind === "relative"){
			return parsed.segments.length > 0 ? parsed.segments.join("/") : ".";
		}

		if (parsed.kind === "network"){
			return parsed.segments.length > 0 ? parsed.root + "/" + parsed.segments.join("/") : parsed.root;
		}

		return parsed.root + "/" + parsed.segments.join("/");
	}

	// The absolute path of a relative one in the folder; null without a valid absolute folder
	function resolvePath(parsed, folder){
		var base = (typeof folder === "string" && folder !== "") ? parsePath(folder) : null;
		if (base === null || base.error !== undefined || base.kind === "relative"){
			return null;
		}

		var segments = base.segments.slice();
		for (var index = 0; index < parsed.segments.length; ++index){
			if (parsed.segments[index] !== ".."){
				segments.push(parsed.segments[index]);
			}
			else if (segments.length > 0){
				segments.pop();
			}
			else{
				return {"error": "leads out of the root " + (base.root === "" ? "/" : base.root + "/")};
			}
		}

		return {"kind": base.kind, "root": base.root, "segments": segments};
	}

	// The path relative to the folder if it is in the folder; else null. Paths on Windows drives and network paths
	// are compared ignoring the case
	function relativePath(parsed, folder){
		var base = (typeof folder === "string" && folder !== "") ? parsePath(folder) : null;
		if (base === null || base.error !== undefined || base.kind !== parsed.kind || base.segments.length > parsed.segments.length){
			return null;
		}

		var ignoreCase = parsed.root !== "";
		function same(first, second){
			return ignoreCase ? first.toLowerCase() === second.toLowerCase() : first === second;
		}

		if (!same(base.root, parsed.root)){
			return null;
		}

		for (var index = 0; index < base.segments.length; ++index){
			if (!same(base.segments[index], parsed.segments[index])){
				return null;
			}
		}

		return {"kind": "relative", "root": "", "segments": parsed.segments.slice(base.segments.length)};
	}

	// The value of a path node as the settings file keeps it: {"value": ...} or {"error": "..."}
	function checkPath(node, value, locations){
		if (typeof value !== "string"){
			return {"error": "the value is not a path"};
		}

		var text = value.trim();
		if (text === ""){
			return node.allowEmpty === true ? {"value": ""} : {"error": "no path is given"};
		}

		var parsed = parsePath(text);
		if (parsed.error !== undefined){
			return {"error": "'" + value + "' " + parsed.error};
		}

		var dataLocation = locations ? locations.dataLocation : undefined;
		if (parsed.kind === "relative"){
			if (parsed.segments[0] !== ".."){
				return {"value": formatPath(parsed)};
			}

			// Out of the settings location: allowed as an absolute path only
			var resolved = resolvePath(parsed, dataLocation);
			if (resolved === null || resolved.error !== undefined || node.allowAbsolute !== true){
				return {"error": "'" + value + "' is out of the settings location"};
			}

			parsed = resolved;
		}

		var inLocation = relativePath(parsed, dataLocation);
		if (inLocation !== null){
			return {"value": formatPath(inLocation)};
		}

		if (parsed.kind === "network"){
			if (node.allowNetwork !== true){
				return {"error": "'" + value + "' is a network path, it is not allowed"};
			}
		}
		else if (node.allowAbsolute !== true){
			return {"error": "'" + value + "' is out of the settings location"};
		}

		return {"value": formatPath(parsed)};
	}

	// Schedules: a start time and an interval in seconds (imtapp::ISchedulerParams)

	function twoDigits(number){
		return (number < 10 ? "0" : "") + number;
	}

	// {"year", "month", "day", "hour", "minute"} of "yyyy-MM-ddTHH:mm" (the settings file) or "dd-MM-yyyy HH:mm"
	// (the GUI and the ACF settings); null if the text is neither or no valid time
	function parseStartTime(text){
		var match = /^(\d{4})-(\d{2})-(\d{2})T(\d{2}):(\d{2})$/.exec(text);
		var time = null;
		if (match !== null){
			time = {"year": Number(match[1]), "month": Number(match[2]), "day": Number(match[3]), "hour": Number(match[4]), "minute": Number(match[5])};
		}
		else{
			match = /^(\d{2})-(\d{2})-(\d{4}) (\d{2}):(\d{2})$/.exec(text);
			if (match === null){
				return null;
			}

			time = {"year": Number(match[3]), "month": Number(match[2]), "day": Number(match[1]), "hour": Number(match[4]), "minute": Number(match[5])};
		}

		var daysInMonth = new Date(Date.UTC(time.year, time.month, 0)).getUTCDate();
		if (time.year < 1 || time.month < 1 || time.month > 12 || time.day < 1 || time.day > daysInMonth || time.hour > 23 || time.minute > 59){
			return null;
		}

		return time;
	}

	function formatStartTime(time, forGui){
		var year = String(time.year);
		while (year.length < 4){
			year = "0" + year;
		}

		var clock = twoDigits(time.hour) + ":" + twoDigits(time.minute);
		if (forGui){
			return twoDigits(time.day) + "-" + twoDigits(time.month) + "-" + year + " " + clock;
		}

		return year + "-" + twoDigits(time.month) + "-" + twoDigits(time.day) + "T" + clock;
	}

	// The value of a schedule node as the settings file keeps it: {"value": ...} or {"error": "..."}
	function checkSchedule(node, value){
		if (value === null || typeof value !== "object" || Array.isArray(value)){
			return {"error": "the value is not a schedule"};
		}

		var interval = typeof value.interval === "string" ? Number(value.interval.trim()) : value.interval;
		if (typeof interval !== "number" || !isFinite(interval) || Math.round(interval) !== interval){
			return {"error": "the interval '" + value.interval + "' is not an integer"};
		}

		if (interval < 0){
			return {"error": "the interval " + interval + " is negative"};
		}

		if (node.maxInterval !== undefined && interval > node.maxInterval){
			return {"error": "the interval " + interval + " is greater than the maximal interval " + node.maxInterval};
		}

		var startTime = value.startTime === undefined || value.startTime === null ? "" : value.startTime;
		if (typeof startTime !== "string"){
			return {"error": "the start time is not a text"};
		}

		startTime = startTime.trim();
		if (startTime === ""){
			if (interval > 0){
				return {"error": "a schedule with an interval needs a start time"};
			}

			return {"value": {"startTime": "", "interval": interval}};
		}

		var time = parseStartTime(startTime);
		if (time === null){
			return {"error": "the start time '" + startTime + "' is neither yyyy-MM-ddTHH:mm nor dd-MM-yyyy HH:mm"};
		}

		return {"value": {"startTime": formatStartTime(time, false), "interval": interval}};
	}

	// The start time of a schedule of the settings file as the GUI shows it
	function guiStartTime(startTime){
		var time = typeof startTime === "string" ? parseStartTime(startTime) : null;

		return time !== null ? formatStartTime(time, true) : "";
	}

	// The absolute path of a value of the settings file in the settings location; the value without it
	function absolutePath(value, dataLocation){
		if (typeof value !== "string" || value === ""){
			return "";
		}

		var parsed = parsePath(value);
		if (parsed.error !== undefined || parsed.kind !== "relative"){
			return value;
		}

		var resolved = resolvePath(parsed, dataLocation);

		return (resolved === null || resolved.error !== undefined) ? value : formatPath(resolved);
	}

	function defaultValue(node){
		switch (node.type){
		case "integer":
			return node.default !== undefined ? node.default : (node.min !== undefined ? node.min : 0);
		case "boolean":
			return node.default === true;
		case "text":
			return node.default !== undefined ? String(node.default) : "";
		case "enum":
			if (findOption(node, node.default) >= 0){
				return node.default;
			}

			return (node.options && node.options.length > 0) ? node.options[0].id : undefined;
		case "path": {
			// describe() has checked it; relative to the settings location or absolute, so no location is needed
			var checked = checkPath(node, node.default !== undefined ? node.default : "", null);

			return checked.error === undefined ? checked.value : "";
		}
		case "schedule": {
			// describe() has checked it
			var schedule = checkSchedule(node, node.default !== undefined ? node.default : {"startTime": "", "interval": 0});

			return schedule.error === undefined ? schedule.value : {"startTime": "", "interval": 0};
		}
		default:
			return undefined;
		}
	}

	function getAt(values, path){
		var ids = path.split("/");
		var current = values;
		for (var index = 0; index < ids.length; ++index){
			if (current === null || typeof current !== "object" || !(ids[index] in current)){
				return undefined;
			}

			current = current[ids[index]];
		}

		return current;
	}

	function setAt(values, path, value){
		var ids = path.split("/");
		var current = values;
		for (var index = 0; index < ids.length - 1; ++index){
			if (current[ids[index]] === null || typeof current[ids[index]] !== "object"){
				current[ids[index]] = {};
			}

			current = current[ids[index]];
		}

		current[ids[ids.length - 1]] = value;
	}

	// The value converted to the type of the node: {"value": ...} or {"error": "..."}; locations: the arguments of
	// the call with "dataLocation"
	function checkValue(node, value, locations){
		switch (node.type){
		case "integer": {
			var number = typeof value === "string" ? Number(value.trim()) : value;
			if (typeof number !== "number" || !isFinite(number) || Math.round(number) !== number){
				return {"error": "'" + value + "' is not an integer"};
			}

			if ((node.min !== undefined && number < node.min) || (node.max !== undefined && number > node.max)){
				return {"error": number + " is out of the allowed limits " + node.min + "..." + node.max};
			}

			return {"value": number};
		}

		case "boolean":
			if (typeof value === "boolean"){
				return {"value": value};
			}

			if (value === "true" || value === "false"){
				return {"value": value === "true"};
			}

			return {"error": "'" + value + "' is not a boolean"};

		case "text":
		case "password":
			if (typeof value !== "string"){
				return {"error": "the value is not a text"};
			}

			return {"value": value};

		case "enum": {
			if (typeof value === "string" && findOption(node, value) >= 0){
				return {"value": value};
			}

			var ids = [];
			var options = node.options || [];
			for (var index = 0; index < options.length; ++index){
				ids.push(options[index].id);
			}

			return {"error": "'" + value + "' is none of the options " + ids.join(", ")};
		}

		case "path":
			return checkPath(node, value, locations);

		case "schedule":
			return checkSchedule(node, value);

		default:
			return {"error": "the type '" + node.type + "' is not supported"};
		}
	}

	function copyObject(object){
		return JSON.parse(JSON.stringify(object));
	}

	// Settings file of the ACF serialization (the settings of the application before the schema)

	function decodeXml(text){
		return text.replace(/&(lt|gt|quot|apos|amp|#(\d+)|#x([0-9a-fA-F]+));/g, function(match, name, decimal, hex){
			switch (name){
			case "lt": return "<";
			case "gt": return ">";
			case "quot": return "\"";
			case "apos": return "'";
			case "amp": return "&";
			default: return String.fromCharCode(decimal !== undefined ? parseInt(decimal, 10) : parseInt(hex, 16));
			}
		});
	}

	// The <Parameter Id="..."> elements by their path of IDs: {"attributes": {...}, "elements": [{"path", "attributes",
	// "text"}, ...]}, the elements inside a parameter (not in a parameter of it) with their path of names from it
	function readLegacyParameters(text){
		var parameters = {};
		var stack = [];
		var tagExpression = /<(\/?)([A-Za-z_][\w.\-]*)((?:\s+[^\s=\/>]+\s*=\s*(?:"[^"]*"|'[^']*'))*)\s*(\/?)>/g;
		var match;
		while ((match = tagExpression.exec(text)) !== null){
			var isClosing = match[1] === "/";
			var name = match[2];
			if (isClosing){
				if (stack.length > 0){
					var closed = stack.pop();
					// The text of an element without elements in it
					if (closed.record !== undefined && !closed.hasChildren){
						closed.record.text = decodeXml(text.slice(closed.contentStart, match.index)).trim();
					}
				}

				continue;
			}

			if (stack.length > 0){
				stack[stack.length - 1].hasChildren = true;
			}

			var attributes = {};
			var attributeExpression = /([^\s=\/>]+)\s*=\s*(?:"([^"]*)"|'([^']*)')/g;
			var attributeMatch;
			while ((attributeMatch = attributeExpression.exec(match[3])) !== null){
				attributes[attributeMatch[1]] = decodeXml(attributeMatch[2] !== undefined ? attributeMatch[2] : attributeMatch[3]);
			}

			var element = {"name": name, "id": name === "Parameter" ? (attributes.Id || "") : null, "contentStart": tagExpression.lastIndex};
			if (element.id !== null){
				var ids = [];
				for (var index = 0; index < stack.length; ++index){
					if (stack[index].id !== null){
						ids.push(stack[index].id);
					}
				}

				ids.push(element.id);
				element.parameter = {"attributes": attributes, "elements": []};
				parameters[ids.join("/")] = element.parameter;
			}
			else{
				// An element of the nearest parameter, e.g. <Host> or <Interfaces><Interface .../>
				var names = [name];
				for (var level = stack.length - 1; level >= 0; --level){
					if (stack[level].parameter !== undefined){
						element.record = {"path": names.join("/"), "attributes": attributes, "text": ""};
						stack[level].parameter.elements.push(element.record);
						break;
					}

					names.unshift(stack[level].name);
				}
			}

			if (match[4] !== "/"){
				stack.push(element);
			}
		}

		return parameters;
	}

	// The element of a legacy parameter given by "legacyElement"; null if there is none
	function findLegacyElement(parameter, specification){
		var condition = /^(.*)\[([^=\]]+)=([^\]]*)\]$/.exec(specification);
		var path = condition !== null ? condition[1] : specification;
		for (var index = 0; index < parameter.elements.length; ++index){
			var element = parameter.elements[index];
			if (element.path === path && (condition === null || element.attributes[condition[2]] === condition[3])){
				return element;
			}
		}

		return null;
	}

	function legacyValue(node, attributes){
		if (node.legacyAttribute !== undefined && node.type !== "schedule"){
			var legacy = attributes[node.legacyAttribute];
			if (legacy === undefined || node.type !== "enum"){
				return legacy;
			}

			// The option of this ID, else of this value (e.g. a tracing level); else the text, refused as no option
			if (findOption(node, legacy) >= 0){
				return legacy;
			}

			var options = node.options || [];
			for (var index = 0; index < options.length; ++index){
				if (options[index].value !== undefined && String(options[index].value) === legacy){
					return options[index].id;
				}
			}

			return legacy;
		}

		switch (node.type){
		case "integer":
		case "text":
			return attributes.Text !== undefined ? attributes.Text : attributes.Value;
		case "boolean":
			return attributes.IsEnabled;
		case "path":
			return attributes.Path;
		case "schedule":
			// imtapp::CSchedulerParams
			if (attributes.Interval === undefined && attributes.StartTime === undefined){
				return undefined;
			}

			return {"startTime": attributes.StartTime !== undefined ? attributes.StartTime : "", "interval": attributes.Interval !== undefined ? attributes.Interval : 0};
		default:
			return undefined;
		}
	}

	// Loading and saving

	// The value of the node in the legacy settings put into the values; false if there is none or it is refused
	function takeLegacyValue(node, path, legacyParameters, args, values, warnings){
		var parameter = legacyParameters[node.legacyPath];
		if (parameter === undefined){
			return false;
		}

		var legacy;
		if (node.legacyElement !== undefined){
			var element = findLegacyElement(parameter, node.legacyElement);
			if (element === null){
				return false;
			}

			legacy = node.legacyAttribute !== undefined ? legacyValue(node, element.attributes) : element.text;
		}
		else{
			legacy = legacyValue(node, parameter.attributes);
		}
		if (legacy === undefined){
			return false;
		}

		if (node.type === "path"){
			// No path there: the default
			if (legacy.trim() === ""){
				return false;
			}

			// ACF keeps a relative path relative to the folder of its settings file
			var parsed = parsePath(legacy);
			if (parsed.error === undefined && parsed.kind === "relative"){
				var resolved = resolvePath(parsed, args.legacyFolder);
				if (resolved === null){
					warnings.push(path + ": '" + legacy + "' is relative to the unknown folder of the legacy settings, the default is used");

					return false;
				}

				if (resolved.error === undefined){
					legacy = formatPath(resolved);
				}
			}
		}

		var checked = checkValue(node, legacy, args);
		if (checked.error !== undefined){
			warnings.push(path + ": " + checked.error + " in the legacy settings, the default is used");

			return false;
		}

		setAt(values, path, checked.value);

		return true;
	}

	// The values of the settings file, else of the legacy settings, else the defaults. A parameter with a legacy path
	// missing in the settings file (e.g. new in this version of the schema) is taken from the legacy settings too:
	// without legacyText its path is in "legacyMissing" (the host reads the legacy settings then and calls again),
	// with it in "legacyAdded" (the host writes the settings file then, so that it holds the parameter). A value equal
	// to a former default of its parameter (replacesDefaults) is replaced by the current default; its path is in
	// "defaultsReplaced" (the host writes the settings file then)
	function load(schema, args){
		var values = {};
		var warnings = [];
		var source = "defaults";
		var legacyMissing = [];
		var legacyAdded = [];

		forEachValueNode(schema.parameters || [], "", function(node, path){
			if (isStored(node)){
				setAt(values, path, defaultValue(node));
			}
		});

		var fileText = args.fileText || "";
		var legacyText = args.legacyText || "";
		var legacyParameters = legacyText.trim() !== "" ? readLegacyParameters(legacyText) : null;
		if (fileText.trim() !== ""){
			var document;
			try {
				document = JSON.parse(fileText);
			}
			catch (error){
				throw new Error("the settings file is not valid JSON: " + error.message);
			}

			if (document === null || typeof document !== "object"){
				throw new Error("the settings file is not a JSON object");
			}

			if (typeof document.formatVersion !== "number" || document.formatVersion > formatVersion){
				throw new Error("the settings file has the format version " + document.formatVersion + ", this version reads up to " + formatVersion);
			}

			// Older format versions are converted here, step by step

			source = "file";
			forEachValueNode(schema.parameters || [], "", function(node, path){
				if (!isStored(node)){
					return;
				}

				var stored = getAt(document.values || {}, path);
				if (stored === undefined){
					if (node.legacyPath !== undefined){
						if (legacyParameters === null){
							legacyMissing.push(path);
						}
						else{
							takeLegacyValue(node, path, legacyParameters, args, values, warnings);
							legacyAdded.push(path);
						}
					}

					return;
				}

				var checked = checkValue(node, stored, args);
				if (checked.error !== undefined){
					warnings.push(path + ": " + checked.error + ", the default is used");
				}
				else{
					setAt(values, path, checked.value);
				}
			});
		}
		else if (legacyParameters !== null){
			source = "legacy";
			forEachValueNode(schema.parameters || [], "", function(node, path){
				if (isStored(node) && node.legacyPath !== undefined){
					takeLegacyValue(node, path, legacyParameters, args, values, warnings);
				}
			});
		}

		var defaultsReplaced = source !== "defaults" ? replaceFormerDefaults(schema, values, args) : [];

		// Kept as they are: the file may be changed in steps (e.g. by the configurator), the application knows what it lacks
		var missing = missingRequired(schema, values);
		for (var missingIndex = 0; missingIndex < missing.length; ++missingIndex){
			warnings.push(missing[missingIndex] + ": empty while " + findNode(schema, missing[missingIndex]).requiredWhen + " is on");
		}

		return {
			"values": values,
			"source": source,
			"warnings": warnings,
			"legacyMissing": legacyMissing,
			"legacyAdded": legacyAdded,
			"defaultsReplaced": defaultsReplaced
		};
	}

	// The paths of the texts and paths that are empty while the boolean parameter of their requiredWhen is on
	function missingRequired(schema, values){
		var missing = [];
		forEachValueNode(schema.parameters || [], "", function(node, path){
			if (typeof node.requiredWhen !== "string"){
				return;
			}

			// describe() has checked that it is a boolean parameter
			var flagNode = findNode(schema, node.requiredWhen);
			if (flagNode === null || flagNode.type !== "boolean"){
				return;
			}

			var flag = getAt(values, node.requiredWhen);
			if ((flag === undefined ? defaultValue(flagNode) : flag) !== true){
				return;
			}

			var value = getAt(values, path);
			if (value === undefined){
				value = defaultValue(node);
			}

			if (typeof value !== "string" || value.trim() === ""){
				missing.push(path);
			}
		});

		return missing;
	}

	// "Local Certificate / File path" of the path "SslConfiguration/LocalCert/FilePath": the names below the top group
	function nodeTitle(schema, path){
		var ids = path.split("/");
		var names = [];
		for (var index = 1; index <= ids.length; ++index){
			var node = findNode(schema, ids.slice(0, index).join("/"));
			if (node !== null && (index > 1 || ids.length === 1)){
				names.push(node.name || node.id);
			}
		}

		return names.join(" / ");
	}

	function requiredMessage(schema, path){
		var node = findNode(schema, path);

		return nodeTitle(schema, path) + ": needed while '" + nodeTitle(schema, node.requiredWhen) + "' is on";
	}

	// The values equal to a former default of their parameter (replacesDefaults) get the current default; the paths
	// of the replaced ones. Both are compared as the settings file keeps them (e.g. a path relative to the settings
	// location, a start time as yyyy-MM-ddTHH:mm)
	function replaceFormerDefaults(schema, values, args){
		var replaced = [];
		forEachValueNode(schema.parameters || [], "", function(node, path){
			if (!isStored(node) || !Array.isArray(node.replacesDefaults)){
				return;
			}

			var value = getAt(values, path);
			for (var index = 0; index < node.replacesDefaults.length; ++index){
				var former = checkValue(node, node.replacesDefaults[index], args);
				if (former.error === undefined && isSameValue(former.value, value)){
					setAt(values, path, defaultValue(node));
					replaced.push(path);

					return;
				}
			}
		});

		return replaced;
	}

	function serialize(schema, args){
		var stored = {};
		forEachValueNode(schema.parameters || [], "", function(node, path){
			if (!isStored(node)){
				return;
			}

			var value = getAt(args.values || {}, path);
			setAt(stored, path, value !== undefined ? value : defaultValue(node));
		});

		return JSON.stringify({"formatVersion": formatVersion, "values": stored}, null, "\t") + "\n";
	}

	function setValue(schema, args){
		var node = findNode(schema, args.path || "");
		if (node === null || isGroup(node)){
			throw new Error("there is no parameter '" + args.path + "'");
		}

		if (!isStored(node)){
			throw new Error("'" + args.path + "' is not kept in the settings file");
		}

		var checked = checkValue(node, args.value, args);
		if (checked.error !== undefined){
			throw new Error((node.name || args.path) + ": " + checked.error);
		}

		var values = copyObject(args.values || {});
		setAt(values, args.path, checked.value);

		return values;
	}

	function parameterInfo(schema, args){
		var node = findNode(schema, args.path || "");
		if (node === null){
			throw new Error("there is no parameter '" + args.path + "'");
		}

		var info = copyObject(node);
		delete info.parameters;
		var value = defaultValue(node);
		if (value !== undefined){
			info.default = value;
		}

		return info;
	}

	// Representation of the GUI of the settings: the JSON of the representation controllers of ImtCore
	// (imtserverapp, ParamsSet), as the configurator exports it

	function parameterRepresentation(node, data, typeId){
		return {
			"__typename": "Parameter",
			"data": JSON.stringify(data),
			"description": node.description || "",
			"id": node.id,
			"name": node.name || node.id,
			"typeId": typeId
		};
	}

	function nodeRepresentation(node, values, path, locations){
		if (isGroup(node)){
			return parameterRepresentation(node, groupRepresentation(node.parameters || [], values, path, locations), "ParamsSet");
		}

		var value = getAt(values, path);
		if (value === undefined){
			value = defaultValue(node);
		}

		switch (node.type){
		case "integer":
			if (node.min !== undefined && node.max !== undefined){
				return parameterRepresentation(node, {
					"__typename": "ConstrainedIntegerParam",
					"maxValue": {"__typename": "IntegerParam", "value": node.max},
					"minValue": {"__typename": "IntegerParam", "value": node.min},
					"value": value
				}, "ConstrainedIntegerParam");
			}

			return parameterRepresentation(node, {"__typename": "IntegerParam", "value": value}, "IntegerParam");

		case "boolean":
			return parameterRepresentation(node, {"__typename": "EnableableParam", "value": value}, "EnableableParam");

		case "text":
			return parameterRepresentation(node, {"__typename": "TextParam", "text": value}, "TextParam");

		case "enum": {
			var options = [];
			var nodeOptions = node.options || [];
			for (var index = 0; index < nodeOptions.length; ++index){
				options.push({
					"__typename": "Option",
					"description": nodeOptions[index].description || "",
					"enabled": true,
					"id": nodeOptions[index].id,
					"name": nodeOptions[index].name || nodeOptions[index].id
				});
			}

			return parameterRepresentation(node, {
				"__typename": "SelectionParam",
				"constraints": {"__typename": "OptionsList", "options": options},
				"selectedIndex": findOption(node, value)
			}, "SelectionParam");
		}

		case "password":
			// The secret is never shown: an empty text keeps it
			return parameterRepresentation(node, {"__typename": "TextParam", "text": ""}, "PasswordParam");

		case "path":
			// The absolute path, as the configurator gives a FileNameParam; the path types of ACF: 1 file, 2 directory
			return parameterRepresentation(node, {
				"__typename": "FileNameParam",
				"path": absolutePath(value, locations ? locations.dataLocation : undefined),
				"pathType": node.pathType === "directory" ? 2 : 1
			}, "FileNameParam");

		case "schedule":
			// As the representation controller of imtapp::ISchedulerParams gives it
			return parameterRepresentation(node, {
				"__typename": "SchedulerParam",
				"interval": value.interval,
				"startTime": guiStartTime(value.startTime)
			}, "SchedulerParam");

		default:
			throw new Error("the type '" + node.type + "' of '" + path + "' is not supported");
		}
	}

	function groupRepresentation(nodes, values, prefix, locations){
		var parameters = [];
		for (var index = 0; index < nodes.length; ++index){
			var path = prefix === "" ? nodes[index].id : prefix + "/" + nodes[index].id;
			parameters.push(nodeRepresentation(nodes[index], values, path, locations));
		}

		return {"__typename": "ParamsSet", "parameters": parameters};
	}

	function toRepresentation(schema, args){
		return groupRepresentation(schema.parameters || [], args.values || {}, "", args);
	}

	function findRepresentationParameter(representation, id){
		var parameters = (representation && representation.parameters) || [];
		for (var index = 0; index < parameters.length; ++index){
			if (parameters[index].id === id){
				return parameters[index];
			}
		}

		return null;
	}

	function parseData(parameter){
		if (typeof parameter.data === "string"){
			return JSON.parse(parameter.data);
		}

		return parameter.data || {};
	}

	// The same value regardless of the order of the keys (a schedule of the settings file and of the GUI)
	function isSameValue(first, second){
		if (first === second){
			return true;
		}

		if (first === null || second === null || typeof first !== "object" || typeof second !== "object"
					|| Array.isArray(first) !== Array.isArray(second)){
			return false;
		}

		var firstKeys = Object.keys(first);
		if (firstKeys.length !== Object.keys(second).length){
			return false;
		}

		for (var index = 0; index < firstKeys.length; ++index){
			var key = firstKeys[index];
			if (!Object.prototype.hasOwnProperty.call(second, key) || !isSameValue(first[key], second[key])){
				return false;
			}
		}

		return true;
	}

	// Values and secrets of the representation; parameters missing in it are kept. changed: the paths of the values
	// and secrets the representation changes
	function applyGroup(nodes, representation, values, secrets, errors, prefix, locations, changed){
		for (var index = 0; index < nodes.length; ++index){
			var node = nodes[index];
			var path = prefix === "" ? node.id : prefix + "/" + node.id;
			var parameter = findRepresentationParameter(representation, node.id);
			if (parameter === null){
				continue;
			}

			var data;
			try {
				data = parseData(parameter);
			}
			catch (error){
				errors.push((node.name || path) + ": the data are not valid JSON");
				continue;
			}

			if (isGroup(node)){
				applyGroup(node.parameters || [], data, values, secrets, errors, path, locations, changed);
				continue;
			}

			var value = (node.type === "text" || node.type === "password") ? data.text : (node.type === "path" ? data.path : data.value);
			if (node.type === "schedule"){
				value = (data.startTime === undefined && data.interval === undefined) ? undefined : {"startTime": data.startTime, "interval": data.interval};
			}

			if (node.type === "enum"){
				// The index of the option in the representation
				var selectedIndex = data.selectedIndex;
				if (selectedIndex === undefined){
					continue;
				}

				var nodeOptions = node.options || [];
				if (typeof selectedIndex !== "number" || Math.round(selectedIndex) !== selectedIndex || selectedIndex < 0 || selectedIndex >= nodeOptions.length){
					errors.push((node.name || path) + ": no option is selected");
					continue;
				}

				value = nodeOptions[selectedIndex].id;
			}

			if (value === undefined){
				continue;
			}

			if (node.type === "password"){
				// The secret is not read: a new one counts as changed
				if (value !== ""){
					secrets[node.secret] = String(value);
					changed.push(path);
				}

				continue;
			}

			var checked = checkValue(node, value, locations);
			if (checked.error !== undefined){
				errors.push((node.name || path) + ": " + checked.error);
			}
			else{
				var previous = getAt(values, path);
				if (!isSameValue(previous === undefined ? defaultValue(node) : previous, checked.value)){
					changed.push(path);
				}

				setAt(values, path, checked.value);
			}
		}
	}

	function applyRepresentation(schema, args){
		var values = copyObject(args.values || {});
		var secrets = {};
		var errors = [];
		var changed = [];
		applyGroup(schema.parameters || [], args.representation || {}, values, secrets, errors, "", args, changed);

		// A change that leaves a required value empty is refused; one that was empty before does not stop other changes
		if (errors.length === 0){
			var missingBefore = missingRequired(schema, args.values || {});
			var missingAfter = missingRequired(schema, values);
			for (var missingIndex = 0; missingIndex < missingAfter.length; ++missingIndex){
				if (missingBefore.indexOf(missingAfter[missingIndex]) < 0){
					errors.push(requiredMessage(schema, missingAfter[missingIndex]));
				}
			}
		}

		if (errors.length > 0){
			throw new Error(errors.join("; "));
		}

		// The changed parameters the application takes only when it is started again
		var restart = [];
		for (var index = 0; index < changed.length; ++index){
			var node = findNode(schema, changed[index]);
			if (node !== null && node.restart === true){
				restart.push(changed[index]);
			}
		}

		return {"values": values, "secrets": secrets, "changed": changed, "restart": restart};
	}

	// The representation of the schema put into the representation of other settings (e.g. of a configurator):
	// a parameter of the same ID is replaced, a group of the same ID is merged
	function mergeParameters(base, own){
		var merged = copyObject(base || {"__typename": "ParamsSet", "parameters": []});
		merged.parameters = merged.parameters || [];
		var ownParameters = (own && own.parameters) || [];
		for (var index = 0; index < ownParameters.length; ++index){
			var ownParameter = ownParameters[index];
			var position = -1;
			for (var baseIndex = 0; baseIndex < merged.parameters.length; ++baseIndex){
				if (merged.parameters[baseIndex].id === ownParameter.id){
					position = baseIndex;
					break;
				}
			}

			if (position < 0){
				merged.parameters.push(ownParameter);
			}
			else if (ownParameter.typeId === "ParamsSet" && merged.parameters[position].typeId === "ParamsSet"){
				var group = copyObject(merged.parameters[position]);
				group.data = JSON.stringify(mergeParameters(parseData(merged.parameters[position]), parseData(ownParameter)));
				merged.parameters[position] = group;
			}
			else{
				merged.parameters[position] = ownParameter;
			}
		}

		return merged;
	}

	function mergeRepresentation(schema, args){
		return mergeParameters(args.base, toRepresentation(schema, args));
	}

	// The representation without the parameters of the schema, for the other settings; empty groups of the schema
	// are left out
	function removeGroup(nodes, representation){
		var rest = copyObject(representation || {"__typename": "ParamsSet", "parameters": []});
		var parameters = [];
		var restParameters = rest.parameters || [];
		for (var index = 0; index < restParameters.length; ++index){
			var parameter = restParameters[index];
			var node = null;
			for (var nodeIndex = 0; nodeIndex < nodes.length; ++nodeIndex){
				if (nodes[nodeIndex].id === parameter.id){
					node = nodes[nodeIndex];
					break;
				}
			}

			if (node === null){
				parameters.push(parameter);
			}
			else if (isGroup(node) && parameter.typeId === "ParamsSet"){
				var data = removeGroup(node.parameters || [], parseData(parameter));
				if (data.parameters.length > 0){
					var group = copyObject(parameter);
					group.data = JSON.stringify(data);
					parameters.push(group);
				}
			}
		}

		rest.parameters = parameters;

		return rest;
	}

	function removeRepresentation(schema, args){
		return removeGroup(schema.parameters || [], args.representation);
	}

	// replacesDefaults of a value node: a list of values of its type, none of them the current default. A value out of
	// the current limits or options is allowed: the settings file may still keep it
	function checkFormerDefaults(node, path){
		if (!isStored(node)){
			throw new Error("the parameter '" + path + "' has replacesDefaults: a " + node.type + " is not kept in the settings file");
		}

		if (!Array.isArray(node.replacesDefaults) || node.replacesDefaults.length === 0){
			throw new Error("the replacesDefaults of '" + path + "' is not a list of values");
		}

		var current = defaultValue(node);
		for (var index = 0; index < node.replacesDefaults.length; ++index){
			var former = node.replacesDefaults[index];
			var typeError = null;
			switch (node.type){
			case "integer":
				if (typeof former !== "number" || Math.round(former) !== former){
					typeError = "not an integer";
				}
				break;
			case "boolean":
				if (typeof former !== "boolean"){
					typeError = "not a boolean";
				}
				break;
			case "schedule":
				if (former === null || typeof former !== "object" || Array.isArray(former)){
					typeError = "not a schedule {\"startTime\", \"interval\"}";
				}
				break;
			default:
				if (typeof former !== "string"){
					typeError = "not a text";
				}
				break;
			}

			if (typeError !== null){
				throw new Error("the former default " + JSON.stringify(former) + " of '" + path + "' is " + typeError);
			}

			var checked = checkValue(node, former, null);
			if (checked.error === undefined && isSameValue(checked.value, current)){
				throw new Error("the former default " + JSON.stringify(former) + " of '" + path + "' is its current default");
			}
		}
	}

	var nodeTypes = ["group", "integer", "boolean", "text", "enum", "password", "path", "schedule"];

	function isInteger(value){
		return typeof value === "number" && Math.round(value) === value;
	}

	// The tree of the nodes: their IDs and types, and the fields every host relies on. True if there is a password
	function checkStructure(nodes, prefix){
		if (!Array.isArray(nodes)){
			throw new Error((prefix === "" ? "the parameters of the schema" : "the parameters of the group '" + prefix + "'") + " are not a list");
		}

		var hasPassword = false;
		var ids = {};
		for (var index = 0; index < nodes.length; ++index){
			var node = nodes[index];
			if (node === null || typeof node !== "object" || Array.isArray(node)){
				throw new Error("the parameter " + (index + 1) + " of " + (prefix === "" ? "the schema" : "'" + prefix + "'") + " is not an object");
			}

			if (typeof node.id !== "string" || node.id === "" || node.id.indexOf("/") >= 0){
				throw new Error("the parameter " + (index + 1) + " of " + (prefix === "" ? "the schema" : "'" + prefix + "'") + " has no ID or one with \"/\": " + JSON.stringify(node.id));
			}

			var path = prefix === "" ? node.id : prefix + "/" + node.id;
			if (ids.hasOwnProperty(node.id)){
				throw new Error("there are two parameters '" + path + "'");
			}

			ids[node.id] = true;

			if (nodeTypes.indexOf(node.type) < 0){
				throw new Error("the type '" + node.type + "' of '" + path + "' is not supported");
			}

			switch (node.type){
			case "group":
				hasPassword = checkStructure(node.parameters, path) || hasPassword;
				break;
			case "password":
				if (typeof node.secret !== "string" || node.secret === ""){
					throw new Error("the password '" + path + "' has no secret");
				}

				hasPassword = true;
				break;
			case "integer":
				var limits = ["min", "max", "default"];
				for (var limitIndex = 0; limitIndex < limits.length; ++limitIndex){
					var limit = node[limits[limitIndex]];
					if (limit !== undefined && !isInteger(limit)){
						throw new Error("the " + limits[limitIndex] + " of the integer '" + path + "' is not an integer: " + JSON.stringify(limit));
					}
				}

				if (node.min !== undefined && node.max !== undefined && node.min > node.max){
					throw new Error("the integer '" + path + "' has the minimum " + node.min + " above its maximum " + node.max);
				}

				var integerDefault = defaultValue(node);
				if ((node.min !== undefined && integerDefault < node.min) || (node.max !== undefined && integerDefault > node.max)){
					throw new Error("the default " + integerDefault + " of the integer '" + path + "' is out of its limits");
				}
				break;
			case "boolean":
				if (node.default !== undefined && typeof node.default !== "boolean"){
					throw new Error("the default of the boolean '" + path + "' is not true or false: " + JSON.stringify(node.default));
				}
				break;
			case "text":
				if (node.default !== undefined && typeof node.default !== "string"){
					throw new Error("the default of the text '" + path + "' is not a text: " + JSON.stringify(node.default));
				}
				break;
			}
		}

		return hasPassword;
	}

	// Checks the schema when a host loads it, and when the settings resources of an application are built
	function describe(schema){
		var hasPassword = checkStructure(schema.parameters === undefined ? [] : schema.parameters, "");
		var secretStore = schema.secretStore;
		if (hasPassword && (secretStore === null || typeof secretStore !== "object" || typeof secretStore.storeFile !== "string"
					|| secretStore.storeFile === "" || typeof secretStore.masterKeyFile !== "string" || secretStore.masterKeyFile === "")){
			throw new Error("the schema has passwords, but no secretStore with storeFile and masterKeyFile");
		}

		var count = 0;
		forEachValueNode(schema.parameters || [], "", function(node, path){
			++count;

			if (node.restart !== undefined && typeof node.restart !== "boolean"){
				throw new Error("the parameter '" + path + "' has the restart '" + node.restart + "', not true or false");
			}

			if (node.replacesDefaults !== undefined){
				checkFormerDefaults(node, path);
			}

			if (node.requiredWhen !== undefined){
				if (node.type !== "text" && node.type !== "path"){
					throw new Error("the parameter '" + path + "' has requiredWhen: only a text or a path can be required");
				}

				var flagNode = typeof node.requiredWhen === "string" ? findNode(schema, node.requiredWhen) : null;
				if (flagNode === null || flagNode.type !== "boolean"){
					throw new Error("the requiredWhen of '" + path + "' is not the path of a boolean parameter: " + JSON.stringify(node.requiredWhen));
				}
			}

			if (node.type === "enum"){
				var options = node.options || [];
				if (options.length === 0){
					throw new Error("the enum '" + path + "' has no options");
				}

				var ids = {};
				for (var index = 0; index < options.length; ++index){
					if (typeof options[index].id !== "string" || options[index].id === "" || ids.hasOwnProperty(options[index].id)){
						throw new Error("the enum '" + path + "' has an option without an ID or with the ID of another one");
					}

					ids[options[index].id] = true;
				}

				if (node.default !== undefined && !ids.hasOwnProperty(node.default)){
					throw new Error("the default '" + node.default + "' of the enum '" + path + "' is none of its options");
				}
			}

			if (node.type === "path"){
				if (node.pathType !== undefined && node.pathType !== "file" && node.pathType !== "directory"){
					throw new Error("the path '" + path + "' has the path type '" + node.pathType + "', not file or directory");
				}

				// The default is relative to the settings location or absolute: no location is needed
				var checked = checkPath(node, node.default !== undefined ? node.default : "", null);
				if (checked.error !== undefined){
					throw new Error("the default of the path '" + path + "' is not allowed: " + checked.error);
				}
			}

			if (node.type === "schedule"){
				if (node.maxInterval !== undefined && (typeof node.maxInterval !== "number" || Math.round(node.maxInterval) !== node.maxInterval || node.maxInterval < 0)){
					throw new Error("the schedule '" + path + "' has the maximal interval '" + node.maxInterval + "', not a non-negative integer");
				}

				var schedule = checkSchedule(node, node.default !== undefined ? node.default : {"startTime": "", "interval": 0});
				if (schedule.error !== undefined){
					throw new Error("the default of the schedule '" + path + "' is not allowed: " + schedule.error);
				}
			}
		});

		return {"formatVersion": formatVersion, "parametersCount": count};
	}

	var functions = {
		"describe": describe,
		"load": load,
		"serialize": serialize,
		"setValue": setValue,
		"parameterInfo": parameterInfo,
		"toRepresentation": toRepresentation,
		"applyRepresentation": applyRepresentation,
		"mergeRepresentation": mergeRepresentation,
		"removeRepresentation": removeRepresentation
	};

	function invoke(functionName, schemaText, argumentsText){
		try {
			if (!functions.hasOwnProperty(functionName)){
				throw new Error("SettingsModel has no function '" + functionName + "'");
			}

			var schema = JSON.parse(schemaText);
			if (schema.schemaVersion !== 1){
				throw new Error("the schema version " + schema.schemaVersion + " is not supported");
			}

			var args = argumentsText ? JSON.parse(argumentsText) : {};

			return JSON.stringify({"successful": true, "result": functions[functionName](schema, args)});
		}
		catch (error){
			return JSON.stringify({"successful": false, "message": error && error.message ? error.message : String(error)});
		}
	}

	return {
		"formatVersion": formatVersion,
		"invoke": invoke
	};
})();
