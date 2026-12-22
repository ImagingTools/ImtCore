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
//		Any value node: "legacyPath": "<Id>/<Id>/..." of the parameter in the ACF settings file, "legacyAttribute":
//		its attribute there when it is not the usual one (Text or Value, IsEnabled); for an enum the attribute holds
//		the option ID or the "value" of an option
//
// Settings file: {"formatVersion": 1, "values": {"<group id>": {"<parameter id>": <value>, ...}, ...}}
//
// The hosts call invoke(functionName, schemaText, argumentsText) and get the JSON text
// {"successful": true, "result": ...} or {"successful": false, "message": "..."}.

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

	// The value converted to the type of the node: {"value": ...} or {"error": "..."}
	function checkValue(node, value){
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

	// Attributes of the <Parameter Id="..."> elements by their path of IDs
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
					stack.pop();
				}

				continue;
			}

			var attributes = {};
			var attributeExpression = /([^\s=\/>]+)\s*=\s*(?:"([^"]*)"|'([^']*)')/g;
			var attributeMatch;
			while ((attributeMatch = attributeExpression.exec(match[3])) !== null){
				attributes[attributeMatch[1]] = decodeXml(attributeMatch[2] !== undefined ? attributeMatch[2] : attributeMatch[3]);
			}

			var element = {"name": name, "id": name === "Parameter" ? (attributes.Id || "") : null};
			if (element.id !== null){
				var ids = [];
				for (var index = 0; index < stack.length; ++index){
					if (stack[index].id !== null){
						ids.push(stack[index].id);
					}
				}

				ids.push(element.id);
				parameters[ids.join("/")] = attributes;
			}

			if (match[4] !== "/"){
				stack.push(element);
			}
		}

		return parameters;
	}

	function legacyValue(node, attributes){
		if (node.legacyAttribute !== undefined){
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
		default:
			return undefined;
		}
	}

	// Loading and saving

	function load(schema, args){
		var values = {};
		var warnings = [];
		var source = "defaults";

		forEachValueNode(schema.parameters || [], "", function(node, path){
			if (isStored(node)){
				setAt(values, path, defaultValue(node));
			}
		});

		var fileText = args.fileText || "";
		var legacyText = args.legacyText || "";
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
					return;
				}

				var checked = checkValue(node, stored);
				if (checked.error !== undefined){
					warnings.push(path + ": " + checked.error + ", the default is used");
				}
				else{
					setAt(values, path, checked.value);
				}
			});
		}
		else if (legacyText.trim() !== ""){
			source = "legacy";
			var legacyParameters = readLegacyParameters(legacyText);
			forEachValueNode(schema.parameters || [], "", function(node, path){
				if (!isStored(node) || node.legacyPath === undefined){
					return;
				}

				var attributes = legacyParameters[node.legacyPath];
				if (attributes === undefined){
					return;
				}

				var legacy = legacyValue(node, attributes);
				if (legacy === undefined){
					return;
				}

				var checked = checkValue(node, legacy);
				if (checked.error !== undefined){
					warnings.push(path + ": " + checked.error + " in the legacy settings, the default is used");
				}
				else{
					setAt(values, path, checked.value);
				}
			});
		}

		return {"values": values, "source": source, "warnings": warnings};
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

		var checked = checkValue(node, args.value);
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

	function nodeRepresentation(node, values, path){
		if (isGroup(node)){
			return parameterRepresentation(node, groupRepresentation(node.parameters || [], values, path), "ParamsSet");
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

		default:
			throw new Error("the type '" + node.type + "' of '" + path + "' is not supported");
		}
	}

	function groupRepresentation(nodes, values, prefix){
		var parameters = [];
		for (var index = 0; index < nodes.length; ++index){
			var path = prefix === "" ? nodes[index].id : prefix + "/" + nodes[index].id;
			parameters.push(nodeRepresentation(nodes[index], values, path));
		}

		return {"__typename": "ParamsSet", "parameters": parameters};
	}

	function toRepresentation(schema, args){
		return groupRepresentation(schema.parameters || [], args.values || {}, "");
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

	// Values and secrets of the representation; parameters missing in it are kept
	function applyGroup(nodes, representation, values, secrets, errors, prefix){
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
				applyGroup(node.parameters || [], data, values, secrets, errors, path);
				continue;
			}

			var value = (node.type === "text" || node.type === "password") ? data.text : data.value;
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
				if (value !== ""){
					secrets[node.secret] = String(value);
				}

				continue;
			}

			var checked = checkValue(node, value);
			if (checked.error !== undefined){
				errors.push((node.name || path) + ": " + checked.error);
			}
			else{
				setAt(values, path, checked.value);
			}
		}
	}

	function applyRepresentation(schema, args){
		var values = copyObject(args.values || {});
		var secrets = {};
		var errors = [];
		applyGroup(schema.parameters || [], args.representation || {}, values, secrets, errors, "");
		if (errors.length > 0){
			throw new Error(errors.join("; "));
		}

		return {"values": values, "secrets": secrets};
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

	// Checks the schema when a host loads it
	function describe(schema){
		var count = 0;
		forEachValueNode(schema.parameters || [], "", function(node, path){
			++count;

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
