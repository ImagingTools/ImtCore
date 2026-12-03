// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/TMakeComponentWrap.h>
#include <icomp/TModelCompWrap.h>

// ImtCore includes
#include <imtauthgql/CAuthorizationControllerComp.h>
#include <imtauthgql/CRoleCollectionControllerComp.h>
#include <imtauthgql/CUserCollectionControllerComp.h>
#include <imtauthgql/CUserControllerComp.h>
#include <imtauthgql/CUserGroupCollectionControllerComp.h>
#include <imtauthgql/CSessionControllerComp.h>
#include <imtauthgql/CClientRequestRemoteSuperuserProviderComp.h>
#include <imtauthgql/CRemoteSuperuserControllerComp.h>
#include <imtauthgql/CSimpleLoginWrapComp.h>
#include <imtauthgql/CRemotePermissionCheckerComp.h>
#include <imtauthgql/CSessionModelObserverComp.h>
#include <imtauthgql/CSessionModelSubscriberControllerComp.h>
#include <imtauthgql/CLdapAuthorizationControllerComp.h>
#include <imtauthgql/CUserSettingsControllerComp.h>
#include <imtauthgql/CProfileControllerComp.h>
#include <imtauthgql/CRoleRemoteCollectionControllerComp.h>
#include <imtauthgql/CRemoteJwtSessionControllerComp.h>
#include <imtauthgql/CGqlJwtSessionControllerComp.h>
#include <imtauthgql/CRoleMetaInfoDelegateComp.h>
#include <imtauthgql/CUserMetaInfoDelegateComp.h>
#include <imtauthgql/CGroupMetaInfoDelegateComp.h>
#include <imtauthgql/CRemoteUserControllerComp.h>
#include <imtauthgql/CRemoteAuthorizationControllerComp.h>
#include <imtauthgql/CUserActionCollectionControllerComp.h>
#include <imtauthgql/CUserActionMetaInfoDelegateComp.h>
#include <imtauthgql/CSimpleLoginComp.h>
#include <imtauthgql/CClientRequestRoleManagerComp.h>
#include <imtauthgql/CClientRequestUserManagerComp.h>
#include <imtauthgql/CClientRequestGroupManagerComp.h>
#include <imtauthgql/CClientRequestUserInfoProviderComp.h>
#include <imtauthgql/CClientRequestRoleInfoProviderComp.h>
#include <imtauthgql/CClientRequestGroupInfoProviderComp.h>
#include <imtauthgql/CTokenBasedPermissionsProviderComp.h>
#include <imtauthgql/CPermissionsProviderComp.h>
#include <imtauthgql/CPersonalAccessTokenControllerComp.h>
#include <imtauthgql/CServerTokenControllerComp.h>
#include <imtauthgql/CProductPermissionCatalogComp.h>
#include <imtauthgql/CAuthorizationServerProductInfoComp.h>
#include <imtauthgql/CRemoteServerTokenIssuerComp.h>
#include <imtauthgql/CRemoteSessionComp.h>
#include <imtauthgql/CPublishedPermissionsProviderComp.h>
#include <imtauthgql/CConnectedProductCollectionControllerComp.h>
#include <imtauthgql/CTenantDirectoryCollectionControllerComp.h>
#include <imtauthgql/CConnectedProductCollectionDocumentServiceComp.h>
#include <imtauthgql/CClientRequestPersonalAccessTokenManagerComp.h>
#include <imtauthgql/CExternalLoginCallbackServletComp.h>
#include <imtauthgql/COAuthServletComp.h>
#include <imtauthgql/CTenantCollectionControllerComp.h>
#include <imtauthgql/CTenantMetaInfoDelegateComp.h>
#include <imtauthgql/CTenantCollectionDocumentServiceComp.h>
#include <imtauthgql/CTenantCollectionDocumentServiceControllerComp.h>
#include <imtauthgql/CTenantExclusionParamsSetJoinerComp.h>
#include <imtauthgql/CRemoteProfileControllerComp.h>
#include <imtauthgql/CJwtSessionControllerProxyComp.h>
#include <imtauthgql/CRemoteTenantControllerComp.h>
#include <imtauthgql/CRemoteTenantMembershipManagerControllerComp.h>
#include <imtauthgql/CTenantManagerControllerComp.h>
#include <imtauthgql/CTenantMembershipManagerControllerComp.h>
#include <imtauthgql/CTenantNotificationPublisherComp.h>
#include <imtauthgql/CCrossTenantMessageNotificationPublisherComp.h>
#include <imtauthgql/CConnectionCodesNotificationPublisherComp.h>
#include <imtauthgql/CTenantConnectionsSelectControllerComp.h>
#include <imtauthgql/CRemoteTenantCollectionDocumentServiceControllerComp.h>
#include <imtauthgql/CRoleCollectionDocumentServiceComp.h>
#include <imtauthgql/CGroupCollectionDocumentServiceComp.h>
#include <imtauthgql/CUserCollectionDocumentServiceComp.h>
#include <imtauthgql/CContractControllerComp.h>
#include <imtauthgql/CContractCatalogControllerComp.h>
#include <imtauthgql/CTenantDirectoryControllerComp.h>
#include <imtauthgql/CContractNotificationPublisherComp.h>
#include <imtauthgql/CRemoteContractControllerComp.h>
#include <imtauthgql/CRemoteContractDocumentJournalComp.h>
#include <imtauthgql/CRemoteContractCatalogControllerComp.h>
#include <imtauthgql/CRemoteTenantDirectoryControllerComp.h>


