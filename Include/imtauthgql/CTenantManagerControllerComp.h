// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// Qt includes
#include <QtCore/QMutex>
#include <QtCore/QSet>

// ImtCore includes
#include <imtauth/IStandardRoleManager.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauth/ITenantInvitationManager.h>
#include <imtauth/IUserManager.h>
#include <imtauth/ITenantConnectionRequestManager.h>
#include <imtauth/IAddressBookProvider.h>
#include <imtauth/IContractManager.h>
#include <imtauth/IAuditLog.h>
#include <imtbase/IObjectCollection.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Tenants_fwd.h>


namespace imtauthgql
{


class CTenantManagerControllerComp: public sdl::V1_0::imtauth::CTenantsGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CTenantsGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CTenantManagerControllerComp);
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Tenant manager providing CRUD operations", true, "TenantManager");
		I_ASSIGN(m_membershipManagerCompPtr, "MembershipManager", "Tenant membership manager for member operations", true, "MembershipManager");
		I_ASSIGN(m_invitationManagerCompPtr, "InvitationManager", "Tenant invitation manager, revokes the invitations of a removed member", false, "InvitationManager");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "Collection of users", true, "UserCollection");
		I_ASSIGN(m_connectionRequestManagerCompPtr, "TenantConnectionRequestManager", "Manager for tenant connection requests", false, "TenantConnectionRequestManager");
		I_ASSIGN(m_addressBookProviderCompPtr, "AddressBookProvider", "Address book of an organization searched and cut into portions in the database", true, "AddressBookProvider");
		I_ASSIGN(m_contractManagerCompPtr, "ContractManager", "Contracts of the organizations, concludes the contract with a partner organization set up here", false, "ContractManager");
		I_ASSIGN(m_auditLogCompPtr, "AuditLog", "Audit log of the organizations: read by GetAuditMessages, written by the changes of the organizations", false, "AuditLog");
		I_ASSIGN(m_standardRoleManagerCompPtr, "StandardRoleManager", "Creates the standard roles of the product in the new organizations", false, "StandardRoleManager");
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtauth::CTenantsGqlHandlerCompBase)
	virtual sdl::V1_0::imtauth::CGetTenantIdsPayload OnGetTenantIds(
				const sdl::V1_0::imtauth::CGetTenantIdsGqlRequest& getTenantIdsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetTenantPayload OnGetTenant(
			const sdl::V1_0::imtauth::CGetTenantGqlRequest &getTenantRequest,
			const ::imtgql::CGqlRequest &gqlRequest,
			QString &errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetTenantPermissionsPayload OnGetTenantPermissions(
			const sdl::V1_0::imtauth::CGetTenantPermissionsGqlRequest& getTenantPermissionsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CCreateTenantPayload OnCreateTenant(
				const sdl::V1_0::imtauth::CCreateTenantGqlRequest& createTenantRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CRemoveTenantPayload OnRemoveTenant(
				const sdl::V1_0::imtauth::CRemoveTenantGqlRequest& removeTenantRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CUpdateTenantPayload OnUpdateTenant(
				const sdl::V1_0::imtauth::CUpdateTenantGqlRequest& updateTenantRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CSetTenantActivePayload OnSetTenantActive(
				const sdl::V1_0::imtauth::CSetTenantActiveGqlRequest& setTenantActiveRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CEnsureSystemTenantPayload OnEnsureSystemTenant(
				const sdl::V1_0::imtauth::CEnsureSystemTenantGqlRequest& ensureSystemTenantRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	// --- Organizations of partners ---
	virtual sdl::V1_0::imtauth::CGetPartnerTenantPayload OnGetPartnerTenant(
				const sdl::V1_0::imtauth::CGetPartnerTenantGqlRequest& getPartnerTenantRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CCreatePartnerTenantPayload OnCreatePartnerTenant(
				const sdl::V1_0::imtauth::CCreatePartnerTenantGqlRequest& createPartnerTenantRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CSetPartnerTenantPermissionsPayload OnSetPartnerTenantPermissions(
				const sdl::V1_0::imtauth::CSetPartnerTenantPermissionsGqlRequest& setPartnerTenantPermissionsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	// --- Connection Code ---
	virtual sdl::V1_0::imtauth::CGetConnectionCodeSettingsPayload OnGetConnectionCodeSettings(
				const sdl::V1_0::imtauth::CGetConnectionCodeSettingsGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetConnectionCodePayload OnGetConnectionCode(
				const sdl::V1_0::imtauth::CGetConnectionCodeGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CRegenerateConnectionCodePayload OnRegenerateConnectionCode(
				const sdl::V1_0::imtauth::CRegenerateConnectionCodeGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CSetAllowConnectionsByCodePayload OnSetAllowConnectionsByCode(
				const sdl::V1_0::imtauth::CSetAllowConnectionsByCodeGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	// --- Connection Requests ---
	virtual sdl::V1_0::imtauth::CCreateConnectionRequestPayload OnCreateConnectionRequest(
				const sdl::V1_0::imtauth::CCreateConnectionRequestGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CApproveConnectionRequestPayload OnApproveConnectionRequest(
				const sdl::V1_0::imtauth::CApproveConnectionRequestGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CRejectConnectionRequestPayload OnRejectConnectionRequest(
				const sdl::V1_0::imtauth::CRejectConnectionRequestGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CCancelConnectionRequestPayload OnCancelConnectionRequest(
				const sdl::V1_0::imtauth::CCancelConnectionRequestGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	// --- Connections ---
	virtual sdl::V1_0::imtauth::CGetAddressBookPayload OnGetAddressBook(
				const sdl::V1_0::imtauth::CGetAddressBookGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CRemoveConnectionPayload OnRemoveConnection(
				const sdl::V1_0::imtauth::CRemoveConnectionGqlRequest& request,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	// --- Audit log ---
	virtual sdl::V1_0::imtauth::CGetAuditMessagesPayload OnGetAuditMessages(
				const sdl::V1_0::imtauth::CGetAuditMessagesGqlRequest& getAuditMessagesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

private:
	/**
		Check that the user of the request sets up the organizations of partners for the organization of the session.
		\param actor The user on behalf of that organization.
	*/
	bool CheckPartnerAccess(const ::imtgql::CGqlRequest& gqlRequest, imtauth::ContractActor& actor, QString& errorMessage) const;

	/**
		Read an organization the organization of the session set up; any other one counts as absent.
	*/
	imtauth::ITenantInfoUniquePtr ReadPartnerTenant(const QByteArray& creatorTenantId, const QByteArray& tenantId, QString& errorMessage) const;

	/**
		The contract of an organization set up by an earlier request: the setup contract or, once that one is over, the last one
		in force the two organizations made instead of it for the same product and role. One that has other contracts is not
		bound again, as it decides on its contracts itself; an offer withdrawn without a refusal of the partner does not count.
		\param contractId	The contract, empty when the earlier request did not come to it and the setup is to be completed.
		\return False when the contracts could not be read or the organization is not bound again.
	*/
	bool FindPartnerContract(
				const imtauth::ContractActor& actor,
				const QByteArray& partnerTenantId,
				const QByteArray& partnerRoleId,
				QByteArray& contractId,
				QString& errorMessage) const;

	/**
		Make the owner a member of the stored organization of a partner, conclude the contract with it and write that to the log
		of the organization that sets it up. A member the owner is already stays one, so it completes an interrupted setup.
		\return The contract, empty when it was not concluded.
	*/
	QByteArray CompletePartnerTenant(
				const ::imtgql::CGqlRequest& gqlRequest,
				const sdl::V1_0::imtauth::CCreatePartnerTenantInput& input,
				const imtauth::ContractActor& actor,
				const imtauth::ITenantInfo& partnerTenant,
				QString& errorMessage) const;

	/**
		Connect the two organizations and store the agreement with both signatures in one write.
		\return The contract, empty when it was not concluded.
	*/
	QByteArray ConcludePartnerContract(
				const sdl::V1_0::imtauth::CCreatePartnerTenantInput& input,
				const imtauth::ContractActor& actor,
				const QByteArray& partnerTenantId,
				QString& errorMessage) const;

	I_REF(imtauth::ITenantManager, m_tenantManagerCompPtr);
	I_REF(imtauth::ITenantMembershipManager, m_membershipManagerCompPtr);
	I_REF(imtauth::ITenantInvitationManager, m_invitationManagerCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(imtauth::ITenantConnectionRequestManager, m_connectionRequestManagerCompPtr);
	I_REF(imtauth::IAddressBookProvider, m_addressBookProviderCompPtr);
	I_REF(imtauth::IContractManager, m_contractManagerCompPtr);
	I_REF(imtauth::IAuditLog, m_auditLogCompPtr);
	I_REF(imtauth::IStandardRoleManager, m_standardRoleManagerCompPtr);
};


} // namespace imtauthgql
