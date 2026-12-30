// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ibase/IApplicationInfo.h>

// ImtCore includes
#include <imtauth/ISetupTokenController.h>
#include <imtauth/ISuperuserController.h>
#include <imtauth/ISuperuserSetupController.h>
#include <imtclientgql/TClientRequestManagerCompWrap.h>


namespace imtauthgql
{


class CRemoteSuperuserControllerComp:
			public imtclientgql::CClientRequestManagerCompBase,
			virtual public imtauth::ISuperuserController,
			virtual public imtauth::ISuperuserSetupController
{
public:
	typedef imtclientgql::CClientRequestManagerCompBase BaseClass;

	I_BEGIN_COMPONENT(CRemoteSuperuserControllerComp)
		I_REGISTER_INTERFACE(imtauth::ISuperuserController);
		I_REGISTER_INTERFACE(imtauth::ISuperuserSetupController);
		I_ASSIGN(m_applicationInfoCompPtr, "ApplicationInfo", "Application Info", true, "");
		I_ASSIGN(m_superuserNameAttrPtr, "SuperuserName", "Superuser name", false, "superuser");
		I_ASSIGN(m_superuserMailAttrPtr, "SuperuserMail", "Superuser mail", false, "superuser");
		I_ASSIGN(m_setupTokenCompPtr, "SetupToken", "Setup token of a server on the same machine, read from its file and sent with the request", false, "SetupToken");
	I_END_COMPONENT;

	// reimplemented (ISuperuserController)
	virtual bool SetSuperuserPassword(const QByteArray& password) const override;

	// reimplemented (ISuperuserSetupController)
	virtual SetupStatus GetSetupStatus(QString& errorMessage) const override;
	virtual bool CreateSuperuser(const QByteArray& password, const QByteArray& setupToken, QString& errorMessage) const override;

private:
	/**
		The token of a server on this machine, read from its file; empty without the reference \c SetupToken.
	*/
	QByteArray ReadLocalSetupToken() const;

private:
	I_REF(ibase::IApplicationInfo, m_applicationInfoCompPtr);
	I_ATTR(QString, m_superuserNameAttrPtr);
	I_ATTR(QString, m_superuserMailAttrPtr);
	I_REF(imtauth::ISetupTokenController, m_setupTokenCompPtr);
};


} // namespace imtauthgql


