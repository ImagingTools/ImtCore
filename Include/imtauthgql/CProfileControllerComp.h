// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iqt/ITranslationManager.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtbase/IDocumentChangeGenerator.h>
#include <imtlic/IProductInfo.h>
#include <imtauth/ITenantMembership.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/IDelegatedAccess.h>
#include <imtauth/IUserInfo.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauth/IRoleInfoProvider.h>
#include <imtauth/CPendingConfirmationStore.h>
#include <imtauth/IPendingConfirmationStore.h>
#include <imtauth/IUserVerificationController.h>
#include <imtauth/IUserVerificationCodeSender.h>
#include <imtsdl/TElementList.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Profile_fwd.h>


namespace imtauthgql
{


class CProfileControllerComp: public sdl::V1_0::imtauth::CProfileGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CProfileGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CProfileControllerComp);
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "User collection", false, "UserCollection");
		I_ASSIGN(m_roleCollectionCompPtr, "RoleCollection", "Role collection", false, "RoleCollection");
		I_ASSIGN(m_groupCollectionCompPtr, "GroupCollection", "Group collection", false, "GroupCollection");
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Tenant manager", false, "TenantManager");
		I_ASSIGN(m_membershipManagerCompPtr, "MembershipManager", "Tenant membership manager", false, "TenantMembershipManager");
		I_ASSIGN(m_delegatedAccessCompPtr, "DelegatedAccess", "Permissions given to the users by the contracts of the organizations", false, "ContractDelegatedAccess");
		I_ASSIGN(m_bindingManagerCompPtr, "BindingManager", "Tenant entity binding manager for tenant-scoped adaptation of user roles/groups/permissions", false, "TenantEntityBindingManager");
		I_ASSIGN(m_roleInfoProviderCompPtr, "RoleInfoProvider", "Role info provider (used for delegated role product validation)", false, "RoleInfoProvider");
		I_ASSIGN(m_userChangeGeneratorCompPtr, "UserChangeGenerator", "Generates the change description of a profile update", false, "UserChangeGenerator");
		I_ASSIGN(m_translationManagerCompPtr, "TranslationManager", "Translates the permission names of the profile", false, "TranslationManager");
		I_ASSIGN(m_userVerificationControllerCompPtr, "UserVerificationController", "Codes that confirm a new e-mail of the profile", false, "UserVerificationController");
		I_ASSIGN(m_emailChangeCodeSenderCompPtr, "EmailChangeCodeSender", "Sends the code that confirms a new e-mail of the profile", false, "EmailChangeCodeSender");
		I_ASSIGN(m_isEmailChangeConfirmationRequiredAttrPtr, "RequireEmailChangeConfirmation", "A user's new e-mail is set only after the code sent to it is confirmed", false, true);
		I_ASSIGN(m_pendingConfirmationStoreCompPtr, "PendingConfirmationStore", "Keeps the new e-mails that wait for their code. It must be shared by all the request handlers of a server: a request is served by any worker, and without it an e-mail is confirmed only by the worker that took it", false, "PendingConfirmationStore");
	I_END_COMPONENT;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

	// reimplemented (sdl::V1_0::imtauth::CProfileGqlHandlerCompBase)
	virtual sdl::V1_0::imtauth::CProfileData OnGetProfile(
				const sdl::V1_0::imtauth::CGetProfileGqlRequest& getProfileRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CSetProfileResponse OnSetProfile(
				const sdl::V1_0::imtauth::CSetProfileGqlRequest& setProfileRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CConfirmEmailChangePayload OnConfirmEmailChange(
				const sdl::V1_0::imtauth::CConfirmEmailChangeGqlRequest& confirmEmailChangeRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetUserOrganizationsPayload OnGetUserOrganizations(
				const sdl::V1_0::imtauth::CGetUserOrganizationsGqlRequest& getUserOrganizationsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

public:
	/**
		Keeps the organizations whose name contains \a text (case ignored), the current one first and the rest by name,
		then the \a count of them from \a offset; a \a count below 1 keeps all to the end.
		\return the number of organizations matching the text, whatever the page
	*/
	static int SelectOrganizations(
				imtsdl::TElementList<sdl::V1_0::imtauth::CProfileTenantInfo>& organizations,
				const QString& text,
				const QByteArray& currentTenantId,
				int offset,
				int count);

private:
	imtsdl::TElementList<sdl::V1_0::imtauth::CProfileTenantInfo> CreateOrganizationList(
				const QByteArray& userId, const QByteArray& productId) const;
	bool StoreProfile(const QByteArray& id, imtauth::IUserInfo& userInfo, const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	/// Sends a code to the new e-mail, or nothing if it is in use, and keeps the e-mail until the code is confirmed
	void SendEmailChangeCode(const QByteArray& id, const imtauth::IUserInfo& userInfo, const QString& email) const;
protected:
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_roleCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_groupCollectionCompPtr);
	I_REF(imtauth::ITenantManager, m_tenantManagerCompPtr);
	I_REF(imtauth::ITenantMembershipManager, m_membershipManagerCompPtr);
	I_REF(imtauth::IDelegatedAccess, m_delegatedAccessCompPtr);
	I_REF(imtauth::ITenantEntityBindingManager, m_bindingManagerCompPtr);
	I_REF(imtauth::IRoleInfoProvider, m_roleInfoProviderCompPtr);
	I_REF(imtbase::IDocumentChangeGenerator, m_userChangeGeneratorCompPtr);
	I_REF(iqt::ITranslationManager, m_translationManagerCompPtr);
	I_REF(imtauth::IUserVerificationController, m_userVerificationControllerCompPtr);
	I_REF(imtauth::IUserVerificationCodeSender, m_emailChangeCodeSenderCompPtr);
	I_ATTR(bool, m_isEmailChangeConfirmationRequiredAttrPtr);
	I_REF(imtauth::IPendingConfirmationStore, m_pendingConfirmationStoreCompPtr);

	/// "EmailChange:" + userId -> the new e-mail waiting for its code
	imtauth::IPendingConfirmationStore* m_pendingMailsPtr = nullptr;
	/// Used when no shared store is set: the e-mails are then confirmed by the worker that took them only
	imtauth::CPendingConfirmationStore m_localPendingMails;
};


} // namespace imtauthgql

