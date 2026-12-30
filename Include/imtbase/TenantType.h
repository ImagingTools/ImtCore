// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayView>
#include <QtCore/QString>


namespace imtbase
{


/**
	Kind of the tenant that owns data.
	TT_ORGANIZATION: an organization, the tenant ID is the ID of the organization.
	TT_USER: the personal space of a user outside of any organization, the tenant ID is the ID of the user.
	TT_SYSTEM: the space of the system documents, the tenant ID is \ref s_systemTenantId. No session works in it:
	everyone reads its documents, only the superuser changes them.
*/
enum TenantType
{
	TT_ORGANIZATION = 0,
	TT_USER = 1,
	TT_SYSTEM = 2
};


/**
	ID of the space of the system documents; not a UUID, so that it is never the ID of an organization or of a user.
*/
inline constexpr QByteArrayView s_systemTenantId("#System");


/**
	Kind of tenant of its stored value, as in the column "TenantType" of the tenant bindings.
	\return False for an unknown value; \a tenantType is then left as it is.
*/
inline bool TenantTypeFromInt(int value, TenantType& tenantType)
{
	switch (value){
	case TT_ORGANIZATION:
		tenantType = TT_ORGANIZATION;

		return true;
	case TT_USER:
		tenantType = TT_USER;

		return true;
	case TT_SYSTEM:
		tenantType = TT_SYSTEM;

		return true;
	default:
		break;
	}

	return false;
}


/**
	Name of the kind of tenant in the GraphQL schemas: "Organization", "User" or "System".
	\return False for an unknown kind; \a name is then left as it is.
*/
inline bool TenantTypeToString(TenantType tenantType, QString& name)
{
	switch (tenantType){
	case TT_ORGANIZATION:
		name = QStringLiteral("Organization");

		return true;
	case TT_USER:
		name = QStringLiteral("User");

		return true;
	case TT_SYSTEM:
		name = QStringLiteral("System");

		return true;
	}

	return false;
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

	if (name == QStringLiteral("System")){
		tenantType = TT_SYSTEM;

		return true;
	}

	return false;
}


} // namespace imtbase


