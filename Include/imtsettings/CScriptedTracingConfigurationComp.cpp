// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtsettings/CScriptedTracingConfigurationComp.h>


// Qt includes
#include <QtCore/QJsonArray>

// ACF includes
#include <iser/CArchiveTag.h>
#include <iser/IArchive.h>
#include <iser/IVersionInfo.h>


namespace imtsettings
{


// public methods

// reimplemented (ilog::ITracingConfiguration)

int CScriptedTracingConfigurationComp::GetTracingLevel() const
{
	quint64 changeCount = 0;
	{
		QMutexLocker locker(&m_mutex);

		if (m_isTracingLevelKnown){
			return m_tracingLevel;
		}

		changeCount = m_changeCount;
	}

	// Read without the lock: reading the settings may send messages, which ask for the level
	const QJsonValue value = GetSettingsValue();
	if (!value.isString() || !EnsureOptionLevels()){
		return *m_defaultTracingLevelAttrPtr;
	}

	QMutexLocker locker(&m_mutex);

	const int tracingLevel = m_optionLevels.value(value.toString(), *m_defaultTracingLevelAttrPtr);
	if (changeCount == m_changeCount){
		m_tracingLevel = tracingLevel;
		m_isTracingLevelKnown = true;
	}

	return tracingLevel;
}


void CScriptedTracingConfigurationComp::SetTracingLevel(int tracingLevel)
{
	if (!EnsureOptionLevels()){
		return;
	}

	QString optionId;
	{
		QMutexLocker locker(&m_mutex);

		for (auto iter = m_optionLevels.cbegin(); iter != m_optionLevels.cend(); ++iter){
			if (iter.value() == tracingLevel){
				optionId = iter.key();
				break;
			}
		}
	}

	if (!optionId.isEmpty()){
		SetSettingsValue(QJsonValue(optionId));
	}
}


// reimplemented (iser::ISerializable)

bool CScriptedTracingConfigurationComp::Serialize(iser::IArchive& archive)
{
	// The tag of ilog::CTracingConfigurationComp, which depends on the version of the archive
	QByteArray tracingLevelTagName = QByteArrayLiteral("TracingLevel");

	quint32 frameworkVersion = 0;
	if (archive.GetVersionInfo().GetVersionNumber(iser::IVersionInfo::AcfVersionId, frameworkVersion) && (frameworkVersion < 6447)){
		tracingLevelTagName = QByteArrayLiteral("TacingLevel");
	}

	iser::CArchiveTag tracingLevelTag(tracingLevelTagName, "Level of message tracing", iser::CArchiveTag::TT_LEAF);

	int tracingLevel = -1;
	if (archive.IsStoring()){
		tracingLevel = GetTracingLevel();
	}

	bool retVal = archive.BeginTag(tracingLevelTag);
	retVal = retVal && archive.Process(tracingLevel);
	retVal = retVal && archive.EndTag(tracingLevelTag);

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CScriptedTracingConfigurationComp::CopyFrom(const istd::IChangeable& object, CompatibilityMode /*mode*/)
{
	const ilog::ITracingConfiguration* tracingConfigurationPtr = dynamic_cast<const ilog::ITracingConfiguration*>(&object);
	if (tracingConfigurationPtr == nullptr){
		return false;
	}

	SetTracingLevel(tracingConfigurationPtr->GetTracingLevel());

	return true;
}


// protected methods

// reimplemented (imod::CSingleModelObserverBase)

void CScriptedTracingConfigurationComp::OnUpdate(const istd::IChangeable::ChangeSet& changeSet)
{
	{
		QMutexLocker locker(&m_mutex);

		m_isTracingLevelKnown = false;
		++m_changeCount;
	}

	BaseClass::OnUpdate(changeSet);
}


// private methods

bool CScriptedTracingConfigurationComp::EnsureOptionLevels() const
{
	{
		QMutexLocker locker(&m_mutex);

		if (m_hasOptionLevels){
			return true;
		}
	}

	// Empty while the settings are not available: asked again at the next request
	const QJsonObject info = GetSettingsParameterInfo();
	if (!info.contains(QStringLiteral("options"))){
		return false;
	}

	QMap<QString, int> optionLevels;
	const QJsonArray options = info.value(QStringLiteral("options")).toArray();
	for (const QJsonValue& option : options){
		const QJsonObject optionObject = option.toObject();
		const QJsonValue level = optionObject.value(QStringLiteral("value"));
		if (level.isDouble()){
			optionLevels.insert(optionObject.value(QStringLiteral("id")).toString(), level.toInt());
		}
	}

	QMutexLocker locker(&m_mutex);

	m_optionLevels = optionLevels;
	m_hasOptionLevels = true;

	return true;
}


} // namespace imtsettings


