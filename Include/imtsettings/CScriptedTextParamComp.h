// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtsettings/CScriptedParamCompBase.h>


namespace imtsettings
{


/**
	A text parameter of the settings described by a schema (IScriptedSettings), as an iprm::ITextParam: for the
	components using the parameter and for the representation controllers of the GUI of the settings (TextParam).

	The value lives in the settings file of the schema. For a settings file of the ACF serialization holding the
	parameter (e.g. as part of a composed parameter set) it is stored under the "Text" tag, as by iprm::CTextParam:
	an older version of the application finds the current value there. A value read from such a file is ignored.
	\ingroup Settings
*/
class CScriptedTextParamComp:
			public CScriptedParamCompBase,
			virtual public iprm::ITextParam
{
public:
	typedef CScriptedParamCompBase BaseClass;

	I_BEGIN_COMPONENT(CScriptedTextParamComp);
		I_REGISTER_INTERFACE(iprm::ITextParam);
		I_REGISTER_INTERFACE(iser::ISerializable);
		I_REGISTER_INTERFACE(istd::IChangeable);
		I_ASSIGN(m_defaultTextAttrPtr, "DefaultText", "Value when the settings are not available", true, "");
	I_END_COMPONENT;

	// reimplemented (iprm::ITextParam)
	virtual QString GetText() const override;
	virtual void SetText(const QString& text) override;
	virtual bool IsReadOnly() const override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const istd::IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;

private:
	I_TEXTATTR(m_defaultTextAttrPtr);
};


} // namespace imtsettings


