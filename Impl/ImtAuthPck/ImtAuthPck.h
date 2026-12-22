// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/TModelCompWrap.h>
#include <icomp/TMakeComponentWrap.h>

// ImtCore includes
#include <imtauth/CRoleComp.h>
#include <imtauth/CConnectedProductComp.h>
#include <imtauth/CConnectedProductDocumentNameProviderComp.h>
#include <imtauth/CConnectedClientProductCatalogComp.h>
#include <imtauth/CConnectedProductDocumentValidatorComp.h>
#include <imtauth/CProductPermissionSnapshotComp.h>
#include <imtauth/CRoleMetaInfoCreatorComp.h>
#include <imtauth/CUserInfoMetaInfoCreatorComp.h>
#include <imtauth/CUserInfoComp.h>
#include <imtauth/CUserGroupInfoComp.h>
#include <imtauth/CRoleCollectionAdapterComp.h>
#include <imtauth/CCheckPermissionCompBase.h>
#include <imtauth/CCheckPermissionOrComp.h>
#include <imtauth/CUserSettingsComp.h>
#include <imtauth/CUserGroupInfoProviderComp.h>
#include <imtauth/CUserCollectionAdapterComp.h>
#include <imtauth/CSessionInfo.h>
#include <imtauth/CLdapUserCollectionControllerComp.h>
#include <imtauth/CLdapCredentialControllerComp.h>
#include <imtauth/CCredentialControllerComp.h>
#include <imtauth/CAccountLockoutControllerComp.h>
#include <imtauth/CPendingConfirmationStoreComp.h>
#include <imtauth/CSecurityAuditLogComp.h>
#include <imtauth/CAuditLogComp.h>
#include <imtauth/CAuditMessageComp.h>
#include <imtauth/CSetupTokenComp.h>
#include <imtauth/CSettingsAuditComp.h>
#include <imtauth/CPasswordPolicyControllerComp.h>
#include <imtauth/CLdapUserGroupSynchronizerComp.h>
#include <imtauth/CUserChangeGeneratorComp.h>
#include <imtauth/CRoleChangeGeneratorComp.h>
#include <imtauth/CUserGroupChangeGeneratorComp.h>
#include <imtauth/CUserVerification.h>
#include <imtauth/CUserVerificationControllerComp.h>
#include <imtauth/CUserVerificationCodeSenderComp.h>
#include <imtauth/CJwtSessionControllerComp.h>
#include <imtauth/CUserConnectionInfo.h>
#include <imtauth/CUserActionMetaInfoCreatorComp.h>
#include <imtauth/CUserActionManagerComp.h>
#include <imtauth/CPersonalAccessToken.h>
#include <imtauth/CPersonalAccessTokenManagerComp.h>
#include <imtauth/COAuthRecord.h>
#include <imtauth/CPersonalAccessTokenMetaInfoCreatorComp.h>
#include <imtauth/CExternalIdentity.h>
#include <imtauth/CMfaCredential.h>
#include <imtauth/CServerInstance.h>
#include <imtauth/CMfaManagerComp.h>
#include <imtauth/CExternalIdentityManagerComp.h>
#include <imtauth/CExternalLoginControllerComp.h>
#include <imtauth/CGoogleOidcProviderComp.h>
#include <imtauth/CAppleOidcProviderComp.h>
#include <imtauth/CFacebookOidcProviderComp.h>
#include <imtauth/CGenericOidcProviderComp.h>
#include <imtauth/CMicrosoftOidcProviderComp.h>
#include <imtauth/CMicrosoftGraphDirectoryComp.h>
#include <imtauth/CExternalAccountSyncComp.h>
#include <imtauth/CJsonOidcProviderListComp.h>
#include <imtauth/CExternalLoginRecord.h>
#include <imtauth/CUserRecentActionComp.h>
#include <imtauth/CTenantInfoComp.h>
#include <imtauth/CTenantManagerComp.h>
#include <imtauth/CTenantMembershipComp.h>
#include <imtauth/CTenantMembershipManagerComp.h>
#include <imtauth/CTenantEntityBindingComp.h>
#include <imtauth/CTenantEntityBindingManagerComp.h>
#include <imtauth/CTenantInvitationComp.h>
#include <imtauth/CTenantInvitationManagerComp.h>
#include <imtauth/CDocumentShareInfoComp.h>
#include <imtauth/CDocumentShareManagerComp.h>
#include <imtauth/CContractInfoComp.h>
#include <imtauth/CContractPartyPrivateInfoComp.h>
#include <imtauth/CContractMemberAcceptanceComp.h>
#include <imtauth/CContractEventInfoComp.h>
#include <imtauth/CContractManagerComp.h>
#include <imtauth/CContractReminderComp.h>
#include <imtauth/CContractRelationshipProviderComp.h>
#include <imtauth/CContractDelegatedAccessComp.h>
#include <imtauth/CPartyRoleInfoComp.h>
#include <imtauth/CSystemPartyRoleComp.h>
#include <imtauth/CPartyRoleCatalogComp.h>
#include <imtauth/CPartyRoleTemplateSyncComp.h>
#include <imtauth/CContractMemberSyncComp.h>
#include <imtauth/CContractTypeInfoComp.h>
#include <imtauth/CSystemContractTypeComp.h>
#include <imtauth/CContractTypeCatalogComp.h>
#include <imtauth/CTenantDirectoryProfileComp.h>
#include <imtauth/CTenantDirectoryComp.h>
#include <imtauth/CTenantConnectionRequestComp.h>
#include <imtauth/CTenantConnectionRequestManagerComp.h>
#include <imtauth/CTenantConnectionCodeComp.h>
#include <imtauth/CTenantConnectionComp.h>
#include <imtauth/CCrossTenantMessageComp.h>
#include <imtauth/CCrossTenantMessageProjectionComp.h>
#include <imtauth/CCrossTenantMessageBrokerComp.h>
#include <imtauth/COrderRequestComp.h>
#include <imtauth/COrderRequestHandlerComp.h>
#include <imtauth/CTenantDocumentNameProviderComp.h>
#include <imtauth/CRoleDocumentNameProviderComp.h>
#include <imtauth/CUserDocumentNameProviderComp.h>
#include <imtauth/CUserGroupDocumentNameProviderComp.h>
#include <imtauth/CTenantDocumentValidatorComp.h>
#include <imtauth/CRoleDocumentValidatorComp.h>
#include <imtauth/CUserDocumentValidatorComp.h>
#include <imtauth/CUserGroupDocumentValidatorComp.h>
#include <imtauth/COrganizationsPermissionsProviderComp.h>


