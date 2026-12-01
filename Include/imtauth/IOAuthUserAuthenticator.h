// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QList>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	Signs in the users of the OAuth authorization server. The server shows the sign-in page; this interface
	checks the credentials with the rules of the application (lockout, disabled accounts, expired passwords,
	LDAP) and tells, outside of any organization and in each organization open to the user, the permissions the user
	could give a personal access token of the product there.

	\ingroup imtauth
*/
class IOAuthUserAuthenticator: virtual public istd::IPolymorphic
{
public:
	enum AuthenticationStatus
	{
		/// The user is signed in
		AS_OK,
		/// The credentials are wrong or the account may not sign in; the message tells the user
		AS_REFUSED,
		/// The check could not be done; nothing is known about the credentials
		AS_FAILED
	};

	/**
		Where the tokens of the user can work: outside of any organization, or in one organization of the user.
	*/
	struct Organization
	{
		/// Empty outside of any organization
		QByteArray tenantId;
		/// Name shown to the user
		QString name;
		/// The permissions of the user in the product there: the boundary of the tokens issued for it
		QByteArrayList permissions;
	};

	struct AuthenticationResult
	{
		AuthenticationStatus status = AS_FAILED;
		QByteArray userId;
		/// Outside of any organization first, then the organizations open to the user in the product; each with its permissions
		QList<Organization> organizations;
		/// Message for the user, without technical details
		QString message;
	};

	/**
		Check the credentials of a user for a product.
	*/
	virtual AuthenticationResult Authenticate(const QString& login, const QString& password, const QByteArray& productId) const = 0;

	/**
		Check whether the bearer of an access token may register confidential clients.
	*/
	virtual bool CanManageClients(const QByteArray& accessToken) const = 0;
};


} // namespace imtauth


