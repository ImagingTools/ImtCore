// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtdb/CDatabaseAccessSettings.h>


namespace imtdb
{


class CDatabaseAccessSettingsComp:
			public icomp::CComponentBase,
			public CDatabaseAccessSettings
{
public:
	typedef icomp::CComponentBase BaseClass;
	typedef CDatabaseAccessSettings BaseClass2;

	I_BEGIN_COMPONENT(CDatabaseAccessSettingsComp);
		I_REGISTER_INTERFACE(IDatabaseLoginSettings);
		I_REGISTER_INTERFACE(iser::ISerializable);
		I_ASSIGN(m_dbNameAttrPtr, "DbName", "The property holds connection's database name", true, "postgres");
		I_ASSIGN(m_dbPathAttrPtr, "DbPath", "The property holds connection's database path", true, "");
		I_ASSIGN(m_userNameAttrPtr, "UserName", "The property holds connection's user name", true, "postgres");
		I_ASSIGN(m_passwordAttrPtr, "Password", "The property holds connection's password. Leave empty to let libpq use peer authentication or PGPASSFILE", true, "");
		I_ASSIGN(m_hostNameAttrPtr, "HostName", "The property holds connection's host name.", true, "localhost");
		I_ASSIGN(m_portAttrPtr, "Port", "The property holds connection's port number", true, 5432);
		I_ASSIGN(m_useSslAttrPtr, "UseSSL", "If enabled, SSL connection will be used", true, false);
		I_ASSIGN(m_passwordParamCompPtr, "PasswordParam", "Keeps the password instead of the settings, e.g. a secret of the secret store; the settings then hold none", false, "PasswordParam");
	I_END_COMPONENT;

	// reimplemented (IDatabaseLoginSettings)
	virtual QString GetPassword() const override;
	virtual void SetPassword(const QString& password) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual bool IsEqual(const IChangeable& object) const override;

protected:
	/// A password that came into the settings (old file, copy) goes to PasswordParam
	void MovePasswordToParam();

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	I_ATTR(QByteArray, m_dbNameAttrPtr);
	I_ATTR(QByteArray, m_dbPathAttrPtr);
	I_ATTR(QByteArray, m_userNameAttrPtr);
	I_ATTR(QByteArray, m_passwordAttrPtr);
	I_ATTR(QByteArray, m_hostNameAttrPtr);
	I_ATTR(int, m_portAttrPtr);
	I_ATTR(bool, m_useSslAttrPtr);
	I_REF(iprm::ITextParam, m_passwordParamCompPtr);
};


} // namespace imtdb


