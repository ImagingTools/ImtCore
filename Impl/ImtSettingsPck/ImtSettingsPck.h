// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/TModelCompWrap.h>

// ImtCore includes
#include <imtsettings/CScriptedNumericParamComp.h>
#include <imtsettings/CScriptedSettingsComp.h>


/**
	Settings described by a schema in the settings resources of the application.
*/
namespace ImtSettingsPck
{


typedef icomp::TModelCompWrap<imtsettings::CScriptedSettingsComp> ScriptedSettings;
typedef icomp::TModelCompWrap<imtsettings::CScriptedNumericParamComp> ScriptedNumericParam;


} // namespace ImtSettingsPck


