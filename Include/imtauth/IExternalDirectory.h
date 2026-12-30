// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QStringList>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


class IExternalOidcProvider;


/**
	Directory of the accounts of an external identity provider (e.g. Microsoft Graph for Microsoft Entra ID),
	asked by the server itself, without the user: the groups of an account that the token cannot carry, and whether
	the account still exists and may sign in.

	\ingroup Authorization
*/
class IExternalDirectory: virtual public istd::IPolymorphic
{
public:
	enum AccountState
	{
		/**
			The directory could not tell, e.g. it cannot be reached. Nothing is changed for the account.
		*/
		AS_UNKNOWN,
		AS_ENABLED,
		/**
			The account exists, but may not sign in.
		*/
		AS_DISABLED,
		/**
			The directory answered that the account does not exist.
		*/
		AS_DELETED
	};

	/**
		True if the directory knows the accounts of the provider.
	*/
	virtual bool IsDirectoryOf(const IExternalOidcProvider& provider) const = 0;

	/**
		Groups of the account, in the form of the groups claim of the provider.
		\param subject	the account identifier (IExternalOidcProvider::GetSubjectClaim).
	*/
	virtual bool ReadGroups(const IExternalOidcProvider& provider, const QString& subject, QStringList& groups, QString& errorMessage) const = 0;

	virtual AccountState ReadAccountState(const IExternalOidcProvider& provider, const QString& subject, QString& errorMessage) const = 0;
};


} // namespace imtauth


