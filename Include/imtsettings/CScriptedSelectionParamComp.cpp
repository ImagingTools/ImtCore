// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtsettings/CScriptedSelectionParamComp.h>


// Qt includes
#include <QtCore/QJsonArray>

// ACF includes
#include <iser/CArchiveTag.h>
#include <iser/IArchive.h>


namespace imtsettings
{


// public methods

// reimplemented (iprm::ISelectionParam)

const iprm::IOptionsList* CScriptedSelectionParamComp::GetSelectionConstraints() const
{
	return this;
}


int CScriptedSelectionParamComp::GetSelectedOptionIndex() const
{
	if (EnsureOptions()){
		// The settings give the default for a missing or unknown option: the default here only for a damaged schema
		const QJsonValue value = GetSettingsValue();
		int index = value.isString() ? FindOption(value.toString().toUtf8()) : -1;
		if (index < 0){
			QByteArray defaultOptionId;
			{
				QMutexLocker locker(&m_mutex);

				defaultOptionId = m_defaultOptionId;
			}

			index = FindOption(defaultOptionId);
		}

		return (index >= 0) ? index : NO_SELECTION;
	}

	if (m_fallbackOptionsCompPtr.IsValid() && m_defaultOptionIdAttrPtr.IsValid()){
		for (int index = 0; index < m_fallbackOptionsCompPtr->GetOptionsCount(); ++index){
			if (m_fallbackOptionsCompPtr->GetOptionId(index) == *m_defaultOptionIdAttrPtr){
				return index;
			}
		}
	}

	return NO_SELECTION;
}


bool CScriptedSelectionParamComp::SetSelectedOptionIndex(int index)
{
	// An enum always has an option: no selection is refused, as an option while the settings are not available
	if (!EnsureOptions() || (index < 0) || (index >= GetOptionsCount())){
		return false;
	}

	if (index == GetSelectedOptionIndex()){
		return true;
	}

	return SetSettingsValue(QJsonValue(QString::fromUtf8(GetOptionId(index))));
}


iprm::ISelectionParam* CScriptedSelectionParamComp::GetSubselection(int /*index*/) const
{
	return nullptr;
}


// reimplemented (iprm::IOptionsList)

int CScriptedSelectionParamComp::GetOptionsFlags() const
{
	if (EnsureOptions()){
		return SCF_SUPPORT_UNIQUE_ID;
	}

	return m_fallbackOptionsCompPtr.IsValid() ? m_fallbackOptionsCompPtr->GetOptionsFlags() : SCF_SUPPORT_UNIQUE_ID;
}


int CScriptedSelectionParamComp::GetOptionsCount() const
{
	if (EnsureOptions()){
		QMutexLocker locker(&m_mutex);

		return int(m_options.count());
	}

	return m_fallbackOptionsCompPtr.IsValid() ? m_fallbackOptionsCompPtr->GetOptionsCount() : 0;
}


QString CScriptedSelectionParamComp::GetOptionName(int index) const
{
	if (EnsureOptions()){
		QMutexLocker locker(&m_mutex);

		return ((index >= 0) && (index < m_options.count())) ? m_options[index].name : QString();
	}

	return m_fallbackOptionsCompPtr.IsValid() ? m_fallbackOptionsCompPtr->GetOptionName(index) : QString();
}


QString CScriptedSelectionParamComp::GetOptionDescription(int index) const
{
	if (EnsureOptions()){
		QMutexLocker locker(&m_mutex);

		return ((index >= 0) && (index < m_options.count())) ? m_options[index].description : QString();
	}

	return m_fallbackOptionsCompPtr.IsValid() ? m_fallbackOptionsCompPtr->GetOptionDescription(index) : QString();
}


QByteArray CScriptedSelectionParamComp::GetOptionId(int index) const
{
	if (EnsureOptions()){
		QMutexLocker locker(&m_mutex);

		return ((index >= 0) && (index < m_options.count())) ? m_options[index].id : QByteArray();
	}

	return m_fallbackOptionsCompPtr.IsValid() ? m_fallbackOptionsCompPtr->GetOptionId(index) : QByteArray();
}


bool CScriptedSelectionParamComp::IsOptionEnabled(int index) const
{
	if (EnsureOptions()){
		return (index >= 0) && (index < GetOptionsCount());
	}

	return m_fallbackOptionsCompPtr.IsValid() && m_fallbackOptionsCompPtr->IsOptionEnabled(index);
}


// reimplemented (iser::ISerializable)

bool CScriptedSelectionParamComp::Serialize(iser::IArchive& archive)
{
	// The tags of iprm::CSelectionParam
	static iser::CArchiveTag selectedOptionIndexTag("Index", "Selected option index", iser::CArchiveTag::TT_LEAF);
	static iser::CArchiveTag selectedOptionIdTag("OptionId", "Selected option identifier", iser::CArchiveTag::TT_LEAF);

	int index = NO_SELECTION;
	QByteArray optionId;
	if (archive.IsStoring()){
		index = GetSelectedOptionIndex();
		optionId = GetOptionId(index);
	}

	bool retVal = archive.BeginTag(selectedOptionIndexTag);
	retVal = retVal && archive.Process(index);
	retVal = retVal && archive.EndTag(selectedOptionIndexTag);

	retVal = retVal && archive.BeginTag(selectedOptionIdTag);
	retVal = retVal && archive.Process(optionId);
	retVal = retVal && archive.EndTag(selectedOptionIdTag);

	if (*m_archiveOptionsAttrPtr){
		retVal = retVal && SerializeOptions(archive);
	}

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CScriptedSelectionParamComp::CopyFrom(const istd::IChangeable& object, CompatibilityMode /*mode*/)
{
	const iprm::ISelectionParam* selectionParamPtr = dynamic_cast<const iprm::ISelectionParam*>(&object);
	if ((selectionParamPtr == nullptr) || !EnsureOptions()){
		return false;
	}

	const int sourceIndex = selectionParamPtr->GetSelectedOptionIndex();

	// By the ID if the source option has one: its options can be in another order. The flag SCF_SUPPORT_UNIQUE_ID
	// is not asked, iprm::COptionsManager gives IDs without it.
	const iprm::IOptionsList* sourceOptionsPtr = selectionParamPtr->GetSelectionConstraints();
	if ((sourceOptionsPtr != nullptr) && (sourceOptionsPtr != this)){
		const QByteArray sourceOptionId = sourceOptionsPtr->GetOptionId(sourceIndex);
		if (!sourceOptionId.isEmpty()){
			return SetSelectedOptionIndex(FindOption(sourceOptionId));
		}
	}

	return SetSelectedOptionIndex(sourceIndex);
}


// private methods

bool CScriptedSelectionParamComp::EnsureOptions() const
{
	{
		QMutexLocker locker(&m_mutex);

		if (m_hasOptions){
			return true;
		}
	}

	// Empty while the settings are not available: asked again at the next request
	const QJsonObject info = GetSettingsParameterInfo();
	if (!info.contains(QStringLiteral("options"))){
		return false;
	}

	QList<Option> options;
	const QJsonArray optionValues = info.value(QStringLiteral("options")).toArray();
	for (const QJsonValue& optionValue : optionValues){
		const QJsonObject optionObject = optionValue.toObject();

		Option option;
		option.id = optionObject.value(QStringLiteral("id")).toString().toUtf8();
		option.name = optionObject.value(QStringLiteral("name")).toString();
		if (option.name.isEmpty()){
			option.name = QString::fromUtf8(option.id);
		}
		option.description = optionObject.value(QStringLiteral("description")).toString();

		options << option;
	}

	QMutexLocker locker(&m_mutex);

	m_options = options;
	m_defaultOptionId = info.value(QStringLiteral("default")).toString().toUtf8();
	m_hasOptions = true;

	return true;
}


bool CScriptedSelectionParamComp::SerializeOptions(iser::IArchive& archive) const
{
	// The tags of iprm::COptionsManager
	static iser::CArchiveTag optionsTag("Options", "List of dynamic options", iser::CArchiveTag::TT_MULTIPLE);
	static iser::CArchiveTag optionTag("OptionInfo", "Meta-information about an option", iser::CArchiveTag::TT_GROUP, &optionsTag);
	static iser::CArchiveTag optionNameTag("Name", "Name of the option", iser::CArchiveTag::TT_LEAF, &optionTag);
	static iser::CArchiveTag optionDescriptionTag("Description", "Description of the option", iser::CArchiveTag::TT_LEAF, &optionTag);
	static iser::CArchiveTag optionIdTag("ID", "ID of the option", iser::CArchiveTag::TT_LEAF, &optionTag);
	static iser::CArchiveTag enabledTag("Enabled", "Is option enabled", iser::CArchiveTag::TT_LEAF, &optionTag);

	const bool isStoring = archive.IsStoring();

	int optionsCount = isStoring ? GetOptionsCount() : 0;

	bool retVal = archive.BeginMultiTag(optionsTag, optionTag, optionsCount);

	// Options read are ignored, like the selection: the schema gives them
	for (int optionIndex = 0; optionIndex < optionsCount; ++optionIndex){
		QString name;
		QString description;
		QByteArray id;
		bool isEnabled = true;
		if (isStoring){
			name = GetOptionName(optionIndex);
			description = GetOptionDescription(optionIndex);
			id = GetOptionId(optionIndex);
			isEnabled = IsOptionEnabled(optionIndex);
		}

		retVal = retVal && archive.BeginTag(optionTag);

		retVal = retVal && archive.BeginTag(optionNameTag);
		retVal = retVal && archive.Process(name);
		retVal = retVal && archive.EndTag(optionNameTag);

		retVal = retVal && archive.BeginTag(optionDescriptionTag);
		retVal = retVal && archive.Process(description);
		retVal = retVal && archive.EndTag(optionDescriptionTag);

		retVal = retVal && archive.BeginTag(optionIdTag);
		retVal = retVal && archive.Process(id);
		retVal = retVal && archive.EndTag(optionIdTag);

		retVal = retVal && archive.BeginTag(enabledTag);
		retVal = retVal && archive.Process(isEnabled);
		retVal = retVal && archive.EndTag(enabledTag);

		retVal = retVal && archive.EndTag(optionTag);
	}

	retVal = retVal && archive.EndTag(optionsTag);

	return retVal;
}


int CScriptedSelectionParamComp::FindOption(const QByteArray& optionId) const
{
	if (optionId.isEmpty()){
		return -1;
	}

	QMutexLocker locker(&m_mutex);

	for (int index = 0; index < m_options.count(); ++index){
		if (m_options[index].id == optionId){
			return index;
		}
	}

	return -1;
}


} // namespace imtsettings


