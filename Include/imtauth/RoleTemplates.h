// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QList>
#include <QtCore/QString>


namespace imtauth
{


/// Additional tenant binding of the role chosen at creation. Its ordinary "Roles" binding still determines ownership.
inline const QByteArray s_defaultRoleEntityType = QByteArrayLiteral("OrganizationDefaultRoles");


/**
	Name of a template in one language.
*/
struct RoleTemplateName
{
	QByteArray languageId;
	QString name;
};


/**
	A role every new organization of a product starts with. The permissions are full paths of leaves, without wildcards.
*/
struct RoleTemplate
{
	/**
		Role ID of the created role, unique in the set.
	*/
	QByteArray roleId;

	/**
		The first name is used for a language that is not listed.
	*/
	QList<RoleTemplateName> names;
	QByteArrayList permissions;

	/**
		Given to the role in the root organization only, in addition to the permissions.
	*/
	QByteArrayList rootPermissions;

	/**
		The role is created in the root organization only.
	*/
	bool isRootOnly = false;
};


/**
	The roles a product gives to its new organizations. An empty set creates nothing.
*/
struct RoleTemplateSet
{
	QList<RoleTemplate> roles;

	/**
		Role ID of the role a new member gets who has none; empty if a member without a role stays without it.
	*/
	QByteArray defaultRoleId;

	/**
		Name of the organization created on a server that has none yet; empty if the product creates none.
	*/
	QString rootOrganizationName;
};


} // namespace imtauth

