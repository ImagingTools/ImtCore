// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/TModelCompWrap.h>

// ImtCore includes
#include <imtsettings/CScriptedEnableableParamComp.h>
#include <imtsettings/CScriptedFileNameParamComp.h>
#include <imtsettings/CScriptedNumericParamComp.h>
#include <imtsettings/CScriptedSchedulerParamsComp.h>
#include <imtsettings/CScriptedSelectionParamComp.h>
#include <imtsettings/CScriptedSettingsComp.h>
#include <imtsettings/CScriptedTextParamComp.h>
#include <imtsettings/CScriptedTracingConfigurationComp.h>
#include <imtsettings/CSettingsFilePathComp.h>


/**
	Settings described by a schema in the settings resources of the application.
*/
namespace ImtSettingsPck
{


typedef icomp::TModelCompWrap<imtsettings::CScriptedSettingsComp> ScriptedSettings;
typedef icomp::TModelCompWrap<imtsettings::CScriptedNumericParamComp> ScriptedNumericParam;
typedef icomp::TModelCompWrap<imtsettings::CScriptedEnableableParamComp> ScriptedEnableableParam;
typedef icomp::TModelCompWrap<imtsettings::CScriptedTextParamComp> ScriptedTextParam;
typedef icomp::TModelCompWrap<imtsettings::CScriptedSelectionParamComp> ScriptedSelectionParam;
typedef icomp::TModelCompWrap<imtsettings::CScriptedTracingConfigurationComp> ScriptedTracingConfiguration;
typedef icomp::TModelCompWrap<imtsettings::CScriptedFileNameParamComp> ScriptedFileNameParam;
typedef icomp::TModelCompWrap<imtsettings::CScriptedSchedulerParamsComp> ScriptedSchedulerParams;
typedef icomp::TModelCompWrap<imtsettings::CSettingsFilePathComp> SettingsFilePath;


} // namespace ImtSettingsPck


