// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


class IUserInfo;


/**
	Gives new organizations the roles of the templates their product published, on the authorization server.
	The roles are created once and belong to the organization afterwards: a changed or removed role stays as it is, and a
	later version of the templates changes no organization that exists.
	Without templates of the product every method does nothing.
*/
class IStandardRoleManager: virtual public istd::IPolymorphic
{
public:
	/**
		Create the roles in a new organization that is stored already. A role gets what the organization may give; a role left
		without permissions is not created.
		\param productId The product the organization is created from: only its roles are created.
		\param languageId The language of the names; the first name of a template if it has none in this language.
		\param arePermissionsChosen False if nobody chose the permissions of the organization: it gets those of the roles as well,
			as far as its parent has them.
		\return False if the organization could not be set up completely. The reason is logged.
	*/
	virtual bool SetUpOrganization(
				const QByteArray& tenantId,
				const QByteArray& productId,
				const QByteArray& languageId,
				bool arePermissionsChosen) const = 0;

	/**
		Add the default roles chosen at creation to an active member who holds no role of the organization, neither directly
		nor through a group. The user must carry the stored object UUID. The owner receives no default role.
		\return True if the user was changed; the caller stores it.
	*/
	virtual bool AddDefaultRoles(const QByteArray& tenantId, IUserInfo& user) const = 0;

	/**
		Create the first organization of a server that has none, if the templates of the product name it. It gets every
		permission of the product, and the superuser owns it.
		\return ID of the root organization of the product, empty if there is none.
	*/
	virtual QByteArray EnsureRootOrganization(const QByteArray& productId) const = 0;
};


} // namespace imtauth

