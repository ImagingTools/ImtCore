// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iprm/IEnableableParam.h>

// ImtCore includes
#include <imtsettings/CScriptedParamCompBase.h>


namespace imtsettings
{


/**
	A boolean parameter of the settings described by a schema (IScriptedSettings), as an iprm::IEnableableParam:
	for the components using the parameter and for the representation controllers of the GUI of the settings
	(EnableableParam).

	The value lives in the settings file of the schema. For a settings file of the ACF serialization holding the
	parameter (e.g. as part of a composed parameter set) it is stored under the "IsEnabled" tag, as by
	iprm::CEnableableParam: an older version of the application finds the current value there. A value read from
	such a file is ignored.
	\ingroup Settings
*/
class CScriptedEnableableParamComp:
			public CScriptedParamCompBase,
			virtual public iprm::IEnableableParam
{
public:
	typedef CScriptedParamCompBase BaseClass;

	I_BEGIN_COMPONENT(CScriptedEnableableParamComp);
		I_REGISTER_INTERFACE(iprm::IEnableableParam);
		I_REGISTER_INTERFACE(iser::ISerializable);
		I_REGISTER_INTERFACE(istd::IChangeable);
		I_ASSIGN(m_defaultEnabledAttrPtr, "DefaultEnabled", "Value when the settings are not available", true, false);
	I_END_COMPONENT;

	// reimplemented (iprm::IEnableableParam)
	virtual bool IsEnabled() const override;
	virtual bool IsEnablingAllowed() const override;
	virtual bool SetEnabled(bool isEnabled = true) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const istd::IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;

private:
	I_ATTR(bool, m_defaultEnabledAttrPtr);
};


} // namespace imtsettings


