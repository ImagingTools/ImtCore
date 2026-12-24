// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CScriptedDatabaseAccessSettingsComp.h>


// Qt includes
#include <QtCore/QJsonObject>

// ACF includes
#include <istd/CChangeNotifier.h>


namespace imtdb
{


namespace
{


// Parameters of the group of the schema
const QByteArray s_hostId = QByteArrayLiteral("Host");
const QByteArray s_portId = QByteArrayLiteral("Port");
const QByteArray s_databaseNameId = QByteArrayLiteral("DatabaseName");
const QByteArray s_userNameId = QByteArrayLiteral("UserName");


} // namespace


// reimplemented (IDatabaseLoginSettings)

QString CScriptedDatabaseAccessSettingsComp::GetHost() const
{
	TakeUnreadSettingsValue();

	QMutexLocker locker(&m_valuesMutex);

	return BaseClass2::GetHost();
}


void CScriptedDatabaseAccessSettingsComp::SetHost(const QString& host)
{
	// The settings notify the change, OnSettingsValueChanged takes it
	SetSettingsValueAt(s_hostId, QJsonValue(host));
}


int CScriptedDatabaseAccessSettingsComp::GetPort() const
{
	TakeUnreadSettingsValue();

	QMutexLocker locker(&m_valuesMutex);

	return BaseClass2::GetPort();
}


void CScriptedDatabaseAccessSettingsComp::SetPort(int port)
{
	SetSettingsValueAt(s_portId, QJsonValue(port));
}


QString CScriptedDatabaseAccessSettingsComp::GetDatabaseName() const
{
	TakeUnreadSettingsValue();

	QMutexLocker locker(&m_valuesMutex);

	return BaseClass2::GetDatabaseName();
}


void CScriptedDatabaseAccessSettingsComp::SetDatabaseName(const QString& databaseName)
{
	SetSettingsValueAt(s_databaseNameId, QJsonValue(databaseName));
}


QString CScriptedDatabaseAccessSettingsComp::GetDatabasePath() const
{
	QMutexLocker locker(&m_valuesMutex);

	return BaseClass2::GetDatabasePath();
}


QString CScriptedDatabaseAccessSettingsComp::GetUserName() const
{
	TakeUnreadSettingsValue();

	QMutexLocker locker(&m_valuesMutex);

	return BaseClass2::GetUserName();
}


void CScriptedDatabaseAccessSettingsComp::SetUserName(const QString& userName)
{
	SetSettingsValueAt(s_userNameId, QJsonValue(userName));
}


QString CScriptedDatabaseAccessSettingsComp::GetPassword() const
{
	return m_passwordParamCompPtr.IsValid() ? m_passwordParamCompPtr->GetText() : QString();
}


void CScriptedDatabaseAccessSettingsComp::SetPassword(const QString& password)
{
	if (!m_passwordParamCompPtr.IsValid() || (m_passwordParamCompPtr->GetText() == password)){
		return;
	}

	istd::CChangeNotifier notifier(this);

	m_passwordParamCompPtr->SetText(password);
}


int CScriptedDatabaseAccessSettingsComp::GetConnectionFlags() const
{
	QMutexLocker locker(&m_valuesMutex);

	return BaseClass2::GetConnectionFlags();
}


// reimplemented (iser::ISerializable)

bool CScriptedDatabaseAccessSettingsComp::Serialize(iser::IArchive& archive)
{
	if (archive.IsStoring()){
		// The current values, without a password: m_password stays empty
		TakeUnreadSettingsValue();

		QMutexLocker locker(&m_valuesMutex);

		return BaseClass2::Serialize(archive);
	}

	// Read and ignored: the values are those of the settings; a password of an old file goes to PasswordParam
	CDatabaseAccessSettings legacy;
	const bool retVal = legacy.Serialize(archive);
	if (retVal && m_passwordParamCompPtr.IsValid()){
		const QString password = legacy.GetPassword();
		if (!password.isEmpty() && m_passwordParamCompPtr->GetText().isEmpty()){
			m_passwordParamCompPtr->SetText(password);
		}
	}

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CScriptedDatabaseAccessSettingsComp::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const IDatabaseLoginSettings* sourcePtr = dynamic_cast<const IDatabaseLoginSettings*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	bool retVal = true;
	if (sourcePtr->GetHost() != GetHost()){
		retVal = SetSettingsValueAt(s_hostId, QJsonValue(sourcePtr->GetHost())) && retVal;
	}

	if (sourcePtr->GetPort() != GetPort()){
		retVal = SetSettingsValueAt(s_portId, QJsonValue(sourcePtr->GetPort())) && retVal;
	}

	if (sourcePtr->GetDatabaseName() != GetDatabaseName()){
		retVal = SetSettingsValueAt(s_databaseNameId, QJsonValue(sourcePtr->GetDatabaseName())) && retVal;
	}

	if (sourcePtr->GetUserName() != GetUserName()){
		retVal = SetSettingsValueAt(s_userNameId, QJsonValue(sourcePtr->GetUserName())) && retVal;
	}

	// An empty password of the source keeps the current one
	if (!sourcePtr->GetPassword().isEmpty()){
		SetPassword(sourcePtr->GetPassword());
	}

	return retVal;
}


bool CScriptedDatabaseAccessSettingsComp::IsEqual(const IChangeable& object) const
{
	const IDatabaseLoginSettings* sourcePtr = dynamic_cast<const IDatabaseLoginSettings*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	return
				(GetHost() == sourcePtr->GetHost()) &&
				(GetPort() == sourcePtr->GetPort()) &&
				(GetDatabaseName() == sourcePtr->GetDatabaseName()) &&
				(GetUserName() == sourcePtr->GetUserName()) &&
				(GetPassword() == sourcePtr->GetPassword());
}


istd::IChangeableUniquePtr CScriptedDatabaseAccessSettingsComp::CloneMe(CompatibilityMode mode) const
{
	// A copy of the current values
	CDatabaseAccessSettings* settingsPtr = new CDatabaseAccessSettings;
	istd::IChangeableUniquePtr clonePtr(settingsPtr);
	if (!settingsPtr->CopyFrom(*this, mode)){
		return nullptr;
	}

	settingsPtr->SetDatabasePath(GetDatabasePath());
	settingsPtr->SetConnectionFlags(GetConnectionFlags());

	return clonePtr;
}


bool CScriptedDatabaseAccessSettingsComp::ResetData(CompatibilityMode /*mode*/)
{
	// The settings keep the values; they are reset there
	return false;
}


// protected methods

void CScriptedDatabaseAccessSettingsComp::TakeValues(const QJsonValue& group)
{
	const QJsonObject values = group.toObject();
	const bool isAvailable = group.isObject();

	QMutexLocker locker(&m_valuesMutex);

	m_host = isAvailable ? values.value(QString::fromUtf8(s_hostId)).toString() : QString::fromUtf8(*m_hostNameAttrPtr);
	m_port = isAvailable ? values.value(QString::fromUtf8(s_portId)).toInt() : *m_portAttrPtr;
	m_databaseName = isAvailable ? values.value(QString::fromUtf8(s_databaseNameId)).toString() : QString::fromUtf8(*m_dbNameAttrPtr);
	m_userName = isAvailable ? values.value(QString::fromUtf8(s_userNameId)).toString() : QString::fromUtf8(*m_userNameAttrPtr);
}


// reimplemented (imtsettings::CScriptedParamCompBase)

void CScriptedDatabaseAccessSettingsComp::OnSettingsValueChanged(const QJsonValue& value)
{
	TakeValues(value);
}


// reimplemented (icomp::CComponentBase)

void CScriptedDatabaseAccessSettingsComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	{
		QMutexLocker locker(&m_valuesMutex);

		m_databasePath = QString::fromUtf8(*m_dbPathAttrPtr);
		// As CDatabaseAccessSettingsComp
		if (*m_useSslAttrPtr){
			m_connectionOptionFlags |= COF_SSL;
		}
	}

	TakeValues(GetSettingsValue());
}


} // namespace imtdb


