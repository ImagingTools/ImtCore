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
	The members of an organization a portion at a time, searched by name.
*/
struct OrganizationMemberListRequest
{
	QByteArray tenantId;
	// A part of the name, case ignored; empty for all
	QString text;
	// Only the members, without the pending invitations and the external users
	bool isMembersOnly = false;
	// Only these users; empty for all
	QByteArrayList userIds;
	int offset = 0;
	// -1 for all to the end, 0 for the count only
	int count = -1;
};


struct OrganizationMemberRow
{
	enum Kind
	{
		K_INVITATION,
		K_MEMBER,
		// A user the organization created who is no member of it and has no pending invitation
		K_EXTERNAL
	};

	Kind kind = K_MEMBER;
	QByteArray userId;
	// The name of the user, its ID when the user is not found
	QString userName;
	// Of a member
	QByteArrayList organizationPermissions;
	// Of a pending invitation
	QByteArray invitationId;
	QByteArray invitedByUserId;
	QString invitedByName;
	QString createdAt;
	QString expiresAt;
};


struct OrganizationMemberPage
{
	QList<OrganizationMemberRow> rows;
	int totalCount = 0;
};


/**
	The members of an organization as its members page shows them: the pending invitations of the users not in it yet,
	then its active members and its owner, then the external users it created, each by name. The creator is no member unless it owns the organization.
	The cost depends on the portion, not on the number of the members.
*/
class IOrganizationMemberProvider: virtual public istd::IPolymorphic
{
public:
	/**
		\return False if the members could not be read.
	*/
	virtual bool ListOrganizationMembers(const OrganizationMemberListRequest& request, OrganizationMemberPage& page) const = 0;
};


} // namespace imtauth


