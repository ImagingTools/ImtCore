// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IOrganizationMemberProvider.h>
#include <imtdb/IDatabaseEngine.h>


namespace imtauthdb
{


/**
	The members of an organization read in SQL: the pending invitations, the active memberships, the owner and the users
	the organization created without making them members (the bindings of the creator), joined with
	the names of the users, searched, counted and cut into a portion by the database. The users must be in the database
	of the memberships, as the tenant filter of the users needs them too.
*/
class COrganizationMemberProviderComp:
			public ilog::CLoggerComponentBase,
			virtual public imtauth::IOrganizationMemberProvider
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(COrganizationMemberProviderComp);
		I_REGISTER_INTERFACE(imtauth::IOrganizationMemberProvider);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database of the memberships, the invitations, the organizations and the users", true, "DatabaseEngine");
		I_ASSIGN(m_membershipsTableNameAttrPtr, "MembershipsTableName", "Table of the memberships", true, "TenantMemberships");
		I_ASSIGN(m_invitationsTableNameAttrPtr, "InvitationsTableName", "Table of the invitations", true, "TenantInvitations");
		I_ASSIGN(m_tenantsTableNameAttrPtr, "TenantsTableName", "Table of the organizations", true, "Tenants");
		I_ASSIGN(m_usersTableNameAttrPtr, "UsersTableName", "Table of the users", true, "Users");
		I_ASSIGN(m_bindingsTableNameAttrPtr, "BindingsTableName", "Table of the tenant bindings, holding the organization that created a user", true, "TenantEntityBindings");
		I_ASSIGN(m_creatorBindingEntityTypeAttrPtr, "CreatorBindingEntityType", "Entity type of the bindings of the creating organization, as the users delegate writes them", true, "CreatedUsers");
	I_END_COMPONENT;

	// reimplemented (imtauth::IOrganizationMemberProvider)
	virtual bool ListOrganizationMembers(const imtauth::OrganizationMemberListRequest& request, imtauth::OrganizationMemberPage& page) const override;

private:
	/**
		The owner and the creator of the organization; \a isFound false when there is no such organization.
	*/
	bool ReadTenant(const QByteArray& tenantId, QByteArray& ownerId, QByteArray& creatorId, bool& isFound) const;
	// The rows of the organization, before the search: the columns Kind, InvitationId, UserId, UserName, OrgPermissions,
	// InvitedByUserId, InvitedByName, CreatedAt, ExpiresAt
	QString CreateRowsQuery(const QByteArray& tenantId, const QByteArray& ownerId, const QByteArray& creatorId, bool isMembersOnly) const;
	QString AsText(const QString& column) const;
	// A text ID as an ID of the users table: a UUID in PostgreSQL, NULL for a text that is no UUID
	QString AsUserId(const QString& textColumn) const;
	QString TableName(const QByteArray& tableName) const;
	bool IsPostgres() const;

private:
	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_ATTR(QByteArray, m_membershipsTableNameAttrPtr);
	I_ATTR(QByteArray, m_invitationsTableNameAttrPtr);
	I_ATTR(QByteArray, m_tenantsTableNameAttrPtr);
	I_ATTR(QByteArray, m_usersTableNameAttrPtr);
	I_ATTR(QByteArray, m_bindingsTableNameAttrPtr);
	I_ATTR(QByteArray, m_creatorBindingEntityTypeAttrPtr);
};


} // namespace imtauthdb


