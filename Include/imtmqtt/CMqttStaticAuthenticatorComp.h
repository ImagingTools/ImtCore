// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QHash>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtmqtt/IMqttAuthenticator.h>


namespace imtmqtt
{


/**
	Authenticator with the user names and the password hashes set in the composition, for tests, test benches and a few
	service clients. The passwords themselves are never kept: the composition has the SHA-256 of each password as
	64 hexadecimal digits, in any case.
	A client is accepted if it has a user name of the list and a password whose SHA-256 is the hash of the user.
	A wrong password, a missing password and an unknown user name give AR_BAD_CREDENTIALS; the log says which, without
	the password. The component is used from many threads; the list is read once when it is created.
*/
class CMqttStaticAuthenticatorComp:
			public ilog::CLoggerComponentBase,
			virtual public IMqttAuthenticator
{
public:
	using BaseClass = ilog::CLoggerComponentBase;

	I_BEGIN_COMPONENT(CMqttStaticAuthenticatorComp);
		I_REGISTER_INTERFACE(IMqttAuthenticator);
		I_ASSIGN_MULTI_0(m_userNamesAttrPtr, "UserNames", "User names of the clients", true);
		I_ASSIGN_MULTI_0(m_passwordHashesAttrPtr, "PasswordHashes", "SHA-256 of the password of each user as 64 hexadecimal digits, in the order of the user names", true);
	I_END_COMPONENT;

	// reimplemented (imtmqtt::IMqttAuthenticator)
	virtual AuthResult Authenticate(
				const CMqttClientInfo& clientInfo,
				bool hasPassword,
				const QByteArray& password) const override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	I_MULTIATTR(QByteArray, m_userNamesAttrPtr);
	I_MULTIATTR(QByteArray, m_passwordHashesAttrPtr);

	/**
		SHA-256 of the password (raw 32 bytes) by the user name, set when the component is created.
	*/
	QHash<QByteArray, QByteArray> m_passwordHashes;
};


} // namespace imtmqtt

