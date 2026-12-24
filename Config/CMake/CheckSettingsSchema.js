// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
//
// node CheckSettingsSchema.js <SettingsModel.js> <schema.json> <source schema> <application>
//
// Checks the schema of the settings resources of an application when they are built (imt_add_settings_resources):
// describe() of SettingsModel.js, as the application, its configurator and Agentino check it when they load it.
// schema.json is the schema of the application (with its defaults), the source schema is named in the message.
// An error stops the build.

"use strict";

const fs = require("fs");
const vm = require("vm");

const [modelPath, schemaPath, sourcePath, application] = process.argv.slice(2);
if (!modelPath || !schemaPath){
	console.error("Usage: node CheckSettingsSchema.js <SettingsModel.js> <schema.json> [<source schema> <application>]");
	process.exit(2);
}

const context = vm.createContext({});
vm.runInContext(fs.readFileSync(modelPath, "utf8"), context, {"filename": modelPath});

const answer = JSON.parse(context.SettingsModel.invoke("describe", fs.readFileSync(schemaPath, "utf8"), "{}"));
if (!answer.successful){
	console.error(`${sourcePath || schemaPath}: error: the settings schema${application ? " of " + application : ""} is not valid: ${answer.message}`);
	process.exit(1);
}
