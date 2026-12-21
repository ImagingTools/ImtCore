// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "ImtAuthDbPck.h"


// ACF includes
#include <icomp/export.h>


namespace ImtAuthDbPck
{


I_EXPORT_PACKAGE(
			"ImtAuthDbPck",
			"Database-related authorization component package",
			IM_PROJECT("\"ImagingTools Core Framework\"") IM_COMPANY("ImagingTools"));

I_EXPORT_COMPONENT(
			RoleDatabaseDelegate,
			"Role object delegate for SQL table",
			"SQL Role Delegate");

I_EXPORT_COMPONENT(
			UserDatabaseDelegate,
			"User object delegate for SQL table",
			"SQL User Delegate");

I_EXPORT_COMPONENT(
			SqliteUserDatabaseDelegate,
			"User object delegate for SQLite table",
			"SQL SQLite User Delegate");

I_EXPORT_COMPONENT(
			UserGroupDatabaseDelegate,
			"User group object delegate for SQL table",
			"SQL User Group Delegate");

I_EXPORT_COMPONENT(
			SqliteUserGroupDatabaseDelegate,
			"User group object delegate for SQLite table",
			"SQL SQLite User Group Delegate");

I_EXPORT_COMPONENT(
			UsersSessionsDatabaseDelegate,
			"User sessions delegate for SQL table",
			"SQL User Session Delegate");

I_EXPORT_COMPONENT(
			UsersSettingsDatabaseDelegate,
			"User settings delegate for SQL table",
			"SQL User Settings Delegate");

I_EXPORT_COMPONENT(
			UserConnectionDatabaseDelegate,
			"Last sign-in of the users, one row per user",
			"SQL User Connection Last Sign-in Delegate");

I_EXPORT_COMPONENT(
			SuperuserProvider,
			"Superuser provider",
			"SQL User su Superuser SuperUser admin");

I_EXPORT_COMPONENT(
			SqlJsonRoleDatabaseDelegate,
			"Role object json delegate for SQL table",
			"SQL JSON Role Delegate");

I_EXPORT_COMPONENT(
			SqliteJsonRoleDatabaseDelegate,
			"Role object json delegate for SQLite table",
			"SQL SQLite JSON Role Delegate");

I_EXPORT_COMPONENT(
			UsersSqlPathExtractor,
			"Users sql path extractor",
			"Users Sql Path Extractor");

I_EXPORT_COMPONENT(
			UserActionDatabaseDelegate,
			"User action database delegate",
			"User Action Database Delegate");

I_EXPORT_COMPONENT(
			ProductCatalogDatabaseDelegate,
			"Product catalog and permission snapshot database delegate",
			"SQL Product Catalog Snapshot Delegate");

I_EXPORT_COMPONENT(
			PersonalAccessTokenDatabaseDelegate,
			"Personal access token database delegate",
			"Personal Access Token Database Delegate");

I_EXPORT_COMPONENT(
			ExternalIdentityDatabaseDelegate,
			"External identity link database delegate",
			"External Identity Database Delegate OIDC");

I_EXPORT_COMPONENT(
			ExternalLoginRecordDatabaseDelegate,
			"Pending external logins and external sessions shared by the instances of a server",
			"External Login Record Database Delegate OIDC Cluster");

I_EXPORT_COMPONENT(
			TenantDatabaseDelegate,
			"Tenant database delegate",
			"Tenant Database Delegate");


I_EXPORT_COMPONENT(
			TenantMembershipDatabaseDelegate,
			"SQL delegate for tenant memberships (hydration, INSERT/UPDATE/DELETE)",
			"Tenant Membership Database Delegate");

I_EXPORT_COMPONENT(
			OrganizationMemberProvider,
			"Members and pending invitations of an organization, searched by name in the database of the memberships",
			"Organization Member Provider");

I_EXPORT_COMPONENT(
			ContractAudience,
			"The users the contracts with people address, a page at a time in the database of the users and the answers",
			"Contract Audience Users People");

I_EXPORT_COMPONENT(
			ContractGroupMembers,
			"The users of the groups of the internal contracts with their answers, a page at a time in the database of the users",
			"Contract Group Members Users");

I_EXPORT_COMPONENT(
			ContractJournal,
			"The journals of the contracts, a page at a time in the database, with the privacy of the records",
			"Contract Journal Events");

I_EXPORT_COMPONENT(
			TenantEntityBindingDatabaseDelegate,
			"SQL delegate for tenant entity bindings (hydration, INSERT/DELETE)",
			"Tenant Entity Binding Database Delegate");

I_EXPORT_COMPONENT(
			DocumentTenantTransfer,
			"Moves the documents of an SQL collection between spaces in the tenant entity bindings",
			"Document Tenant Transfer Organization Personal Space");

I_EXPORT_COMPONENT(
			DocumentPublication,
			"Publishes the documents of an SQL collection to all users and organizations, read-only or editable, removable or not",
			"Document Publication Public Read-Only Removable");

I_EXPORT_COMPONENT(
			TenantInvitationDatabaseDelegate,
			"SQL delegate for tenant invitations (hydration, INSERT/UPDATE/DELETE)",
			"Tenant Invitation Database Delegate");


I_EXPORT_COMPONENT(
			DocumentShareDatabaseDelegate,
			"SQL delegate for document shares between tenants",
			"Document Share Database Delegate");

I_EXPORT_COMPONENT(
			ContractDatabaseDelegate,
			"SQL delegate of the contracts and the index of their parties",
			"Contract Database Delegate");

I_EXPORT_COMPONENT(
			ContractPartyCandidateProvider,
			"Candidates for the parties of a contract, searched by name in the database of the contracts",
			"Contract Party Candidate Provider");

I_EXPORT_COMPONENT(
			CounterpartyProvider,
			"Counterparties of an organization, counted in the database of the contracts",
			"Counterparty Provider");

I_EXPORT_COMPONENT(
			ContractGrantProvider,
			"Permissions the contracts give to the groups of a user, selected in the database of the contracts",
			"Contract Grant Provider");

I_EXPORT_COMPONENT(
			UserContractProvider,
			"Contracts of a user from every organization, read in the database of the contracts",
			"User Contract Provider");

I_EXPORT_COMPONENT(
			UserTenantConnections,
			"Connections of the users to the organizations and their requests, in the database of the users and the organizations",
			"User Tenant Connections");

I_EXPORT_COMPONENT(
			UserContractProposals,
			"Contracts the users propose to the organizations, in the database of the users and the organizations",
			"User Contract Proposals");

I_EXPORT_COMPONENT(
			AddressBookProvider,
			"Address book of an organization, its pending requests and its partners read a portion at a time in the database",
			"Address Book Provider");

I_EXPORT_COMPONENT(
			ContractPartyPrivateDatabaseDelegate,
			"SQL delegate of the records the parties of the contracts keep for themselves",
			"Contract Party Private Database Delegate");

I_EXPORT_COMPONENT(
			ContractMemberAcceptanceDatabaseDelegate,
			"SQL delegate of the answers of the users of the groups to the internal contracts",
			"Contract Member Acceptance Database Delegate");

I_EXPORT_COMPONENT(
			ContractEventDatabaseDelegate,
			"SQL delegate of the journals of the contracts",
			"Contract Event Database Delegate");

I_EXPORT_COMPONENT(
			PartyRoleDatabaseDelegate,
			"SQL delegate of the roles of the parties of the organizations",
			"Party Role Database Delegate");

I_EXPORT_COMPONENT(
			ContractTypeDatabaseDelegate,
			"SQL delegate of the types of contracts of the organizations",
			"Contract Type Database Delegate");

I_EXPORT_COMPONENT(
			TenantDirectoryProfileDatabaseDelegate,
			"SQL delegate of the profiles of the organizations in the directory",
			"Tenant Directory Profile Database Delegate");

I_EXPORT_COMPONENT(
			MfaCredentialDatabaseDelegate,
			"SQL delegate of the second factors of the users",
			"MFA TOTP Second Factor Database Delegate");

I_EXPORT_COMPONENT(
			ServerInstanceDatabaseDelegate,
			"SQL delegate of the servers of products that registered themselves",
			"Server Instance Enrollment Database Delegate");

I_EXPORT_COMPONENT(
			TenantConnectionRequestDatabaseDelegate,
			"SQL delegate for tenant connection requests (hydration, INSERT/UPDATE/DELETE)",
			"Tenant Connection Request Database Delegate");

I_EXPORT_COMPONENT(
			TenantConnectionCodeDatabaseDelegate,
			"SQL delegate for tenant connection codes (hydration, INSERT/UPDATE/DELETE)",
			"Tenant Connection Code Database Delegate");

I_EXPORT_COMPONENT(
			TenantConnectionDatabaseDelegate,
			"SQL delegate for tenant connections (hydration, INSERT/UPDATE/DELETE)",
			"Tenant Connection Database Delegate");


I_EXPORT_COMPONENT(
			CrossTenantMessageDatabaseDelegate,
			"SQL delegate for cross-tenant messages (hydration, INSERT/UPDATE/DELETE)",
			"Cross Tenant Message Database Delegate");

I_EXPORT_COMPONENT(
			OrderRequestDatabaseDelegate,
			"SQL delegate for order requests (hydration, INSERT/UPDATE/DELETE)",
			"Order Request Database Delegate");

I_EXPORT_COMPONENT(
			OAuthRecordDatabaseDelegate,
			"SQL delegate of the records of the OAuth authorization server (clients, grants)",
			"OAuth Record Database Delegate");

I_EXPORT_COMPONENT(
			PermissionPathMigration,
			"Database migration step that rewrites permissions stored by feature id as full feature paths",
			"Permission Path Migration");

} // namespace ImtAuthDbPck