namespace ImtAuthPck
{


typedef icomp::TModelCompWrap<imtauth::CRoleComp> Role;
typedef icomp::TModelCompWrap<imtauth::CConnectedProductComp> ConnectedProduct;
typedef imtauth::CConnectedProductDocumentValidatorComp ConnectedProductDocumentValidator;
typedef imtauth::CConnectedProductDocumentNameProviderComp ConnectedProductDocumentNameProvider;
typedef icomp::TModelCompWrap<imtauth::CProductPermissionSnapshotComp> ProductPermissionSnapshot;
typedef imtauth::CRoleMetaInfoCreatorComp RoleMetaInfoCreator;
typedef icomp::TModelCompWrap<imtauth::CUserInfoComp> UserInfo;
typedef icomp::TModelCompWrap<
			icomp::TMakeComponentWrap<
				imtauth::CIdentifiableUserVerificationInfo,
				imtauth::IUserVerification,
				iser::ISerializable,
				istd::IChangeable>> UserVerification;
typedef icomp::TModelCompWrap<imtauth::CUserGroupInfoComp> UserGroupInfo;
typedef imtauth::CUserInfoMetaInfoCreatorComp UserInfoMetaInfoCreator;
typedef imtauth::CRoleCollectionAdapterComp RoleCollectionAdapter;
typedef imtauth::CUserCollectionAdapterComp UserCollectionAdapter;
typedef imtauth::CCheckPermissionCompBase CheckPermissions;
typedef imtauth::COrganizationsPermissionsProviderComp OrganizationsPermissionsProvider;
typedef imtauth::CConnectedClientProductCatalogComp ConnectedClientProductCatalog;
typedef imtauth::CCheckPermissionOrComp CheckPermissionOr;
typedef icomp::TModelCompWrap<imtauth::CUserSettingsComp> UserSettings;
typedef imtauth::CUserGroupInfoProviderComp UserGroupInfoProvider;
typedef icomp::TModelCompWrap<
			icomp::TMakeComponentWrap <
						imtauth::CSessionInfo,
						imtauth::ISession,
						iser::IObject,
						iser::ISerializable,
						istd::IChangeable>> SessionInfo;
typedef imtauth::CLdapUserCollectionControllerComp LdapUserCollectionController;
typedef imtauth::CCredentialControllerComp CredentialController;
typedef imtauth::CPasswordPolicyControllerComp PasswordPolicy;
typedef imtauth::CLdapCredentialControllerComp LdapCredentialController;
typedef imtauth::CAccountLockoutControllerComp AccountLockoutController;
typedef imtauth::CPendingConfirmationStoreComp PendingConfirmationStore;
typedef imtauth::CSecurityAuditLogComp SecurityAuditLog;
typedef imtauth::CAuditLogComp AuditLog;
typedef icomp::TModelCompWrap<imtauth::CAuditMessageComp> AuditMessage;
typedef imtauth::CSetupTokenComp SetupToken;
typedef imtauth::CSettingsAuditComp SettingsAudit;
typedef imtauth::CLdapUserGroupSynchronizerComp LdapUserGroupSynchronizer;
typedef imtauth::CUserChangeGeneratorComp UserChangeGenerator;
typedef imtauth::CRoleChangeGeneratorComp RoleChangeGenerator;
typedef imtauth::CUserGroupChangeGeneratorComp UserGroupChangeGenerator;
typedef imtauth::CUserVerificationControllerComp UserVerificationController;
typedef imtauth::CUserVerificationCodeSenderComp UserVerificationCodeSender;
typedef imtauth::CJwtSessionControllerComp JwtSessionController;
typedef icomp::TModelCompWrap<
			icomp::TMakeComponentWrap<
						imtauth::CUserConnectionInfo,
						imtauth::IUserConnectionInfo,
						iser::ISerializable,
						istd::IChangeable>> UserConnectionInfo;
typedef imtauth::CUserActionMetaInfoCreatorComp UserActionMetaInfoCreator;
typedef imtauth::CUserActionManagerComp UserActionManager;
typedef icomp::TModelCompWrap<
			icomp::TMakeComponentWrap <
						imtauth::CPersonalAccessToken,
						imtauth::IPersonalAccessToken,
						iser::ISerializable,
						istd::IChangeable>> PersonalAccessToken;
typedef icomp::TModelCompWrap<imtauth::CPersonalAccessTokenManagerComp> PersonalAccessTokenManager;
typedef imtauth::CPersonalAccessTokenMetaInfoCreatorComp PersonalAccessTokenMetaInfoCreator;
typedef icomp::TModelCompWrap<imtauth::COAuthRecordComp> OAuthRecord;
typedef icomp::TModelCompWrap<
			icomp::TMakeComponentWrap <
						imtauth::CExternalIdentity,
						imtauth::IExternalIdentity,
						iser::ISerializable,
						istd::IChangeable>> ExternalIdentity;
typedef imtauth::CExternalIdentityManagerComp ExternalIdentityManager;
typedef icomp::TModelCompWrap<
			icomp::TMakeComponentWrap <
						imtauth::CIdentifiableMfaCredential,
						imtauth::IMfaCredential,
						iser::ISerializable,
						istd::IChangeable>> MfaCredential;
typedef icomp::TModelCompWrap<
			icomp::TMakeComponentWrap <
						imtauth::CIdentifiableServerInstance,
						imtauth::IServerInstance,
						iser::ISerializable,
						istd::IChangeable>> ServerInstance;
typedef imtauth::CMfaManagerComp MfaManager;
typedef imtauth::CExternalLoginControllerComp ExternalLoginController;
typedef imtauth::CGoogleOidcProviderComp GoogleOidcProvider;
typedef imtauth::CAppleOidcProviderComp AppleOidcProvider;
typedef imtauth::CFacebookOidcProviderComp FacebookOidcProvider;
typedef imtauth::CGenericOidcProviderComp GenericOidcProvider;
typedef imtauth::CMicrosoftOidcProviderComp MicrosoftOidcProvider;
typedef imtauth::CMicrosoftGraphDirectoryComp MicrosoftGraphDirectory;
typedef imtauth::CExternalAccountSyncComp ExternalAccountSync;
typedef imtauth::CJsonOidcProviderListComp JsonOidcProviderList;
typedef icomp::TModelCompWrap<
			icomp::TMakeComponentWrap <
						imtauth::CExternalLoginRecord,
						iser::ISerializable,
						istd::IChangeable>> ExternalLoginRecord;
typedef icomp::TModelCompWrap<imtauth::CUserRecentActionComp> UserRecentAction;
typedef icomp::TModelCompWrap<imtauth::CTenantInfoComp> TenantInfo;
typedef icomp::TModelCompWrap<imtauth::CTenantManagerComp> TenantManager;
typedef icomp::TModelCompWrap<imtauth::CTenantMembershipComp> TenantMembershipInfo;
typedef icomp::TModelCompWrap<imtauth::CTenantMembershipManagerComp> TenantMembershipManager;
typedef icomp::TModelCompWrap<imtauth::CTenantEntityBindingComp> TenantEntityBindingInfo;
typedef icomp::TModelCompWrap<imtauth::CTenantEntityBindingManagerComp> TenantEntityBindingManager;
typedef icomp::TModelCompWrap<imtauth::CTenantInvitationComp> TenantInvitationInfo;
typedef icomp::TModelCompWrap<imtauth::CTenantInvitationManagerComp> TenantInvitationManager;
typedef icomp::TModelCompWrap<imtauth::CDocumentShareInfoComp> DocumentShareInfo;
typedef icomp::TModelCompWrap<imtauth::CDocumentShareManagerComp> DocumentShareManager;
typedef icomp::TModelCompWrap<imtauth::CContractInfoComp> ContractInfo;
typedef icomp::TModelCompWrap<imtauth::CContractPartyPrivateInfoComp> ContractPartyPrivateInfo;
typedef icomp::TModelCompWrap<imtauth::CContractMemberAcceptanceComp> ContractMemberAcceptance;
typedef icomp::TModelCompWrap<imtauth::CContractEventInfoComp> ContractEventInfo;
typedef icomp::TModelCompWrap<imtauth::CContractManagerComp> ContractManager;
typedef imtauth::CContractReminderComp ContractReminder;
typedef imtauth::CContractRelationshipProviderComp ContractRelationshipProvider;
typedef imtauth::CContractDelegatedAccessComp ContractDelegatedAccess;
typedef icomp::TModelCompWrap<imtauth::CPartyRoleInfoComp> PartyRoleInfo;
typedef icomp::TModelCompWrap<imtauth::CSystemPartyRoleComp> SystemPartyRole;
typedef icomp::TModelCompWrap<imtauth::CPartyRoleCatalogComp> PartyRoleCatalog;
typedef imtauth::CPartyRoleTemplateSyncComp PartyRoleTemplateSync;
typedef imtauth::CContractMemberSyncComp ContractMemberSync;
typedef icomp::TModelCompWrap<imtauth::CContractTypeInfoComp> ContractTypeInfo;
typedef icomp::TModelCompWrap<imtauth::CSystemContractTypeComp> SystemContractType;
typedef icomp::TModelCompWrap<imtauth::CContractTypeCatalogComp> ContractTypeCatalog;
typedef icomp::TModelCompWrap<imtauth::CTenantDirectoryProfileComp> TenantDirectoryProfile;
typedef icomp::TModelCompWrap<imtauth::CTenantDirectoryComp> TenantDirectory;
typedef icomp::TModelCompWrap<imtauth::CTenantConnectionRequestComp> TenantConnectionRequestInfo;
typedef icomp::TModelCompWrap<imtauth::CTenantConnectionRequestManagerComp> TenantConnectionRequestManager;
typedef icomp::TModelCompWrap<imtauth::CTenantConnectionCodeComp> TenantConnectionCodeInfo;
typedef icomp::TModelCompWrap<imtauth::CTenantConnectionComp> TenantConnectionInfo;
typedef icomp::TModelCompWrap<imtauth::CCrossTenantMessageComp> CrossTenantMessageInfo;
typedef imtauth::CCrossTenantMessageProjectionComp CrossTenantMessageProjection;
typedef icomp::TModelCompWrap<imtauth::CCrossTenantMessageBrokerComp> CrossTenantMessageBroker;
typedef icomp::TModelCompWrap<imtauth::COrderRequestComp> OrderRequestInfo;
typedef icomp::TModelCompWrap<imtauth::COrderRequestHandlerComp> OrderRequestHandler;
typedef imtauth::CTenantDocumentNameProviderComp TenantDocumentNameProvider;
typedef imtauth::CRoleDocumentNameProviderComp RoleDocumentNameProvider;
typedef imtauth::CUserDocumentNameProviderComp UserDocumentNameProvider;
typedef imtauth::CUserGroupDocumentNameProviderComp UserGroupDocumentNameProvider;
typedef imtauth::CTenantDocumentValidatorComp TenantDocumentValidator;
typedef imtauth::CRoleDocumentValidatorComp RoleDocumentValidator;
typedef imtauth::CUserDocumentValidatorComp UserDocumentValidator;
typedef imtauth::CUserGroupDocumentValidatorComp UserGroupDocumentValidator;


} // namespace ImtAuthPck

