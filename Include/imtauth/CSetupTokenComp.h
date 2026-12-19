// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <ifile/IFileNameParam.h>

// ImtCore includes
#include <imtauth/ISecurityAuditLog.h>
#include <imtauth/ISetupTokenController.h>
#include <imtauth/ISuperuserProvider.h>


namespace imtauth
{


/**
	Setup token kept in a file readable and writable by the owner only.

	- The token is \c imt_stp_ followed by 32 characters (192 random bits from the system generator).
	- It is created when the server has no superuser yet: at the start if SuperuserProvider says so, otherwise at the first
	  check of the superuser or the first setup request. The log and the security audit trail name the file, never the token.
	- An existing token is kept over restarts. On Unix a file that others can read is not trusted and gets a new token.
	- After the superuser was created the file is removed.

	\ingroup Authentication
*/
class CSetupTokenComp:
			public ilog::CLoggerComponentBase,
			virtual public ISetupTokenController
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSetupTokenComp);
		I_REGISTER_INTERFACE(ISetupTokenController);
		I_ASSIGN(m_filePathAttrPtr, "FilePath", "Path of the token file; FileNameParam takes precedence. Without a path no token can be issued and the setup is refused", false, "");
		I_ASSIGN(m_fileNameParamCompPtr, "FileNameParam", "Path of the token file, a setting of the server", false, "FileNameParam");
		I_ASSIGN(m_superuserProviderCompPtr, "SuperuserProvider", "Checked at the start: without a superuser the token is issued at once", false, "SuperuserProvider");
		I_ASSIGN(m_securityAuditLogCompPtr, "SecurityAuditLog", "Security audit trail: issued tokens (the file, not the token)", false, "SecurityAuditLog");
	I_END_COMPONENT;

	// reimplemented (ISetupTokenController)
	virtual bool EnsureSetupToken(QString* locationPtr = nullptr) const override;
	virtual bool CheckSetupToken(const QByteArray& token) const override;
	virtual QByteArray ReadSetupToken() const override;
	virtual bool RemoveSetupToken() const override;

	/**
		A new random token.
	*/
	static QByteArray CreateToken();

	/**
		Compare two tokens in a time that does not depend on where they differ.
	*/
	static bool IsSameToken(const QByteArray& token, const QByteArray& expectedToken);

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	QString GetFilePath() const;
	/**
		The token in the file, empty if there is none, it is malformed or (on Unix) others may read the file.
	*/
	static QByteArray ReadTokenFile(const QString& filePath);
	static bool WriteTokenFile(const QString& filePath, const QByteArray& token);

	I_ATTR(QString, m_filePathAttrPtr);
	I_REF(ifile::IFileNameParam, m_fileNameParamCompPtr);
	I_REF(ISuperuserProvider, m_superuserProviderCompPtr);
	I_REF(ISecurityAuditLog, m_securityAuditLogCompPtr);

	mutable QMutex m_mutex;
};


} // namespace imtauth