/**
	ImtAuthGqlPck package
*/
namespace ImtAuthGqlPck
{


typedef imtauthgql::CAuthorizationControllerComp AuthorizationController;
typedef imtauthgql::CRoleCollectionControllerComp RoleCollectionController;
typedef imtauthgql::CUserCollectionControllerComp UserCollectionController;
typedef imtauthgql::CUserControllerComp UserController;
typedef imtauthgql::CUserGroupCollectionControllerComp UserGroupCollectionController;
typedef imtauthgql::CSessionControllerComp SessionController;
typedef imtauthgql::CClientRequestRemoteSuperuserProviderComp ClientRequestRemoteSuperuserProvider;
typedef imtauthgql::CRemoteSuperuserControllerComp RemoteSuperuserController;
typedef icomp::TModelCompWrap<imtauthgql::CSimpleLoginWrapComp> SimpleLoginWrap;
typedef imtauthgql::CRemotePermissionCheckerComp RemotePermissionChecker;
typedef imtauthgql::CSessionModelObserverComp SessionModelObserver;
typedef imtauthgql::CSessionModelSubscriberControllerComp SessionModelSubscriberController;
typedef imtauthgql::CLdapAuthorizationControllerComp LdapAuthorizationController;
typedef imtauthgql::CUserSettingsControllerComp UserSettingsController;
typedef imtauthgql::CProfileControllerComp ProfileController;
typedef imtauthgql::CRoleRemoteCollectionControllerComp RoleRemoteCollectionController;
typedef imtauthgql::CRemoteJwtSessionControllerComp RemoteJwtSessionController;
typedef imtauthgql::CGqlJwtSessionControllerComp GqlJwtSessionController;
typedef imtauthgql::CRoleMetaInfoDelegateComp RoleMetaInfoDelegate;
typedef imtauthgql::CUserMetaInfoDelegateComp UserMetaInfoDelegate;
typedef imtauthgql::CGroupMetaInfoDelegateComp GroupMetaInfoDelegate;
typedef imtauthgql::CRemoteUserControllerComp RemoteUserController;
typedef imtauthgql::CRemoteAuthorizationControllerComp RemoteAuthorizationController;
typedef imtauthgql::CUserActionCollectionControllerComp UserActionCollectionController;
typedef imtauthgql::CUserActionMetaInfoDelegateComp UserActionMetaInfoDelegate;
typedef icomp::TModelCompWrap<imtauthgql::CSimpleLoginComp> SimpleLogin;
typedef imtauthgql::CClientRequestRoleManagerComp ClientRequestRoleManager;
typedef imtauthgql::CClientRequestUserManagerComp ClientRequestUserManager;
typedef imtauthgql::CClientRequestGroupManagerComp ClientRequestGroupManager;
typedef imtauthgql::CClientRequestUserInfoProviderComp ClientRequestUserInfoProvider;
typedef imtauthgql::CClientRequestRoleInfoProviderComp ClientRequestRoleInfoProvider;
typedef imtauthgql::CClientRequestGroupInfoProviderComp ClientRequestGroupInfoProvider;
typedef imtauthgql::CTokenBasedPermissionsProviderComp ClientRequestTokenBasedPermissionsProvider;
typedef imtauthgql::CPermissionsProviderComp PermissionsProvider;
typedef imtauthgql::CPersonalAccessTokenControllerComp PersonalAccessTokenController;
typedef imtauthgql::CServerTokenControllerComp ServerTokenController;
typedef imtauthgql::CProductPermissionCatalogComp ProductPermissionCatalog;
typedef imtauthgql::CAuthorizationServerProductInfoComp AuthorizationServerProductInfo;
typedef imtauthgql::CRemoteServerTokenIssuerComp RemoteServerTokenIssuer;
typedef icomp::TModelCompWrap<imtauthgql::CRemoteSessionComp> RemoteSession;
typedef imtauthgql::CPublishedPermissionsProviderComp PublishedPermissionsProvider;
typedef imtauthgql::CConnectedProductCollectionControllerComp ConnectedProductCollectionController;
typedef imtauthgql::CTenantDirectoryCollectionControllerComp TenantDirectoryCollectionController;
typedef imtauthgql::CConnectedProductCollectionDocumentServiceComp ConnectedProductCollectionDocumentService;
typedef icomp::TModelCompWrap<imtauthgql::CClientRequestPersonalAccessTokenManagerComp> ClientRequestPersonalAccessTokenManager;
typedef imtauthgql::CExternalLoginCallbackServletComp ExternalLoginCallbackServlet;
typedef imtauthgql::COAuthServletComp OAuthServlet;
typedef imtauthgql::CTenantCollectionControllerComp TenantCollectionController;
typedef imtauthgql::CTenantMetaInfoDelegateComp TenantMetaInfoDelegate;
typedef imtauthgql::CTenantCollectionDocumentServiceComp TenantCollectionDocumentService;
typedef imtauthgql::CTenantCollectionDocumentServiceControllerComp TenantCollectionDocumentServiceController;
typedef imtauthgql::CTenantExclusionParamsSetJoinerComp TenantExclusionParamsSetJoiner;
typedef imtauthgql::CRemoteProfileControllerComp RemoteProfileController;
typedef imtauthgql::CJwtSessionControllerProxyComp JwtSessionControllerProxy;
typedef imtauthgql::CRemoteTenantControllerComp RemoteTenantController;
typedef imtauthgql::CRemoteTenantMembershipManagerControllerComp RemoteTenantMembershipManagerController;
typedef imtauthgql::CTenantManagerControllerComp TenantManagerController;
typedef imtauthgql::CTenantMembershipManagerControllerComp TenantMembershipManagerController;
typedef imtauthgql::CTenantNotificationPublisherComp TenantNotificationPublisher;
typedef imtauthgql::CCrossTenantMessageNotificationPublisherComp CrossTenantMessageNotificationPublisher;
typedef imtauthgql::CConnectionCodesNotificationPublisherComp ConnectionCodesNotificationPublisher;
typedef imtauthgql::CTenantConnectionsSelectControllerComp TenantConnectionsSelectController;
typedef imtauthgql::CRemoteTenantCollectionDocumentServiceControllerComp RemoteTenantCollectionDocumentService;
typedef imtauthgql::CRoleCollectionDocumentServiceComp RoleCollectionDocumentService;
typedef imtauthgql::CGroupCollectionDocumentServiceComp GroupCollectionDocumentService;
typedef imtauthgql::CUserCollectionDocumentServiceComp UserCollectionDocumentService;
typedef imtauthgql::CContractControllerComp ContractController;
typedef imtauthgql::CContractCatalogControllerComp ContractCatalogController;
typedef imtauthgql::CTenantDirectoryControllerComp TenantDirectoryController;
typedef imtauthgql::CContractNotificationPublisherComp ContractNotificationPublisher;
typedef imtauthgql::CRemoteContractControllerComp RemoteContractController;
typedef imtauthgql::CRemoteContractDocumentJournalComp RemoteContractDocumentJournal;
typedef imtauthgql::CRemoteContractCatalogControllerComp RemoteContractCatalogController;
typedef imtauthgql::CRemoteTenantDirectoryControllerComp RemoteTenantDirectoryController;


} // namespace ImtAuthGqlPck
