// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtsettings/CScriptedEnableableParamComp.h>


// ACF includes
#include <iser/CArchiveTag.h>
#include <iser/IArchive.h>


namespace imtsettings
{


// public methods

// reimplemented (iprm::IEnableableParam)

bool CScriptedEnableableParamComp::IsEnabled() const
{
	const QJsonValue value = GetSettingsValue();
	if (value.isBool()){
		return value.toBool();
	}

	return *m_defaultEnabledAttrPtr;
}


bool CScriptedEnableableParamComp::IsEnablingAllowed() const
{
	return true;
}


bool CScriptedEnableableParamComp::SetEnabled(bool isEnabled)
{
	return SetSettingsValue(QJsonValue(isEnabled));
}


// reimplemented (iser::ISerializable)

bool CScriptedEnableableParamComp::Serialize(iser::IArchive& archive)
{
	// The tag of iprm::CEnableableParam
	static iser::CArchiveTag enabledTag("IsEnabled", "Object enabled state", iser::CArchiveTag::TT_LEAF);

	bool isEnabled = false;
	if (archive.IsStoring()){
		isEnabled = IsEnabled();
	}

	bool retVal = archive.BeginTag(enabledTag);
	retVal = retVal && archive.Process(isEnabled);
	retVal = retVal && archive.EndTag(enabledTag);

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CScriptedEnableableParamComp::CopyFrom(const istd::IChangeable& object, CompatibilityMode /*mode*/)
{
	const iprm::IEnableableParam* enableableParamPtr = dynamic_cast<const iprm::IEnableableParam*>(&object);
	if (enableableParamPtr == nullptr){
		return false;
	}

	return SetEnabled(enableableParamPtr->IsEnabled());
}


} // namespace imtsettings


