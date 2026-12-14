// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QString>


namespace imtbase
{


/**
	Kind of the tenant that owns data.
	TT_ORGANIZATION: an organization, the tenant ID is the ID of the organization.
	TT_USER: the personal space of a user outside of any organization, the tenant ID is the ID of the user.
*/
enum TenantType
{
	TT_ORGANIZATION = 0,
	TT_USER = 1
};


/**
	Name of the kind of tenant in the GraphQL schemas: "Organization" or "User".
*/
inline QString TenantTypeToString(TenantType tenantType)
{
	return (tenantType == TT_USER) ? QStringLiteral("User") : QStringLiteral("Organization");
}


/**
	Kind of tenant of its name in the GraphQL schemas.
	\return False for an unknown name; \a tenantType is then left as it is.
*/
inline bool TenantTypeFromString(const QString& name, TenantType& tenantType)
{
	if (name == QStringLiteral("Organization")){
		tenantType = TT_ORGANIZATION;

		return true;
	}

	if (name == QStringLiteral("User")){
		tenantType = TT_USER;

		return true;
	}

	return false;
}


} // namespace imtbase


