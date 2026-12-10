// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtauth/imtauth.h>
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
		/// The boundary of the server request that read this access; absent when the request is unbounded
		bool hasPermissionBoundary = false;
		QByteArrayList permissionBoundary;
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


/**
	Collect permissions held for an access check, then restrict the expanded set by both request boundaries.
	Boundary membership is exact: an expanded management permission must itself be in every active boundary.
*/
inline QByteArrayList CollectBoundedHeldPermissions(
			const ISpaceAccessProvider::SpaceAccess& access,
			const QByteArrayList& applicablePermissions,
			const imtgql::IGqlContext* gqlContextPtr)
{
	QByteArrayList heldPermissions = imtauth::CollectHeldPermissions(access.permissions, access.organizationPermissions, applicablePermissions);
	if (gqlContextPtr != nullptr && gqlContextPtr->HasPermissionBoundary()){
		const QByteArrayList boundary = gqlContextPtr->GetPermissionBoundary();
		heldPermissions.removeIf([&boundary](const QByteArray& permission){ return !boundary.contains(permission); });
	}
	if (access.hasPermissionBoundary){
		const QByteArrayList& boundary = access.permissionBoundary;
		heldPermissions.removeIf([&boundary](const QByteArray& permission){ return !boundary.contains(permission); });
	}

	return heldPermissions;
}


} // namespace imtauthgql


