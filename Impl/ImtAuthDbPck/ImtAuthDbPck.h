// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauthdb/CRoleDatabaseDelegateComp.h>
#include <imtauthdb/CUserDatabaseDelegateComp.h>
#include <imtauthdb/CUserGroupDatabaseDelegateComp.h>
#include <imtauthdb/CUsersSessionsDatabaseDelegateComp.h>
#include <imtauthdb/CUsersSettingsDatabaseDelegateComp.h>
#include <imtauthdb/CUserConnectionDatabaseDelegateComp.h>
#include <imtauthdb/CSuperuserProviderComp.h>
#include <imtauthdb/CUsersSqlPathExtractorComp.h>
#include <imtauthdb/CUserActionDatabaseDelegateComp.h>
#include <imtauthdb/CPersonalAccessTokenDatabaseDelegateComp.h>
#include <imtauthdb/CProductCatalogDatabaseDelegateComp.h>
#include <imtauthdb/CExternalIdentityDatabaseDelegateComp.h>
#include <imtauthdb/CExternalLoginRecordDbDelegateComp.h>
#include <imtauthdb/CTenantDbDelegateComp.h>
#include <imtauthdb/CTenantMembershipDbDelegateComp.h>
#include <imtauthdb/COrganizationMemberProviderComp.h>
#include <imtauthdb/CContractAudienceComp.h>
#include <imtauthdb/CContractGroupMembersComp.h>
#include <imtauthdb/CContractJournalComp.h>
#include <imtauthdb/CTenantEntityBindingDbDelegateComp.h>
#include <imtauthdb/CDocumentTenantTransferComp.h>
#include <imtauthdb/CTenantInvitationDbDelegateComp.h>
#include <imtauthdb/CDocumentShareDbDelegateComp.h>
#include <imtauthdb/CContractDbDelegateComp.h>
#include <imtauthdb/CContractPartyCandidateProviderComp.h>
#include <imtauthdb/CCounterpartyProviderComp.h>
#include <imtauthdb/CContractGrantProviderComp.h>
#include <imtauthdb/CUserContractProviderComp.h>
#include <imtauthdb/CUserTenantConnectionsComp.h>
#include <imtauthdb/CUserContractProposalsComp.h>
#include <imtauthdb/CAddressBookProviderComp.h>
#include <imtauthdb/CContractPartyPrivateDbDelegateComp.h>
#include <imtauthdb/CContractMemberAcceptanceDbDelegateComp.h>
#include <imtauthdb/CContractEventDbDelegateComp.h>
#include <imtauthdb/CAuditMessageDbDelegateComp.h>
#include <imtauthdb/CPartyRoleDbDelegateComp.h>
#include <imtauthdb/CContractTypeDbDelegateComp.h>
#include <imtauthdb/CTenantDirectoryProfileDbDelegateComp.h>
#include <imtauthdb/CMfaCredentialDbDelegateComp.h>
#include <imtauthdb/CServerInstanceDbDelegateComp.h>
#include <imtauthdb/CTenantConnectionRequestDbDelegateComp.h>
#include <imtauthdb/CTenantConnectionCodeDbDelegateComp.h>
#include <imtauthdb/CTenantConnectionDbDelegateComp.h>
#include <imtauthdb/CCrossTenantMessageDbDelegateComp.h>
#include <imtauthdb/COrderRequestDbDelegateComp.h>
#include <imtauthdb/CPermissionPathMigrationComp.h>
#include <imtauthdb/COAuthRecordDbDelegateComp.h>

