// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtsettings/CScriptedTextParamComp.h>


// ACF includes
#include <iser/CArchiveTag.h>
#include <iser/IArchive.h>


namespace imtsettings
{


// public methods

// reimplemented (iprm::ITextParam)

QString CScriptedTextParamComp::GetText() const
{
	const QJsonValue value = GetSettingsValue();
	if (value.isString()){
		return value.toString();
	}

	return *m_defaultTextAttrPtr;
}


void CScriptedTextParamComp::SetText(const QString& text)
{
	SetSettingsValue(QJsonValue(text));
}


bool CScriptedTextParamComp::IsReadOnly() const
{
	return false;
}


// reimplemented (iser::ISerializable)

bool CScriptedTextParamComp::Serialize(iser::IArchive& archive)
{
	// The tag of iprm::CTextParam
	static iser::CArchiveTag textTag("Text", "Text", iser::CArchiveTag::TT_LEAF);

	QString text;
	if (archive.IsStoring()){
		text = GetText();
	}

	bool retVal = archive.BeginTag(textTag);
	retVal = retVal && archive.Process(text);
	retVal = retVal && archive.EndTag(textTag);

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CScriptedTextParamComp::CopyFrom(const istd::IChangeable& object, CompatibilityMode /*mode*/)
{
	const iprm::ITextParam* textParamPtr = dynamic_cast<const iprm::ITextParam*>(&object);
	if (textParamPtr == nullptr){
		return false;
	}

	const QString text = textParamPtr->GetText();
	SetText(text);

	return GetText() == text;
}


} // namespace imtsettings


