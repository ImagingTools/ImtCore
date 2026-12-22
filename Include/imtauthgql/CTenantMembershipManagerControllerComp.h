// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtauth/ITenantManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauth/ITenantInvitationManager.h>
#include <imtauth/IDelegatedAccess.h>
#include <imtauth/IAuditLog.h>
#include <imtauth/IOrganizationMemberProvider.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtbase/IObjectCollection.h>
#include <imtlic/IFeatureInfoProvider.h>
#include <iqt/ITranslationManager.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/TenantMemberships_fwd.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Permissions_fwd.h>


namespace imtauthgql
{


class CTenantMembershipManagerControllerComp: public sdl::V1_0::imtauth::CTenantMembershipsGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CTenantMembershipsGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CTenantMembershipManagerControllerComp);
		I_ASSIGN(m_membershipManagerCompPtr, "MembershipManager", "Tenant membership manager providing CRUD operations", true, "TenantMembershipManager");
		I_ASSIGN(m_invitationManagerCompPtr, "InvitationManager", "Tenant invitation manager providing invitation lifecycle operations", true, "TenantInvitationManager");
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Tenant manager for resolving tenant names", false, "TenantManager");
		I_ASSIGN(m_delegatedAccessCompPtr, "DelegatedAccess", "Permissions given to the users by the contracts of the organizations: read access to the members", false, "ContractDelegatedAccess");
		I_ASSIGN(m_organizationsProviderCompPtr, "OrganizationsProvider", "Provider of organization-only permission features", false, "OrganizationsPermissionsProvider");
		I_ASSIGN(m_translationManagerCompPtr, "TranslationManager", "Translation manager", false, "TranslationManager");
		I_ASSIGN(m_auditLogCompPtr, "AuditLog", "Audit log the changes of the members and the invitations are written to", false, "AuditLog");
		I_ASSIGN(m_memberProviderCompPtr, "MemberProvider", "Members of an organization searched and cut into portions in the database; without it they are collected from every membership and invitation", false, "OrganizationMemberProvider");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "Users, for the names of the members collected without the member provider", false, "UserCollection");
		I_ASSIGN(m_bindingManagerCompPtr, "BindingManager", "Bindings of the organization that created a user, for the external users collected without the member provider", false, "TenantEntityBindingManager");
		I_ASSIGN(m_creatorBindingEntityTypeAttrPtr, "CreatorBindingEntityType", "Entity type of the bindings of the creating organization, as the users delegate writes them", true, "CreatedUsers");
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtauth::CTenantMembershipsGqlHandlerCompBase)
	virtual sdl::V1_0::imtauth::CGetMembershipsByTenantPayload OnGetMembershipsByTenant(
				const sdl::V1_0::imtauth::CGetMembershipsByTenantGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetMembershipsByUserPayload OnGetMembershipsByUser(
				const sdl::V1_0::imtauth::CGetMembershipsByUserGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetMembershipPayload OnGetMembership(
				const sdl::V1_0::imtauth::CGetMembershipGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CFindMembershipPayload OnFindMembership(
				const sdl::V1_0::imtauth::CFindMembershipGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CIsMemberPayload OnIsMember(
				const sdl::V1_0::imtauth::CIsMemberGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CHasMinimumRolePayload OnHasMinimumRole(
				const sdl::V1_0::imtauth::CHasMinimumRoleGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetTenantInvitationsPayload OnGetTenantInvitations(
				const sdl::V1_0::imtauth::CGetTenantInvitationsGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetMyTenantInvitationsPayload OnGetMyTenantInvitations(
				const sdl::V1_0::imtauth::CGetMyTenantInvitationsGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	virtual sdl::V1_0::imtauth::CGetOrganizationPermissionsPayload OnGetOrganizationPermissions(
				const sdl::V1_0::imtauth::CGetOrganizationPermissionsGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	virtual sdl::V1_0::imtauth::CAddMembershipPayload OnAddMembership(
				const sdl::V1_0::imtauth::CAddMembershipGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CCreateTenantInvitationPayload OnCreateTenantInvitation(
				const sdl::V1_0::imtauth::CCreateTenantInvitationGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CAcceptTenantInvitationPayload OnAcceptTenantInvitation(
				const sdl::V1_0::imtauth::CAcceptTenantInvitationGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CRejectTenantInvitationPayload OnRejectTenantInvitation(
				const sdl::V1_0::imtauth::CRejectTenantInvitationGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CRevokeTenantInvitationPayload OnRevokeTenantInvitation(
				const sdl::V1_0::imtauth::CRevokeTenantInvitationGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CResendTenantInvitationPayload OnResendTenantInvitation(
				const sdl::V1_0::imtauth::CResendTenantInvitationGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CRemoveMembershipPayload OnRemoveMembership(
				const sdl::V1_0::imtauth::CRemoveMembershipGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CUpdateMembershipPermissionsPayload OnUpdateMembershipPermissions(
				const sdl::V1_0::imtauth::CUpdateMembershipPermissionsGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CTransferTenantOwnershipPayload OnTransferTenantOwnership(
				const sdl::V1_0::imtauth::CTransferTenantOwnershipGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetOrganizationMembersPayload OnGetOrganizationMembers(
				const sdl::V1_0::imtauth::CGetOrganizationMembersGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

private:
	// The user holds the organization leaf in the organization, or is its owner, creator, a system administrator or has delegated access.
	bool CanViewOrganizationData(const ::imtgql::CGqlRequest& gqlRequest, const QByteArray& tenantId, const QByteArray& permission) const;
	bool CanViewMembers(const ::imtgql::CGqlRequest& gqlRequest, const QByteArray& tenantId) const;
	// Own membership, or one of an organization whose members the user may view.
	bool CanViewMembership(const ::imtgql::CGqlRequest& gqlRequest, const imtauth::ITenantMembership& membership) const;
	/**
		The members without the member provider: every membership and invitation of the organization is read, then searched
		and cut here, as the document of the organization did.
	*/
	bool CollectOrganizationMembers(const imtauth::OrganizationMemberListRequest& request, imtauth::OrganizationMemberPage& page) const;

	I_REF(imtauth::ITenantMembershipManager, m_membershipManagerCompPtr);
	I_REF(imtauth::ITenantInvitationManager, m_invitationManagerCompPtr);
	I_REF(imtauth::ITenantManager, m_tenantManagerCompPtr);
	I_REF(imtauth::IDelegatedAccess, m_delegatedAccessCompPtr);
	I_REF(imtlic::IFeatureInfoProvider, m_organizationsProviderCompPtr);
	I_REF(iqt::ITranslationManager, m_translationManagerCompPtr);
	I_REF(imtauth::IAuditLog, m_auditLogCompPtr);
	I_REF(imtauth::IOrganizationMemberProvider, m_memberProviderCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(imtauth::ITenantEntityBindingManager, m_bindingManagerCompPtr);
	I_ATTR(QByteArray, m_creatorBindingEntityTypeAttrPtr);
};


} // namespace imtauthgql
