// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QRecursiveMutex>

// ACF includes
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtsettings/CScriptedParamCompBase.h>
#include <imtdb/CDatabaseAccessSettings.h>


namespace imtdb
{


/**
	The database access of the settings described by a schema (imtsettings::IScriptedSettings), as an
	IDatabaseLoginSettings: a replacement of CDatabaseAccessSettingsComp (ImtDatabasePck/DatabaseAccessSettings) for
	the database engine and the other components using the access.
	Path is the group of the schema with the parameters "Host" (text), "Port" (integer), "DatabaseName" (text) and
	"UserName" (text), e.g. Database. The attributes give the values when the settings are not available, and the
	path of the database file and the SSL flag, which are not settings. The password is kept by PasswordParam, e.g.
	a secret of the secret store.
	A change of the settings is notified only if one of these parameters changed: the database engine does not
	connect again when another setting changes.
	For a settings file of the ACF serialization holding the parameter it is stored as by CDatabaseAccessSettings
	(Host, Port, DatabaseName, UserName, an empty Password, DatabasePath, DatabaseConnectionFlags): an older version
	of the application reads it. A value read from such a file is ignored; a password in it (installations from
	before PasswordParam) is moved to PasswordParam if that holds none.
	\ingroup Settings
*/
class CScriptedDatabaseAccessSettingsComp:
			public imtsettings::CScriptedParamCompBase,
			public CDatabaseAccessSettings
{
public:
	typedef imtsettings::CScriptedParamCompBase BaseClass;
	typedef CDatabaseAccessSettings BaseClass2;

	I_BEGIN_COMPONENT(CScriptedDatabaseAccessSettingsComp);
		I_REGISTER_INTERFACE(IDatabaseLoginSettings);
		I_REGISTER_INTERFACE(iser::ISerializable);
		I_REGISTER_INTERFACE(istd::IChangeable);
		I_ASSIGN(m_hostNameAttrPtr, "HostName", "Host when the settings are not available", true, "localhost");
		I_ASSIGN(m_portAttrPtr, "Port", "Port when the settings are not available", true, 5432);
		I_ASSIGN(m_dbNameAttrPtr, "DbName", "Database name when the settings are not available", true, "postgres");
		I_ASSIGN(m_userNameAttrPtr, "UserName", "User name when the settings are not available", true, "postgres");
		I_ASSIGN(m_dbPathAttrPtr, "DbPath", "Path of the database file (not a setting)", true, "");
		I_ASSIGN(m_useSslAttrPtr, "UseSSL", "If enabled, SSL connection will be used (not a setting)", true, false);
		I_ASSIGN(m_passwordParamCompPtr, "PasswordParam", "Keeps the password, e.g. a secret of the secret store; without it there is none", false, "PasswordParam");
	I_END_COMPONENT;

	// reimplemented (IDatabaseLoginSettings)
	virtual QString GetHost() const override;
	virtual void SetHost(const QString& host) override;
	virtual int GetPort() const override;
	virtual void SetPort(int port) override;
	virtual QString GetDatabaseName() const override;
	virtual void SetDatabaseName(const QString& databaseName) override;
	virtual QString GetDatabasePath() const override;
	virtual QString GetUserName() const override;
	virtual void SetUserName(const QString& userName) override;
	virtual QString GetPassword() const override;
	virtual void SetPassword(const QString& password) override;
	virtual int GetConnectionFlags() const override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual bool IsEqual(const IChangeable& object) const override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

protected:
	/// The values of the group (an object) or, without the settings, of the attributes
	void TakeValues(const QJsonValue& group);

	// reimplemented (imtsettings::CScriptedParamCompBase)
	virtual void OnSettingsValueChanged(const QJsonValue& value) override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	I_ATTR(QByteArray, m_hostNameAttrPtr);
	I_ATTR(int, m_portAttrPtr);
	I_ATTR(QByteArray, m_dbNameAttrPtr);
	I_ATTR(QByteArray, m_userNameAttrPtr);
	I_ATTR(QByteArray, m_dbPathAttrPtr);
	I_ATTR(bool, m_useSslAttrPtr);
	I_REF(iprm::ITextParam, m_passwordParamCompPtr);

	// The members of CDatabaseAccessSettings are the values of the settings, read in other threads
	mutable QRecursiveMutex m_valuesMutex;
};


} // namespace imtdb


