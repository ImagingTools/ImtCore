// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "ImtSettingsPck.h"


// ACF includes
#include <icomp/export.h>


namespace ImtSettingsPck
{


I_EXPORT_PACKAGE(
			"ImtSettingsPck",
			"Settings described by a schema in the settings resources of the application",
			IM_PROJECT("\"ImagingTools Core Framework\"") IM_COMPANY("ImagingTools"));

I_EXPORT_COMPONENT(
			ScriptedSettings,
			"Settings described by the schema in the settings resources, read and written by SettingsModel.js",
			"Settings Schema Script Json");

I_EXPORT_COMPONENT(
			ScriptedNumericParam,
			"Numeric parameter of the settings described by a schema",
			"Settings Schema Numeric Parameter");

I_EXPORT_COMPONENT(
			ScriptedEnableableParam,
			"Boolean parameter of the settings described by a schema",
			"Settings Schema Boolean Enableable Parameter");

I_EXPORT_COMPONENT(
			ScriptedTextParam,
			"Text parameter of the settings described by a schema",
			"Settings Schema Text Parameter");

I_EXPORT_COMPONENT(
			ScriptedSelectionParam,
			"Enum parameter of the settings described by a schema as a selection of its options",
			"Settings Schema Enum Selection Options Parameter");

I_EXPORT_COMPONENT(
			ScriptedTracingConfiguration,
			"Tracing level as an enum parameter of the settings described by a schema",
			"Settings Schema Enum Tracing Level Log");

I_EXPORT_COMPONENT(
			ScriptedFileNameParam,
			"Path parameter of the settings described by a schema as a file name parameter",
			"Settings Schema Path File Directory Name Parameter");

I_EXPORT_COMPONENT(
			ScriptedSchedulerParams,
			"Schedule parameter of the settings described by a schema as scheduler parameters (start time and interval)",
			"Settings Schema Schedule Scheduler Start Time Interval Backup");

I_EXPORT_COMPONENT(
			SettingsFilePath,
			"Path of the settings file of an application, given on the command line of a configurator",
			"Settings File Path Relative Command Line Configurator");


} // namespace ImtSettingsPck