/**
	ImtAuthDbPck package
*/
namespace ImtAuthDbPck
{


typedef imtauthdb::CRoleDatabaseDelegateComp RoleDatabaseDelegate;
typedef imtauthdb::CUserDatabaseDelegateComp UserDatabaseDelegate;
typedef imtauthdb::CUserDatabaseDelegateComp SqliteUserDatabaseDelegate;
typedef imtauthdb::CUserGroupDatabaseDelegateComp UserGroupDatabaseDelegate;
typedef imtauthdb::CUserGroupDatabaseDelegateComp SqliteUserGroupDatabaseDelegate;
typedef imtauthdb::CUsersSessionsDatabaseDelegateComp UsersSessionsDatabaseDelegate;
typedef imtauthdb::CUsersSettingsDatabaseDelegateComp UsersSettingsDatabaseDelegate;
typedef imtauthdb::CUserConnectionDatabaseDelegateComp UserConnectionDatabaseDelegate;
typedef imtauthdb::CSuperuserProviderComp SuperuserProvider;
typedef imtauthdb::CRoleDatabaseDelegateComp SqlJsonRoleDatabaseDelegate;
typedef imtauthdb::CRoleDatabaseDelegateComp SqliteJsonRoleDatabaseDelegate;
typedef imtauthdb::CUsersSqlPathExtractorComp UsersSqlPathExtractor;
typedef imtauthdb::CUserActionDatabaseDelegateComp UserActionDatabaseDelegate;
typedef imtauthdb::CPersonalAccessTokenDatabaseDelegateComp PersonalAccessTokenDatabaseDelegate;
typedef imtauthdb::CProductCatalogDatabaseDelegateComp ProductCatalogDatabaseDelegate;
typedef imtauthdb::CExternalIdentityDatabaseDelegateComp ExternalIdentityDatabaseDelegate;
typedef imtauthdb::CExternalLoginRecordDbDelegateComp ExternalLoginRecordDatabaseDelegate;
typedef imtauthdb::CTenantDbDelegateComp TenantDatabaseDelegate;
typedef imtauthdb::CTenantMembershipDbDelegateComp TenantMembershipDatabaseDelegate;
typedef imtauthdb::COrganizationMemberProviderComp OrganizationMemberProvider;
typedef imtauthdb::CContractAudienceComp ContractAudience;
typedef imtauthdb::CContractGroupMembersComp ContractGroupMembers;
typedef imtauthdb::CContractJournalComp ContractJournal;
typedef imtauthdb::CTenantEntityBindingDbDelegateComp TenantEntityBindingDatabaseDelegate;
typedef imtauthdb::CDocumentTenantTransferComp DocumentTenantTransfer;
typedef imtauthdb::CTenantInvitationDbDelegateComp TenantInvitationDatabaseDelegate;
typedef imtauthdb::CDocumentShareDbDelegateComp DocumentShareDatabaseDelegate;
typedef imtauthdb::CContractDbDelegateComp ContractDatabaseDelegate;
typedef imtauthdb::CContractPartyCandidateProviderComp ContractPartyCandidateProvider;
typedef imtauthdb::CCounterpartyProviderComp CounterpartyProvider;
typedef imtauthdb::CContractGrantProviderComp ContractGrantProvider;
typedef imtauthdb::CUserContractProviderComp UserContractProvider;
typedef imtauthdb::CUserTenantConnectionsComp UserTenantConnections;
typedef imtauthdb::CUserContractProposalsComp UserContractProposals;
typedef imtauthdb::CAddressBookProviderComp AddressBookProvider;
typedef imtauthdb::CContractPartyPrivateDbDelegateComp ContractPartyPrivateDatabaseDelegate;
typedef imtauthdb::CContractMemberAcceptanceDbDelegateComp ContractMemberAcceptanceDatabaseDelegate;
typedef imtauthdb::CContractEventDbDelegateComp ContractEventDatabaseDelegate;
typedef imtauthdb::CAuditMessageDbDelegateComp AuditMessageDatabaseDelegate;
typedef imtauthdb::CPartyRoleDbDelegateComp PartyRoleDatabaseDelegate;
typedef imtauthdb::CContractTypeDbDelegateComp ContractTypeDatabaseDelegate;
typedef imtauthdb::CTenantDirectoryProfileDbDelegateComp TenantDirectoryProfileDatabaseDelegate;
typedef imtauthdb::CMfaCredentialDbDelegateComp MfaCredentialDatabaseDelegate;
typedef imtauthdb::CServerInstanceDbDelegateComp ServerInstanceDatabaseDelegate;
typedef imtauthdb::CTenantConnectionRequestDbDelegateComp TenantConnectionRequestDatabaseDelegate;
typedef imtauthdb::CTenantConnectionCodeDbDelegateComp TenantConnectionCodeDatabaseDelegate;
typedef imtauthdb::CTenantConnectionDbDelegateComp TenantConnectionDatabaseDelegate;
typedef imtauthdb::CCrossTenantMessageDbDelegateComp CrossTenantMessageDatabaseDelegate;
typedef imtauthdb::CPermissionPathMigrationComp PermissionPathMigration;
typedef imtauthdb::COrderRequestDbDelegateComp OrderRequestDatabaseDelegate;
typedef imtauthdb::COAuthRecordDbDelegateComp OAuthRecordDatabaseDelegate;


} // namespace ImtAuthDbPck

