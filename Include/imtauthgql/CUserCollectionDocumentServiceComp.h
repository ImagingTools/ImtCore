// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QMap>
#include <QMutex>
#include <QSet>

// ImtCore includes
#include <imtdoc/IDocumentService.h>
#include <imtdoc/IDocumentServiceEventHandler.h>
#include <imtcrypt/IHashGenerator.h>
#include <imtcrypt/IPasswordHasher.h>
#include <imtauth/IStandardRoleManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauth/IDelegatedAccess.h>
#include <imtauth/IPasswordPolicy.h>
#include <imtauth/IPasswordHashStore.h>
#include <imtauth/IAccountLockoutController.h>
#include <imtauth/IAuditLog.h>
#include <imtauth/ISecurityAuditLog.h>
#include <imtauth/IUserInfo.h>
#include <imtbase/IObjectCollection.h>

// Generated includes
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/UserCollectionDocumentService_fwd.h>


namespace imtauthgql
{


/**
 * Server-side handler for the User collection's per-document representation
 * GraphQL endpoints (analogous to CTenantCollectionDocumentServiceComp).
 *
 * Reads/writes the IUserInfo working copy that the server-side
 * CollectionDocumentManager holds for a given documentId.
 *
 * Also implements IDocumentServiceEventHandler to react to CDocumentSavedEvent
 * and auto-add the newly created user as a Member of the originating tenant.
 */
class CUserCollectionDocumentServiceComp:
			public sdl::V1_0::imtauth::CUserCollectionDocumentServiceGqlHandlerCompBase,
			virtual public imtdoc::IDocumentServiceEventHandler
{
public:
	typedef sdl::V1_0::imtauth::CUserCollectionDocumentServiceGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CUserCollectionDocumentServiceComp)
		I_REGISTER_INTERFACE(imtdoc::IDocumentServiceEventHandler)
		I_ASSIGN(m_documentManagerCompPtr, "CollectionDocumentService", "Collection document manager", false, "CollectionDocumentService");
		I_ASSIGN(m_hashCalculatorCompPtr, "HashCalculator", "Generator of the hashes of the older format (MD5 of login and password), used without a password hasher", false, "HashCalculator");
		I_ASSIGN(m_passwordHasherCompPtr, "PasswordHasher", "Password hashing (salted PBKDF2) of new passwords", false, "PasswordHasher");
		I_ASSIGN(m_passwordHashStoreCompPtr, "PasswordHashStore", "Store that replaces a renewed hash of an unchanged password in all retained revisions of the user; without it old hashes are only renewed on a login change", false, "PasswordHashStore");
		I_ASSIGN(m_membershipManagerCompPtr, "MembershipManager", "Tenant membership manager for auto-adding membership on user save", false, "MembershipManager");
		I_ASSIGN(m_bindingManagerCompPtr, "BindingManager", "Tenant entity binding manager for tenant-scoped adaptation of user roles/groups/permissions", false, "TenantEntityBindingManager");
		I_ASSIGN(m_delegatedAccessCompPtr, "DelegatedAccess", "Permissions given to the users by the contracts of the organizations", false, "ContractDelegatedAccess");
		I_ASSIGN(m_passwordPolicyCompPtr, "PasswordPolicy", "Password policy checked for a password set in the user editor", false, "PasswordPolicy");
		I_ASSIGN(m_accountLockoutControllerCompPtr, "AccountLockoutController", "Lockout after invalid sign-in attempts, shown in the user representation", false, "AccountLockoutController");
		I_ASSIGN(m_securityAuditLogCompPtr, "SecurityAuditLog", "Security audit trail: created users, passwords set by an administrator, changed rights", false, "SecurityAuditLog");
		I_ASSIGN(m_sessionCollectionCompPtr, "SessionCollection", "Sessions of the users: a saved new password closes the other sessions of the user", false, "SessionCollection");
		I_ASSIGN(m_auditLogCompPtr, "AuditLog", "Audit log of the organizations: a new user joining the organization on the first save is written as a new member", false, "AuditLog");
		I_ASSIGN(m_standardRoleManagerCompPtr, "StandardRoleManager", "Gives the default role to a new user of an organization who was given none", false, "StandardRoleManager");
	I_END_COMPONENT

protected:
	// reimplemented (CUserCollectionDocumentServiceGqlHandlerCompBase)
	virtual sdl::V1_0::imtauth::CUserData OnGetUserRepresentation(
				const sdl::V1_0::imtauth::CGetUserRepresentationGqlRequest& getUserRepresentationRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CDocumentOperationStatus OnUpdateUserFromRepresentation(
				const sdl::V1_0::imtauth::CUpdateUserFromRepresentationGqlRequest& updateUserFromRepresentationRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	// reimplemented (imtdoc::IDocumentServiceEventHandler)
	virtual bool ProcessEvent(imtdoc::CEventBase* eventPtr) override;

private:
	I_REF(imtdoc::IDocumentService, m_documentManagerCompPtr);
	I_REF(imtcrypt::IHashGenerator, m_hashCalculatorCompPtr);
	I_REF(imtcrypt::IPasswordHasher, m_passwordHasherCompPtr);
	I_REF(imtauth::IPasswordHashStore, m_passwordHashStoreCompPtr);
	I_REF(imtauth::ITenantMembershipManager, m_membershipManagerCompPtr);
	I_REF(imtauth::ITenantEntityBindingManager, m_bindingManagerCompPtr);
	I_REF(imtauth::IDelegatedAccess, m_delegatedAccessCompPtr);
	I_REF(imtauth::IPasswordPolicy, m_passwordPolicyCompPtr);
	I_REF(imtauth::IAccountLockoutController, m_accountLockoutControllerCompPtr);
	I_REF(imtauth::ISecurityAuditLog, m_securityAuditLogCompPtr);
	I_REF(imtbase::IObjectCollection, m_sessionCollectionCompPtr);
	I_REF(imtauth::IAuditLog, m_auditLogCompPtr);
	I_REF(imtauth::IStandardRoleManager, m_standardRoleManagerCompPtr);

	/// Organization a new user joins on the first save, and who created the user there
	struct PendingMembership
	{
		QByteArray tenantId;
		QByteArray actorId;
	};

	/**
		The user of a document before a run of changes made by one user in one organization and product. The changes of a
		run are the difference to the user before the next run, or to the saved user for the last run, and are reported
		for the user and the organization of the run.
	*/
	struct AuditBaseline
	{
		istd::IChangeableSharedPtr userPtr;
		/// Permissions of the user for permissionsProductId
		QByteArrayList permissions;
		QByteArray permissionsProductId;
		QByteArrayList rolesProductIds;
		bool isAdmin = false;
		/// Who made the changes of the run
		QByteArray actorId;
		/// Organization the changes of the run were made in
		QByteArray tenantId;
	};

	void ReportSavedUserChanges(const QByteArray& documentId, const imtauth::IUserInfo& savedUser) const;

	mutable QMutex m_pendingTenantIdsMutex;
	mutable QMap<QByteArray, PendingMembership> m_pendingTenantIds; ///< documentId -> organization the new user joins on his first save, stored during OnUpdateUserFromRepresentation
	/// Documents of users not saved yet: only their first save adds a membership
	mutable QSet<QByteArray> m_newDocumentIds;
	/// documentId -> the runs of changes since the last save, the first starting at the user as last saved (or as opened)
	mutable QMap<QByteArray, QList<AuditBaseline>> m_auditBaselines;
	/// documentId -> users holding the document; the baseline is dropped when the last one closes it
	mutable QMap<QByteArray, QSet<QByteArray>> m_auditDocumentUserIds;
	/// documentId -> the session kept open, for a document with a new password not saved yet
	mutable QMap<QByteArray, QByteArray> m_pendingSessionRevocations;
};


} // namespace imtauthgql
