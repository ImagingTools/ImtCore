// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtbase/TenantType.h>
#include <imtgql/CGqlRequest.h>


namespace imtauthgql
{


/**
	What the user of a request may do in a space of data other than the one of its session: an organization or a personal space.
	The own organizations (the ownership, the creation, an active membership) and the own personal space give access;
	the superuser has access to every existing space. Contracts give no access here.
*/
class ISpaceAccessProvider: virtual public istd::IPolymorphic
{
public:
	struct SpaceAccess
	{
		bool hasAccess = false;
		/// Permissions of the product of the request in the space
		QByteArrayList permissions;
		/// Permissions inside the organization: all of them for its owner and its creator, those of the membership for a member
		QByteArrayList organizationPermissions;
		/// Permissions available to the organization, the bound of what is held in it; empty for a personal space
		QByteArrayList tenantPermissions;
		/// Why there is no access
		QString errorMessage;
	};

	/**
		Get the access of the user of the request to the space.
		\return False if the access could not be read; \a access then gives none.
	*/
	virtual bool GetSpaceAccess(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArray& tenantId,
				imtbase::TenantType tenantType,
				SpaceAccess& access) const = 0;
};


} // namespace imtauthgql


