// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QMutex>

// ImtCore includes
#include <imtdoc/IDocumentService.h>
#include <imtbase/IObjectCollection.h>
#include <imtauth/IAuditLog.h>
#include <imtauth/IStandardRoleManager.h>
#include <imtauth/ITenantInfo.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauth/ITenantInvitationManager.h>
#include <imtauth/IUserManager.h>
#include <imtdoc/IDocumentServiceEventHandler.h>

// Generated includes
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/TenantCollectionDocumentService_fwd.h>


namespace imtauthgql
{


class CTenantCollectionDocumentServiceComp:
			public sdl::V1_0::imtauth::CTenantCollectionDocumentServiceGqlHandlerCompBase,
			virtual public imtdoc::IDocumentServiceEventHandler
{
public:
	typedef sdl::V1_0::imtauth::CTenantCollectionDocumentServiceGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CTenantCollectionDocumentServiceComp)
		I_REGISTER_INTERFACE(imtdoc::IDocumentServiceEventHandler)
		I_ASSIGN(m_documentManagerCompPtr, "CollectionDocumentService", "Collection document manager", false, "CollectionDocumentService");
		I_ASSIGN(m_membershipManagerCompPtr, "MembershipManager", "Tenant membership manager for members", false, "MembershipManager");
		I_ASSIGN(m_invitationManagerCompPtr, "InvitationManager", "Tenant invitation manager for pending invitations", false, "TenantInvitationManager");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "Collection of users", true, "UserCollection");
		I_ASSIGN(m_tenantCollectionCompPtr, "TenantCollection", "Stored organizations, the source of the owner of an open organization document", false, "TenantCollection");
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Tenant manager, checks the permission scope against the parent and narrows the sub-organizations", false, "TenantManager");
		I_ASSIGN(m_auditLogCompPtr, "AuditLog", "Audit log the changes of a stored organization are written to", false, "AuditLog");
		I_ASSIGN(m_standardRoleManagerCompPtr, "StandardRoleManager", "Creates the standard roles of the product in the new organizations", false, "StandardRoleManager");
	I_END_COMPONENT

protected:
	// reimplemented (CTenantCollectionDocumentServiceGqlHandlerCompBase)
	virtual sdl::V1_0::imtauth::CTenantData OnGetTenantRepresentation(
				const sdl::V1_0::imtauth::CGetTenantRepresentationGqlRequest& getTenantRepresentationRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CDocumentOperationStatus OnUpdateTenantFromRepresentation(
				const sdl::V1_0::imtauth::CUpdateTenantFromRepresentationGqlRequest& updateTenantFromRepresentationRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CTenantProperties OnGetTenantProperties(
				const sdl::V1_0::imtauth::CGetTenantPropertiesGqlRequest& getTenantPropertiesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CDocumentOperationStatus OnSetTenantProperties(
				const sdl::V1_0::imtauth::CSetTenantPropertiesGqlRequest& setTenantPropertiesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	// reimplemented (imtdoc::IDocumentServiceEventHandler)
	virtual bool ProcessEvent(imtdoc::CEventBase* eventPtr) override;

private:
	// What the user of a request may do in an open organization document
	struct EditorAccess
	{
		bool isSystemAdmin = false;
		bool isCreator = false;
		bool isOwner = false;
		bool isMember = false;
		// The product permissions scoped to the organization, plus the organization permissions of the membership
		QByteArrayList permissions;

		// The owner, the creator and the system administrators change the properties and the active state without a permission
		bool HasFullAccess() const
		{
			return isSystemAdmin || isCreator || isOwner;
		}
	};

	// The open organization document the request reads: a copy synchronized with the storage, invalid with the reason when refused
	istd::IChangeableSharedPtr GetReadableTenantDocument(
				const QByteArray& documentId,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const;
	EditorAccess GetEditorAccess(const imtauth::ITenantInfo& tenant, const ::imtgql::CGqlRequest& gqlRequest) const;
	// Writes the changed copy to the open document and saves a stored organization; a refused save restores the document
	bool CommitTenantDocument(
				const QByteArray& workspaceId,
				const QByteArray& documentId,
				const istd::IChangeable& changedDocument,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const;
	// The ownership, the scope and the properties change past the open documents, so they are taken from the storage.
	void SyncStoredData(imtauth::ITenantInfo& tenant) const;
	// Writes an event of the log type Application of the organization; nothing without the audit log
	void WriteAuditEvent(
				const ::imtgql::CGqlRequest& gqlRequest,
				const QByteArray& tenantId,
				const QByteArray& eventId,
				const QByteArray& subjectId,
				const QString& text = QString()) const;

	I_REF(imtdoc::IDocumentService, m_documentManagerCompPtr);
	I_REF(imtauth::ITenantMembershipManager, m_membershipManagerCompPtr);
	I_REF(imtauth::ITenantInvitationManager, m_invitationManagerCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_tenantCollectionCompPtr);
	I_REF(imtauth::ITenantManager, m_tenantManagerCompPtr);
	I_REF(imtauth::IAuditLog, m_auditLogCompPtr);
	I_REF(imtauth::IStandardRoleManager, m_standardRoleManagerCompPtr);

	/// The product and the language a new organization is created with: the save itself knows neither
	struct NewTenantContext
	{
		QByteArray productId;
		QByteArray languageId;
		bool arePermissionsChosen = false;
	};

	mutable QMutex m_newTenantContextsMutex;
	/// documentId -> context of the organization that is not saved yet
	mutable QHash<QByteArray, NewTenantContext> m_newTenantContexts;
};


} // namespace imtauthgql
