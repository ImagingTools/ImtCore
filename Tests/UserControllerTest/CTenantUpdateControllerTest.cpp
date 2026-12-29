// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CTenantUpdateControllerTest.h"


// STL includes
#include <map>

// Qt includes
#include <QtCore/QBuffer>
#include <QtCore/QMap>
#include <QtGui/QImage>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CTenantInfo.h>
#include <imtauth/CTenantMembership.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/OrganizationIcon.h>
#include <imtauthgql/CTenantCollectionDocumentServiceComp.h>
#include <imtauthgql/CTenantManagerControllerComp.h>
#include <imtauthgql/TenantAccess.h>
#include <imtbase/CObjectCollectionBase.h>
#include <imtdoc/IDocumentService.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/TenantCollectionDocumentService.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Tenants.h>


namespace
{


namespace sdlauth = sdl::V1_0::imtauth;


const QByteArray s_alphaId = QByteArrayLiteral("a0000000-0000-4000-8000-000000000001");
const QByteArray s_betaId = QByteArrayLiteral("a0000000-0000-4000-8000-000000000002");

/// Owns Alpha
const QByteArray s_olgaId = QByteArrayLiteral("b0000000-0000-4000-8000-000000000001");
/// Created Alpha and does not own it
const QByteArray s_kiraId = QByteArrayLiteral("b0000000-0000-4000-8000-000000000002");
/// The member whose rights a test sets
const QByteArray s_annaId = QByteArrayLiteral("b0000000-0000-4000-8000-000000000003");
/// A member without rights
const QByteArray s_borisId = QByteArrayLiteral("b0000000-0000-4000-8000-000000000004");
/// No member
const QByteArray s_evaId = QByteArrayLiteral("b0000000-0000-4000-8000-000000000005");
const QByteArray s_superuserId = QByteArrayLiteral("b0000000-0000-4000-8000-000000000006");


/// Alpha with its stored properties
class CTestTenantManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestTenantManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantManager);
	I_END_COMPONENT;

	QString m_name = QStringLiteral("Alpha");
	QString m_description = QStringLiteral("First");
	QByteArray m_ownerId = s_olgaId;
	QByteArray m_creatorId = s_kiraId;
	QByteArrayList m_permissions;
	int m_writeCount = 0;

	virtual QByteArrayList GetTenantIds() const override { return {s_alphaId}; }
	virtual imtauth::ITenantInfoUniquePtr GetTenant(const QByteArray& tenantId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		if (tenantId != s_alphaId){
			return imtauth::ITenantInfoUniquePtr();
		}

		imtauth::ITenantInfoUniquePtr tenantPtr(new imtauth::CIdentifiableTenantInfo);
		tenantPtr->SetTenantId(tenantId);
		tenantPtr->SetTenantName(m_name);
		tenantPtr->SetTenantDescription(m_description);
		tenantPtr->SetOwnerId(m_ownerId);
		tenantPtr->SetCreatorId(m_creatorId);
		tenantPtr->SetTenantPermissions(m_permissions);
		tenantPtr->SetActive(true);

		return tenantPtr;
	}
	virtual QByteArrayList GetOwnedOrCreatedTenantIds(const QByteArray& /*userId*/, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return {};
	}
	virtual QByteArrayList GetChildTenantIds(const QByteArray& /*tenantId*/, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return {};
	}
	virtual QByteArrayList FindTenantIdsByName(const QString& tenantName) const override
	{
		return tenantName == m_name ? QByteArrayList{s_alphaId} : QByteArrayList();
	}
	virtual QByteArrayList GetTenantPermissions(const QByteArray& /*tenantId*/) const override { return {}; }
	virtual QByteArray CreateTenant(
				const QString& /*tenantName*/,
				const QString& /*description*/ = QString(),
				const QByteArray& /*ownerId*/ = QByteArray(),
				const QByteArray& /*creatorId*/ = QByteArray(),
				const QByteArray& /*parentTenantId*/ = QByteArray()) override { return {}; }
	virtual QByteArray CreatePartnerTenant(
				const QByteArray& /*tenantId*/,
				const QString& /*tenantName*/,
				const QString& /*description*/,
				const QByteArray& /*ownerId*/,
				const QByteArray& /*creatorTenantId*/,
				const QByteArrayList& /*permissions*/) override { return {}; }
	virtual bool RemoveTenant(const QByteArray& /*tenantId*/) override { return false; }
	virtual bool UpdateTenant(
				const QByteArray& tenantId,
				const QString& tenantName,
				const QString& description,
				const QByteArray& ownerId = QByteArray(),
				bool updateOwner = false) override
	{
		if (tenantId != s_alphaId){
			return false;
		}

		++m_writeCount;
		m_name = tenantName;
		m_description = description;
		if (updateOwner){
			m_ownerId = ownerId;
		}

		return true;
	}
	virtual bool SetTenantActive(const QByteArray& /*tenantId*/, bool /*isActive*/) override { return false; }
	virtual bool SetTenantPermissions(const QByteArray& tenantId, const QByteArrayList& permissions) override
	{
		if (tenantId != s_alphaId){
			return false;
		}

		++m_writeCount;
		m_permissions = permissions;

		return true;
	}
	virtual QByteArray GetSystemTenantId() const override { return {}; }
	virtual bool EnsureSystemTenant() override { return false; }
};


/// The members of Alpha; the ID of a membership is "ms-<user>"
class CTestMembershipManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantMembershipManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestMembershipManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantMembershipManager);
	I_END_COMPONENT;

	QMap<QByteArray, QByteArrayList> m_members = {{s_olgaId, {}}, {s_annaId, {}}, {s_borisId, {}}};
	/// The list says it is not complete
	bool m_isListReadFailing = false;
	/// The membership of this user cannot be read
	QByteArray m_unreadableUserId;
	/// The new membership cannot be stored
	bool m_isAddFailing = false;

	virtual MembershipIds GetMembershipsByTenant(const QByteArray& tenantId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = !m_isListReadFailing;
		}

		QByteArrayList retVal;
		if (tenantId == s_alphaId && !m_isListReadFailing){
			for (const QByteArray& userId : m_members.keys()){
				retVal << "ms-" + userId;
			}
		}

		return retVal;
	}
	virtual MembershipIds GetMembershipsByUser(const QByteArray& /*userId*/, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return {};
	}
	virtual imtauth::ITenantMembershipUniquePtr GetMembership(const QByteArray& membershipId) const override
	{
		const QByteArray userId = membershipId.mid(3);
		if (!m_members.contains(userId) || userId == m_unreadableUserId){
			return {};
		}

		imtauth::ITenantMembershipUniquePtr membershipPtr(new imtauth::CIdentifiableTenantMembership);
		membershipPtr->SetMembershipId(membershipId);
		membershipPtr->SetUserId(userId);
		membershipPtr->SetTenantId(s_alphaId);
		membershipPtr->SetActive(true);
		membershipPtr->SetOrganizationPermissions(m_members.value(userId));

		return membershipPtr;
	}
	virtual imtauth::ITenantMembershipUniquePtr FindMembership(const QByteArray& userId, const QByteArray& tenantId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return tenantId == s_alphaId ? GetMembership("ms-" + userId) : imtauth::ITenantMembershipUniquePtr();
	}
	virtual QByteArray AddMembership(const QByteArray& userId, const QByteArray& tenantId) override
	{
		if (tenantId != s_alphaId || m_members.contains(userId) || m_isAddFailing){
			return {};
		}

		m_members.insert(userId, {});

		return "ms-" + userId;
	}
	virtual bool RemoveMembership(const QByteArray& membershipId) override { return m_members.remove(membershipId.mid(3)) > 0; }
	virtual bool UpdateMembershipOrganizationPermissions(const QByteArray& /*membershipId*/, const QByteArrayList& /*permissions*/) override { return false; }
	bool FindMemberships(const QByteArrayList& userIds, const QByteArray& tenantId, std::vector<imtauth::ITenantMembershipUniquePtr>& memberships) const override
	{
		memberships.clear();
		for (const QByteArray& userId : userIds){
			imtauth::ITenantMembershipUniquePtr membershipPtr = FindMembership(userId, tenantId);
			if (membershipPtr.IsValid()){
				memberships.push_back(std::move(membershipPtr));
			}
		}

		return true;
	}
	virtual bool IsMember(const QByteArray& userId, const QByteArray& tenantId) const override
	{
		return FindMembership(userId, tenantId).IsValid();
	}
};


/// Remembers whose invitations were revoked
class CTestInvitationManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantInvitationManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestInvitationManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantInvitationManager);
	I_END_COMPONENT;

	QByteArrayList m_revokedSenderIds;

	virtual InvitationIds GetInvitationsByTenant(const QByteArray& /*tenantId*/, const Statuses& /*statuses*/ = Statuses()) const override { return {}; }
	virtual InvitationIds GetInvitationsByUser(const QByteArray& /*userId*/, const Statuses& /*statuses*/ = Statuses(), bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return {};
	}
	virtual imtauth::ITenantInvitationUniquePtr GetInvitation(const QByteArray& /*invitationId*/) const override { return {}; }
	virtual imtauth::ITenantInvitationUniquePtr FindPendingInvitation(const QByteArray& /*userId*/, const QByteArray& /*tenantId*/) const override { return {}; }
	virtual QByteArray CreateInvitation(const QByteArray& /*invitedByUserId*/, const QByteArray& /*userId*/, const QByteArray& /*tenantId*/) override { return {}; }
	virtual QByteArray AcceptInvitation(const QByteArray& /*invitationId*/, const QByteArray& /*userId*/) override { return {}; }
	virtual bool RejectInvitation(const QByteArray& /*invitationId*/, const QByteArray& /*userId*/) override { return false; }
	virtual bool RevokeInvitation(const QByteArray& /*invitationId*/, const QByteArray& /*revokedByUserId*/) override { return false; }
	virtual bool ResendInvitation(const QByteArray& /*invitationId*/) override { return false; }
	virtual bool RevokeInvitationsSentBy(
				const QByteArray& /*tenantId*/,
				const QByteArray& invitedByUserId,
				const QByteArray& /*revokedByUserId*/,
				QByteArrayList* /*revokedUserIdsPtr*/ = nullptr) override
	{
		m_revokedSenderIds << invitedByUserId;

		return true;
	}
	virtual imtauth::ITenantInvitation::TenantInvitationStatus GetEffectiveStatus(const imtauth::ITenantInvitation& invitation) const override { return invitation.GetStatus(); }
};


class CTestUserCollectionComp:
			public icomp::CComponentBase,
			public imtbase::CObjectCollectionBase
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestUserCollectionComp);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
		I_REGISTER_INTERFACE(imtbase::IObjectCollectionInfo);
		I_REGISTER_INTERFACE(imtbase::ICollectionInfo);
	I_END_COMPONENT;

protected:
	// reimplemented (imtbase::CObjectCollectionBase)
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& /*typeId*/) const override
	{
		return new imtauth::CIdentifiableUserInfo;
	}
};


class CTestUserInfo: public imtauth::CIdentifiableUserInfo
{
public:
	// reimplemented (imtauth::IUserInfo)
	virtual bool IsAdmin() const override
	{
		return m_isAdmin;
	}

	// reimplemented (istd::IChangeable)
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override
	{
		CTestUserInfo* clonePtr = new CTestUserInfo;
		istd::IChangeableUniquePtr retVal(clonePtr);
		if (!clonePtr->CopyFrom(*this, mode)){
			return nullptr;
		}

		clonePtr->m_isAdmin = m_isAdmin;

		return retVal;
	}

	bool m_isAdmin = false;
};


class CTestTenantManagerControllerComp: public imtauthgql::CTenantManagerControllerComp
{
public:
	using imtauthgql::CTenantManagerControllerComp::OnUpdateTenant;
};


/// The open document of a stored organization
class CTestDocumentServiceComp:
			public icomp::CComponentBase,
			virtual public imtdoc::IDocumentService
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestDocumentServiceComp);
		I_REGISTER_INTERFACE(imtdoc::IDocumentService);
	I_END_COMPONENT;

	imtauth::CIdentifiableTenantInfo m_tenant;
	int m_saveCount = 0;

	virtual QByteArray BeginDocumentTask(TaskType taskType, const TaskParams& /*params*/, Error* /*errorPtr*/ = nullptr) override
	{
		if (taskType == TT_SAVE){
			++m_saveCount;
		}

		return QByteArrayLiteral("task");
	}
	virtual TaskResult WaitForTaskFinished(const QByteArray& /*taskId*/) override { return TaskResult(); }
	virtual DocumentList GetOpenedDocumentList(const QByteArray& /*workspaceId*/) const override { return {}; }
	virtual OperationStatus GetDocumentName(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, QString& /*documentName*/) const override { return OS_FAILED; }
	virtual OperationStatus SetDocumentName(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, const QString& /*documentName*/) override { return OS_FAILED; }
	virtual const istd::IChangeable* GetDocumentPtr(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/) const override { return &m_tenant; }
	virtual OperationStatus GetDocumentData(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, istd::IChangeableSharedPtr& documentPtr) const override
	{
		documentPtr.FromUnique(m_tenant.CloneMe());

		return OS_OK;
	}
	virtual OperationStatus SetDocumentData(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, const istd::IChangeable& document) override
	{
		return m_tenant.CopyFrom(document) ? OS_OK : OS_FAILED;
	}
	virtual OperationStatus ExecuteDocumentMethod(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, const imtdoc::CDocumentMethod& /*method*/) override { return OS_FAILED; }
	virtual OperationStatus GetDocumentUndoManager(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, idoc::IUndoManager*& /*undoManagerPtr*/) const override { return OS_FAILED; }
	virtual OperationStatus RegisterDocumentObserver(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, imod::IObserver& /*observer*/) override { return OS_FAILED; }
	virtual OperationStatus UnregisterDocumentObserver(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, imod::IObserver& /*observer*/) override { return OS_FAILED; }
	virtual void RegisterEventHandler(imtdoc::IDocumentServiceEventHandler& /*handler*/) override {}
	virtual void UnregisterEventHandler(imtdoc::IDocumentServiceEventHandler& /*handler*/) override {}

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& /*archive*/) override { return false; }

protected:
	virtual OperationStatus AccessDocument(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, IDocumentAccessor& /*accessor*/) override { return OS_FAILED; }
};


class CTestTenantDocumentServiceComp: public imtauthgql::CTenantCollectionDocumentServiceComp
{
public:
	using imtauthgql::CTenantCollectionDocumentServiceComp::OnUpdateTenantFromRepresentation;
	using imtauthgql::CTenantCollectionDocumentServiceComp::OnGetTenantRepresentation;
	using imtauthgql::CTenantCollectionDocumentServiceComp::OnGetTenantProperties;
	using imtauthgql::CTenantCollectionDocumentServiceComp::OnSetTenantProperties;
	using imtauthgql::CTenantCollectionDocumentServiceComp::OnGetTenantIconPreview;
};


class CFixture
{
public:
	CFixture()
	{
		tenants->InitComponent();
		memberships->InitComponent();
		invitations->InitComponent();
		users->InitComponent();

		for (const QByteArray& userId : {s_olgaId, s_kiraId, s_annaId, s_borisId, s_evaId, s_superuserId}){
			CTestUserInfo& user = m_users[userId];
			user.SetId(userId);
			user.m_isAdmin = userId == s_superuserId;

			imtauth::CIdentifiableUserInfo storedUser;
			storedUser.SetObjectUuid(userId);
			storedUser.SetId(userId);
			users->InsertNewObject("User", QString(), QString(), &storedUser, userId);
		}

		controller->SetRef("TenantManager", tenants);
		controller->SetRef("MembershipManager", memberships);
		controller->SetRef("InvitationManager", invitations);
		controller->SetRef("UserCollection", users);
		controller->InitComponent();
	}

	/// The request with the stored name; a test changes the fields it checks
	static sdlauth::CUpdateTenantInput MakeInput()
	{
		sdlauth::CUpdateTenantInput input;
		input.tenantId = s_alphaId;
		input.name = QStringLiteral("Alpha");

		return input;
	}

	static void SetMembers(sdlauth::CUpdateTenantInput& input, const QByteArrayList& userIds)
	{
		QList<sdlauth::CTenantMemberEntryInput> members;
		for (const QByteArray& userId : userIds){
			sdlauth::CTenantMemberEntryInput member;
			member.id = userId;
			members << member;
		}

		input.members.Emplace().FromList(members);
	}

	imtgql::IGqlContextSharedPtr MakeContext(const QByteArray& userId, const QByteArray& contextTenantId = QByteArray())
	{
		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetProductId("Puma");
		contextPtr->SetTenantId(contextTenantId);
		if (!userId.isEmpty()){
			contextPtr->SetUserInfo(&m_users[userId]);
			contextPtr->SetUserId(userId);
		}

		return imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr));
	}

	/// The error of the request, empty when it was done
	QString Update(const QByteArray& userId, const sdlauth::CUpdateTenantInput& input, const QByteArray& contextTenantId = QByteArray())
	{
		imtgql::CGqlParamObject inputObject;
		if (!input.WriteToGraphQlObject(inputObject)){
			return QStringLiteral("<the input was not written>");
		}

		imtgql::CGqlRequest request;
		request.SetCommandId(sdlauth::CUpdateTenantGqlRequest::GetCommandId());
		request.AddParam("input", inputObject);

		request.SetGqlContext(MakeContext(userId, contextTenantId));

		QString errorMessage;
		const sdlauth::CUpdateTenantPayload payload = controller->OnUpdateTenant(sdlauth::CUpdateTenantGqlRequest(request, false), request, errorMessage);
		if (payload.success && *payload.success){
			return QString();
		}

		return payload.errorMessage ? QString(*payload.errorMessage) : QStringLiteral("<no success>");
	}

	/// Nothing of Alpha was written: neither its properties nor its members nor the invitations of a member
	bool IsUntouched()
	{
		return tenants->m_writeCount == 0
					&& tenants->m_name == QStringLiteral("Alpha")
					&& tenants->m_description == QStringLiteral("First")
					&& tenants->m_ownerId == s_olgaId
					&& memberships->m_members.keys() == QByteArrayList({s_olgaId, s_annaId, s_borisId})
					&& invitations->m_revokedSenderIds.isEmpty();
	}

	icomp::TSimSharedComponentPtr<CTestTenantManagerComp> tenants;
	icomp::TSimSharedComponentPtr<CTestMembershipManagerComp> memberships;
	icomp::TSimSharedComponentPtr<CTestInvitationManagerComp> invitations;
	icomp::TSimSharedComponentPtr<CTestUserCollectionComp> users;
	icomp::TSimSharedComponentPtr<CTestTenantManagerControllerComp> controller;

private:
	std::map<QByteArray, CTestUserInfo> m_users;
};


const QString s_nameRefusal = QStringLiteral("Permission denied: /OrganizationManagement/Edit/ChangeName");
const QString s_descriptionRefusal = QStringLiteral("Permission denied: /OrganizationManagement/Edit/ChangeDescription");
const QString s_inviteRefusal = QStringLiteral("Permission denied: /OrganizationManagement/Members/Edit/Invite");
const QString s_excludeRefusal = QStringLiteral("Permission denied: /OrganizationManagement/Members/Edit/Exclude");
const QString s_permissionsRefusal = QStringLiteral("Only the creator of the organization, the owner of a sub-organization or the superuser can change its permissions");
const QString s_ownerRefusal = QStringLiteral("Only the current owner can transfer ownership");


/// A picked image, larger than the icon and not square, as base64
QString MakeImage(const QColor& color)
{
	QImage image(300, 200, QImage::Format_RGB32);
	image.fill(color);

	QByteArray data;
	QBuffer buffer(&data);
	buffer.open(QIODevice::WriteOnly);
	image.save(&buffer, "PNG");

	return QString::fromLatin1(data.toBase64());
}


/// The open document of Alpha and the commands of its icon
class CIconFixture
{
public:
	CIconFixture()
	{
		documents->InitComponent();
		documents->m_tenant.SetTenantId(s_alphaId);
		documents->m_tenant.SetTenantName(QStringLiteral("Alpha"));
		documents->m_tenant.SetOwnerId(s_olgaId);
		documents->m_tenant.SetCreatorId(s_kiraId);

		service->SetRef("CollectionDocumentService", documents);
		service->SetRef("MembershipManager", base.memberships);
		service->SetRef("InvitationManager", base.invitations);
		service->SetRef("UserCollection", base.users);
		service->SetRef("TenantManager", base.tenants);
		service->InitComponent();
	}

	/// The error of SetTenantProperties, empty when it was done
	QString SetIcon(const QByteArray& userId, const QString& icon, const QString& name = QString())
	{
		sdlauth::CTenantProperties properties;
		properties.icon = icon;
		if (!name.isEmpty()){
			properties.name = name;
		}

		sdlauth::CSetTenantPropertiesInput input;
		input.documentId = s_documentId;
		input.properties = properties;

		const imtgql::CGqlRequest request = MakeRequest<sdlauth::CSetTenantPropertiesGqlRequest>(userId, input);
		error.clear();
		const sdl::V1_0::imtbase::CDocumentOperationStatus status =
					service->OnSetTenantProperties(sdlauth::CSetTenantPropertiesGqlRequest(request, false), request, error);

		const bool isDone = status.status && *status.status == sdl::V1_0::imtbase::EDocumentOperationStatus::Success;
		if (isDone == error.isEmpty()){
			return error;
		}

		return QStringLiteral("<the status and the error differ>");
	}

	QString Preview(const QByteArray& userId, const QString& image)
	{
		sdlauth::CTenantIconPreviewInput input;
		input.documentId = s_documentId;
		input.image = image;

		const imtgql::CGqlRequest request = MakeRequest<sdlauth::CGetTenantIconPreviewGqlRequest>(userId, input);
		error.clear();
		const sdlauth::CTenantIconPreview preview =
					service->OnGetTenantIconPreview(sdlauth::CGetTenantIconPreviewGqlRequest(request, false), request, error);

		return preview.icon ? QString(*preview.icon) : QString();
	}

	bool UpdateRepresentation(const QByteArray& userId, const QString& icon)
	{
		sdlauth::CTenantData tenant;
		tenant.icon = icon;

		sdlauth::CUpdateTenantFromRepresentationInput input;
		input.documentId = s_documentId;
		input.tenant = tenant;

		const imtgql::CGqlRequest request = MakeRequest<sdlauth::CUpdateTenantFromRepresentationGqlRequest>(userId, input);
		error.clear();
		const sdl::V1_0::imtbase::CDocumentOperationStatus status =
					service->OnUpdateTenantFromRepresentation(sdlauth::CUpdateTenantFromRepresentationGqlRequest(request, false), request, error);

		return status.status && *status.status == sdl::V1_0::imtbase::EDocumentOperationStatus::Success;
	}

	/// The icon in the representation of the organization and in its properties
	QStringList ReadIcons(const QByteArray& userId)
	{
		sdl::V1_0::imtbase::CDocumentId input;
		input.id = s_documentId;

		const imtgql::CGqlRequest tenantRequest = MakeRequest<sdlauth::CGetTenantRepresentationGqlRequest>(userId, input);
		const sdlauth::CTenantData tenant =
					service->OnGetTenantRepresentation(sdlauth::CGetTenantRepresentationGqlRequest(tenantRequest, false), tenantRequest, error);

		const imtgql::CGqlRequest propertiesRequest = MakeRequest<sdlauth::CGetTenantPropertiesGqlRequest>(userId, input);
		const sdlauth::CTenantProperties properties =
					service->OnGetTenantProperties(sdlauth::CGetTenantPropertiesGqlRequest(propertiesRequest, false), propertiesRequest, error);

		return {tenant.icon ? QString(*tenant.icon) : QString(), properties.icon ? QString(*properties.icon) : QString()};
	}

	CFixture base;
	icomp::TSimSharedComponentPtr<CTestDocumentServiceComp> documents;
	icomp::TSimSharedComponentPtr<CTestTenantDocumentServiceComp> service;
	/// The error of the last request
	QString error;

private:
	static const inline QByteArray s_documentId = QByteArrayLiteral("document");

	template <class GqlRequest, class Input>
	imtgql::CGqlRequest MakeRequest(const QByteArray& userId, const Input& input)
	{
		imtgql::CGqlParamObject inputObject;
		input.WriteToGraphQlObject(inputObject);

		imtgql::CGqlRequest request;
		request.SetCommandId(GqlRequest::GetCommandId());
		request.AddParam("input", inputObject);
		request.SetGqlContext(base.MakeContext(userId));

		return request;
	}
};


} // anonymous namespace


void CTenantUpdateControllerTest::testName_NeedsItsOwnRight()
{
	CFixture fixture;
	sdlauth::CUpdateTenantInput input = CFixture::MakeInput();
	input.name = QStringLiteral("Renamed");

	fixture.memberships->m_members[s_annaId] = {imtauthgql::s_changeOrganizationDescriptionPermission};
	QCOMPARE(fixture.Update(s_annaId, input), s_nameRefusal);
	QVERIFY(fixture.IsUntouched());

	fixture.memberships->m_members[s_annaId] = {imtauthgql::s_changeOrganizationNamePermission};
	QCOMPARE(fixture.Update(s_annaId, input), QString());
	QCOMPARE(fixture.tenants->m_name, QStringLiteral("Renamed"));
	QCOMPARE(fixture.tenants->m_description, QStringLiteral("First"));
}


void CTenantUpdateControllerTest::testDescription_NeedsItsOwnRight()
{
	CFixture fixture;
	sdlauth::CUpdateTenantInput input = CFixture::MakeInput();
	input.description = QStringLiteral("Second");

	fixture.memberships->m_members[s_annaId] = {imtauthgql::s_changeOrganizationNamePermission};
	QCOMPARE(fixture.Update(s_annaId, input), s_descriptionRefusal);
	QVERIFY(fixture.IsUntouched());

	fixture.memberships->m_members[s_annaId] = {imtauthgql::s_changeOrganizationDescriptionPermission};
	QCOMPARE(fixture.Update(s_annaId, input), QString());
	QCOMPARE(fixture.tenants->m_name, QStringLiteral("Alpha"));
	QCOMPARE(fixture.tenants->m_description, QStringLiteral("Second"));
}


void CTenantUpdateControllerTest::testEditRights_ChangeNeitherOwnerNorMembers_data()
{
	QTest::addColumn<QByteArrayList>("permissions");

	QTest::newRow("name") << QByteArrayList{imtauthgql::s_changeOrganizationNamePermission};
	QTest::newRow("description") << QByteArrayList{imtauthgql::s_changeOrganizationDescriptionPermission};
	QTest::newRow("both") << imtauthgql::GetEditOrganizationPermissions();
}


void CTenantUpdateControllerTest::testEditRights_ChangeNeitherOwnerNorMembers()
{
	QFETCH(QByteArrayList, permissions);

	CFixture fixture;
	fixture.memberships->m_members[s_annaId] = permissions;

	// She makes herself the owner
	sdlauth::CUpdateTenantInput owner = CFixture::MakeInput();
	owner.ownerId = s_annaId;
	QCOMPARE(fixture.Update(s_annaId, owner), s_ownerRefusal);
	QVERIFY(fixture.IsUntouched());

	sdlauth::CUpdateTenantInput added = CFixture::MakeInput();
	CFixture::SetMembers(added, {s_olgaId, s_annaId, s_borisId, s_evaId});
	QCOMPARE(fixture.Update(s_annaId, added), s_inviteRefusal);
	QVERIFY(fixture.IsUntouched());

	sdlauth::CUpdateTenantInput removed = CFixture::MakeInput();
	CFixture::SetMembers(removed, {s_olgaId, s_annaId});
	QCOMPARE(fixture.Update(s_annaId, removed), s_excludeRefusal);
	QVERIFY(fixture.IsUntouched());
}


void CTenantUpdateControllerTest::testMembers_InviteAndExcludeAreSeparate()
{
	sdlauth::CUpdateTenantInput added = CFixture::MakeInput();
	CFixture::SetMembers(added, {s_olgaId, s_annaId, s_borisId, s_evaId});
	sdlauth::CUpdateTenantInput removed = CFixture::MakeInput();
	CFixture::SetMembers(removed, {s_olgaId, s_annaId});
	sdlauth::CUpdateTenantInput replaced = CFixture::MakeInput();
	CFixture::SetMembers(replaced, {s_olgaId, s_annaId, s_evaId});

	{
		CFixture fixture;
		fixture.memberships->m_members[s_annaId] = {imtauthgql::s_inviteOrganizationMemberPermission};
		QCOMPARE(fixture.Update(s_annaId, removed), s_excludeRefusal);
		QCOMPARE(fixture.Update(s_annaId, replaced), s_excludeRefusal);
		QVERIFY(fixture.IsUntouched());
		QCOMPARE(fixture.Update(s_annaId, added), QString());
		QCOMPARE(fixture.memberships->m_members.keys(), QByteArrayList({s_olgaId, s_annaId, s_borisId, s_evaId}));
	}

	{
		CFixture fixture;
		fixture.memberships->m_members[s_annaId] = {imtauthgql::s_excludeOrganizationMemberPermission};
		QCOMPARE(fixture.Update(s_annaId, added), s_inviteRefusal);
		QCOMPARE(fixture.Update(s_annaId, replaced), s_inviteRefusal);
		QVERIFY(fixture.IsUntouched());
		QCOMPARE(fixture.Update(s_annaId, removed), QString());
		QCOMPARE(fixture.memberships->m_members.keys(), QByteArrayList({s_olgaId, s_annaId}));
		QCOMPARE(fixture.invitations->m_revokedSenderIds, QByteArrayList({s_borisId}));
	}

	// The owner, the creator and the superuser need no right
	for (const QByteArray& userId : {s_olgaId, s_kiraId, s_superuserId}){
		CFixture fixture;
		QCOMPARE(fixture.Update(userId, replaced), QString());
		QCOMPARE(fixture.memberships->m_members.keys(), QByteArrayList({s_olgaId, s_annaId, s_evaId}));
	}
}


void CTenantUpdateControllerTest::testMembers_AMemberLeaves()
{
	// As in the organization editor: who leaves needs no right, neither to exclude nor any other
	sdlauth::CUpdateTenantInput input = CFixture::MakeInput();
	CFixture::SetMembers(input, {s_olgaId, s_borisId});

	for (const QByteArrayList& permissions : {QByteArrayList(), QByteArrayList{imtauthgql::s_changeOrganizationNamePermission}}){
		CFixture fixture;
		fixture.memberships->m_members[s_annaId] = permissions;

		QCOMPARE(fixture.Update(s_annaId, input), QString());
		QCOMPARE(fixture.memberships->m_members.keys(), QByteArrayList({s_olgaId, s_borisId}));
		QCOMPARE(fixture.invitations->m_revokedSenderIds, QByteArrayList({s_annaId}));
		QCOMPARE(fixture.tenants->m_name, QStringLiteral("Alpha"));
		QCOMPARE(fixture.tenants->m_ownerId, s_olgaId);
	}
}


void CTenantUpdateControllerTest::testMembers_LeavingAllowsNothingElse()
{
	// Anna has no right at all
	CFixture fixture;
	// Copies of an input share its fields
	auto makeLeaving = [](){
		sdlauth::CUpdateTenantInput retVal = CFixture::MakeInput();
		CFixture::SetMembers(retVal, {s_olgaId, s_borisId});

		return retVal;
	};

	sdlauth::CUpdateTenantInput input = makeLeaving();
	input.name = QStringLiteral("Renamed");
	QCOMPARE(fixture.Update(s_annaId, input), s_nameRefusal);

	input = makeLeaving();
	input.description = QStringLiteral("Second");
	QCOMPARE(fixture.Update(s_annaId, input), s_descriptionRefusal);

	input = makeLeaving();
	input.ownerId = s_borisId;
	QCOMPARE(fixture.Update(s_annaId, input), s_ownerRefusal);

	input = makeLeaving();
	input.tenantPermissions.Emplace().FromList({"/Product/View"});
	QVERIFY(!fixture.Update(s_annaId, input).isEmpty());

	input = makeLeaving();
	CFixture::SetMembers(input, {s_olgaId});
	QCOMPARE(fixture.Update(s_annaId, input), s_excludeRefusal);

	input = makeLeaving();
	CFixture::SetMembers(input, {s_olgaId, s_borisId, s_evaId});
	QCOMPARE(fixture.Update(s_annaId, input), s_inviteRefusal);

	// She stays: nothing opens the request to her
	input = makeLeaving();
	CFixture::SetMembers(input, {s_olgaId, s_annaId, s_borisId});
	QVERIFY(fixture.Update(s_annaId, input).startsWith(QStringLiteral("Access denied")));

	// Neither a user who is no member nor a member working in another organization leaves
	QVERIFY(fixture.Update(s_evaId, makeLeaving()).startsWith(QStringLiteral("Access denied")));
	QVERIFY(fixture.Update(s_annaId, makeLeaving(), s_betaId).startsWith(QStringLiteral("Access denied")));
	QVERIFY(fixture.IsUntouched());
}


void CTenantUpdateControllerTest::testMembers_UnknownUserChangesNothing()
{
	// Boris would be removed and the organization renamed by the same request
	CFixture fixture;
	sdlauth::CUpdateTenantInput input = CFixture::MakeInput();
	input.name = QStringLiteral("Renamed");

	for (const QByteArray& userId : {QByteArrayLiteral("eva"), QByteArrayLiteral("b0000000-0000-4000-8000-000000000099")}){
		CFixture::SetMembers(input, {s_olgaId, s_annaId, userId});
		QCOMPARE(fixture.Update(s_olgaId, input), QStringLiteral("User '%1' not found").arg(QString::fromUtf8(userId)));
		QVERIFY(fixture.IsUntouched());
	}
}


void CTenantUpdateControllerTest::testMembers_FailedAdditionIsReported()
{
	CFixture fixture;
	fixture.memberships->m_isAddFailing = true;
	sdlauth::CUpdateTenantInput input = CFixture::MakeInput();
	CFixture::SetMembers(input, {s_olgaId, s_annaId, s_borisId, s_evaId});

	QCOMPARE(fixture.Update(s_olgaId, input), QStringLiteral("A member could not be added. Try again."));

	// The request is repeated as it is
	fixture.memberships->m_isAddFailing = false;
	QCOMPARE(fixture.Update(s_olgaId, input), QString());
	QVERIFY(fixture.memberships->m_members.contains(s_evaId));
}


void CTenantUpdateControllerTest::testOwner_ChangedByTheOwnerAndTheSuperuserOnly()
{
	sdlauth::CUpdateTenantInput toBoris = CFixture::MakeInput();
	toBoris.ownerId = s_borisId;

	{
		// The creator manages the organization and does not give it away
		CFixture fixture;
		QCOMPARE(fixture.Update(s_kiraId, toBoris), s_ownerRefusal);
		QVERIFY(fixture.IsUntouched());
	}

	for (const QByteArray& userId : {s_olgaId, s_superuserId}){
		CFixture fixture;

		sdlauth::CUpdateTenantInput toEva = CFixture::MakeInput();
		toEva.ownerId = s_evaId;
		QCOMPARE(fixture.Update(userId, toEva), QStringLiteral("New owner must be a member of the tenant"));
		QVERIFY(fixture.IsUntouched());

		QCOMPARE(fixture.Update(userId, toBoris), QString());
		QCOMPARE(fixture.tenants->m_ownerId, s_borisId);
	}

	{
		// The new owner is not removed by the same request
		CFixture fixture;
		sdlauth::CUpdateTenantInput input = toBoris;
		CFixture::SetMembers(input, {s_olgaId});
		QCOMPARE(fixture.Update(s_olgaId, input), QString());
		QCOMPARE(fixture.tenants->m_ownerId, s_borisId);
		QCOMPARE(fixture.memberships->m_members.keys(), QByteArrayList({s_olgaId, s_borisId}));
	}
}


void CTenantUpdateControllerTest::testPermissions_WithoutCreatorBySuperuserOnly()
{
	// An organization stored without a creator is not open to everybody
	CFixture fixture;
	fixture.tenants->m_creatorId.clear();
	fixture.memberships->m_members[s_annaId] = {imtauthgql::s_changeOrganizationNamePermission};

	sdlauth::CUpdateTenantInput input = CFixture::MakeInput();
	input.tenantPermissions.Emplace().FromList({"/Product/View"});
	QCOMPARE(fixture.Update(s_annaId, input), s_permissionsRefusal);
	QCOMPARE(fixture.Update(s_olgaId, input), s_permissionsRefusal);

	// Neither together with leaving
	CFixture::SetMembers(input, {s_olgaId, s_borisId});
	QCOMPARE(fixture.Update(s_borisId, input), QString("Access denied: insufficient permissions to manage tenant"));
	QCOMPARE(fixture.Update(s_annaId, input), s_permissionsRefusal);
	QVERIFY(fixture.IsUntouched());
	QVERIFY(fixture.tenants->m_permissions.isEmpty());

	sdlauth::CUpdateTenantInput superuserInput = CFixture::MakeInput();
	superuserInput.tenantPermissions.Emplace().FromList({"/Product/View"});
	QCOMPARE(fixture.Update(s_superuserId, superuserInput), QString());
	QCOMPARE(fixture.tenants->m_permissions, QByteArrayList({"/Product/View"}));
}


void CTenantUpdateControllerTest::testDocument_StoredOrganizationKeepsItsCreatorAndOwner()
{
	// A member who saves the document of an organization without a creator or an owner becomes neither
	CFixture fixture;
	icomp::TSimSharedComponentPtr<CTestDocumentServiceComp> documents;
	icomp::TSimSharedComponentPtr<CTestTenantDocumentServiceComp> service;
	documents->InitComponent();
	service->SetRef("CollectionDocumentService", documents);
	service->SetRef("MembershipManager", fixture.memberships);
	service->SetRef("InvitationManager", fixture.invitations);
	service->SetRef("UserCollection", fixture.users);
	service->SetRef("TenantManager", fixture.tenants);
	service->InitComponent();

	auto update = [&](bool changesPermissions){
		sdlauth::CTenantData tenant;
		tenant.id = s_alphaId;
		tenant.ownerId = s_annaId;
		if (changesPermissions){
			tenant.tenantPermissions.Emplace().FromList({"/Product/View"});
		}

		sdlauth::CUpdateTenantFromRepresentationInput input;
		input.documentId = QByteArrayLiteral("document");
		input.tenant = tenant;

		imtgql::CGqlParamObject inputObject;
		if (!input.WriteToGraphQlObject(inputObject)){
			return false;
		}

		imtgql::CGqlRequest request;
		request.SetCommandId(sdlauth::CUpdateTenantFromRepresentationGqlRequest::GetCommandId());
		request.AddParam("input", inputObject);
		request.SetGqlContext(fixture.MakeContext(s_annaId));

		QString errorMessage;
		const sdl::V1_0::imtbase::CDocumentOperationStatus status =
					service->OnUpdateTenantFromRepresentation(sdlauth::CUpdateTenantFromRepresentationGqlRequest(request, false), request, errorMessage);

		return status.status && *status.status == sdl::V1_0::imtbase::EDocumentOperationStatus::Success;
	};

	documents->m_tenant.SetTenantId(s_alphaId);
	documents->m_tenant.SetTenantName(QStringLiteral("Alpha"));

	QVERIFY(!update(true));
	QCOMPARE(documents->m_saveCount, 0);

	QVERIFY(update(false));
	QCOMPARE(documents->m_saveCount, 1);
	QCOMPARE(documents->m_tenant.GetCreatorId(), QByteArray());
	QCOMPARE(documents->m_tenant.GetOwnerId(), QByteArray());

	// The document of a new organization still gets both
	documents->m_tenant.SetTenantId(QByteArray());
	QVERIFY(update(true));
	QCOMPARE(documents->m_tenant.GetCreatorId(), s_annaId);
	QCOMPARE(documents->m_tenant.GetOwnerId(), s_annaId);
	QCOMPARE(documents->m_tenant.GetTenantPermissions(), QByteArrayList({"/Product/View"}));
}


void CTenantUpdateControllerTest::testDocument_IconNeedsTheRightOfTheName()
{
	const QString image = MakeImage(Qt::blue);

	CIconFixture fixture;

	// Anna is a member without the right, Eva no member, and both keep the organization as it is
	QCOMPARE(fixture.SetIcon(s_annaId, image), s_nameRefusal);
	QCOMPARE(fixture.SetIcon(s_evaId, image), QStringLiteral("Access denied"));
	QCOMPARE(fixture.Preview(s_annaId, image), QString());
	QCOMPARE(fixture.error, s_nameRefusal);
	fixture.Preview(s_evaId, image);
	QCOMPARE(fixture.error, QStringLiteral("Access denied"));
	QCOMPARE(fixture.documents->m_saveCount, 0);
	QVERIFY(fixture.documents->m_tenant.GetTenantIcon().isEmpty());

	// The right to change the description does not open the icon
	fixture.base.memberships->m_members[s_annaId] = {imtauthgql::s_changeOrganizationDescriptionPermission};
	QCOMPARE(fixture.SetIcon(s_annaId, image), s_nameRefusal);

	fixture.base.memberships->m_members[s_annaId] = {imtauthgql::s_changeOrganizationNamePermission};
	QCOMPARE(fixture.SetIcon(s_annaId, image), QString());
	QCOMPARE(fixture.documents->m_saveCount, 1);
	QVERIFY(!fixture.documents->m_tenant.GetTenantIcon().isEmpty());

	// The owner needs no right; nor does Boris when he sends the stored icon back
	QCOMPARE(fixture.SetIcon(s_olgaId, MakeImage(Qt::green)), QString());
	QCOMPARE(fixture.documents->m_saveCount, 2);
	QCOMPARE(fixture.SetIcon(s_borisId, QString::fromLatin1(fixture.documents->m_tenant.GetTenantIcon())), QString());
	QCOMPARE(fixture.documents->m_saveCount, 2);
	QCOMPARE(fixture.SetIcon(s_borisId, QString()), s_nameRefusal);
	QVERIFY(!fixture.documents->m_tenant.GetTenantIcon().isEmpty());
}


void CTenantUpdateControllerTest::testDocument_IconIsCutRemovedAndRefused()
{
	CIconFixture fixture;
	QCOMPARE(fixture.SetIcon(s_olgaId, MakeImage(Qt::blue)), QString());

	const QByteArray icon = fixture.documents->m_tenant.GetTenantIcon();
	const QImage image = QImage::fromData(QByteArray::fromBase64(icon), "PNG");
	QCOMPARE(image.size(), QSize(imtauth::OrganizationIcon::s_iconSize, imtauth::OrganizationIcon::s_iconSize));
	QCOMPARE(qAlpha(image.pixel(0, 0)), 0);

	// The editor reads the stored icon in both of its representations
	QCOMPARE(fixture.ReadIcons(s_borisId), QStringList({QString::fromLatin1(icon), QString::fromLatin1(icon)}));

	// What is no image changes nothing, the name sent with it neither
	QCOMPARE(fixture.SetIcon(s_olgaId, QStringLiteral("no image"), QStringLiteral("Renamed")), QStringLiteral("The file is not a PNG or JPEG image"));
	QCOMPARE(fixture.documents->m_tenant.GetTenantIcon(), icon);
	QCOMPARE(fixture.documents->m_tenant.GetTenantName(), QStringLiteral("Alpha"));
	QCOMPARE(fixture.documents->m_saveCount, 1);

	QCOMPARE(fixture.SetIcon(s_olgaId, QString()), QString());
	QVERIFY(fixture.documents->m_tenant.GetTenantIcon().isEmpty());
	QCOMPARE(fixture.documents->m_saveCount, 2);
}


void CTenantUpdateControllerTest::testDocument_NewOrganizationTakesItsIcon()
{
	CIconFixture fixture;

	// The representation of a stored organization does not change the icon
	QVERIFY(fixture.UpdateRepresentation(s_olgaId, MakeImage(Qt::blue)));
	QVERIFY(fixture.documents->m_tenant.GetTenantIcon().isEmpty());

	// A new one is made by a user of no organization
	fixture.documents->m_tenant.SetTenantId(QByteArray());
	QVERIFY(!fixture.UpdateRepresentation(s_evaId, QStringLiteral("no image")));
	QCOMPARE(fixture.error, QStringLiteral("The file is not a PNG or JPEG image"));

	const QString icon = fixture.Preview(s_evaId, MakeImage(Qt::blue));
	QCOMPARE(fixture.error, QString());
	QVERIFY(fixture.UpdateRepresentation(s_evaId, icon));
	QCOMPARE(QString::fromLatin1(fixture.documents->m_tenant.GetTenantIcon()), icon);
}


void CTenantUpdateControllerTest::testDocument_IconPreviewStoresNothing()
{
	CIconFixture fixture;
	const QString icon = fixture.Preview(s_olgaId, MakeImage(Qt::blue));
	QCOMPARE(fixture.error, QString());
	QCOMPARE(fixture.documents->m_saveCount, 0);
	QVERIFY(fixture.documents->m_tenant.GetTenantIcon().isEmpty());

	// Saved, the icon is the one the preview showed
	QCOMPARE(fixture.SetIcon(s_olgaId, icon), QString());
	QCOMPARE(QString::fromLatin1(fixture.documents->m_tenant.GetTenantIcon()), icon);

	QCOMPARE(fixture.Preview(s_olgaId, QStringLiteral("no image")), QString());
	QCOMPARE(fixture.error, QStringLiteral("The file is not a PNG or JPEG image"));
}


void CTenantUpdateControllerTest::testUnchangedFields_NeedNoRight()
{
	// A client sending the whole organization back is refused nothing it did not change
	sdlauth::CUpdateTenantInput input = CFixture::MakeInput();
	input.description = QStringLiteral("Second");
	input.ownerId = s_olgaId;
	CFixture::SetMembers(input, {s_olgaId, s_annaId, s_borisId});

	CFixture fixture;
	fixture.memberships->m_members[s_annaId] = {imtauthgql::s_changeOrganizationDescriptionPermission};
	QCOMPARE(fixture.Update(s_annaId, input), QString());
	QCOMPARE(fixture.tenants->m_description, QStringLiteral("Second"));
	QCOMPARE(fixture.tenants->m_ownerId, s_olgaId);
	QCOMPARE(fixture.memberships->m_members.size(), 3);

	// The owner and the creator stay whether the list names them or not
	CFixture::SetMembers(input, {s_annaId, s_borisId});
	QCOMPARE(fixture.Update(s_annaId, input), QString());
	QCOMPARE(fixture.memberships->m_members.size(), 3);
}


void CTenantUpdateControllerTest::testMissingInput_IsRefused_data()
{
	QTest::addColumn<QByteArray>("commandId");

	const QByteArrayList commandIds = {
		sdlauth::CGetTenantGqlRequest::GetCommandId(),
		sdlauth::CGetTenantPermissionsGqlRequest::GetCommandId(),
		sdlauth::CGetPartnerTenantGqlRequest::GetCommandId(),
		sdlauth::CGetConnectionCodeGqlRequest::GetCommandId(),
		sdlauth::CCreateTenantGqlRequest::GetCommandId(),
		sdlauth::CUpdateTenantGqlRequest::GetCommandId(),
		sdlauth::CRemoveTenantGqlRequest::GetCommandId(),
		sdlauth::CSetTenantActiveGqlRequest::GetCommandId(),
		sdlauth::CCreatePartnerTenantGqlRequest::GetCommandId(),
		sdlauth::CSetPartnerTenantPermissionsGqlRequest::GetCommandId(),
		sdlauth::CCreateConnectionRequestGqlRequest::GetCommandId(),
		sdlauth::CRemoveConnectionGqlRequest::GetCommandId()
	};

	for (const QByteArray& commandId : commandIds){
		QTest::newRow(commandId.constData()) << commandId;
	}
}


void CTenantUpdateControllerTest::testMissingInput_IsRefused()
{
	QFETCH(QByteArray, commandId);

	CFixture fixture;

	imtgql::CGqlRequest request;
	request.SetCommandId(commandId);
	request.SetGqlContext(fixture.MakeContext(s_olgaId));

	// The handlers read the input without a check, so the request must not reach them
	const imtgql::IGqlRequestHandler& handler = *fixture.controller;
	QString errorMessage;
	handler.CreateResponse(request, errorMessage);
	QVERIFY(errorMessage.contains(QString::fromUtf8(commandId)));
	QVERIFY(fixture.IsUntouched());
}


void CTenantUpdateControllerTest::testOutsiders_AreRefused()
{
	CFixture fixture;
	const sdlauth::CUpdateTenantInput input = CFixture::MakeInput();

	QVERIFY(fixture.Update(QByteArray(), input).startsWith(QStringLiteral("Access denied")));
	QVERIFY(fixture.Update(s_evaId, input).startsWith(QStringLiteral("Access denied")));
	QVERIFY(fixture.Update(s_borisId, input).startsWith(QStringLiteral("Access denied")));
	QVERIFY(fixture.Update(s_olgaId, input, s_betaId).startsWith(QStringLiteral("Access denied")));
	QVERIFY(fixture.IsUntouched());
}


void CTenantUpdateControllerTest::testUnreadMembers_ChangeNothing()
{
	const QString refusal = QStringLiteral("The members of the organization could not be read. Try again.");
	sdlauth::CUpdateTenantInput input = CFixture::MakeInput();
	input.name = QStringLiteral("Renamed");
	CFixture::SetMembers(input, {s_olgaId, s_annaId});

	CFixture fixture;
	fixture.memberships->m_isListReadFailing = true;
	QCOMPARE(fixture.Update(s_olgaId, input), refusal);

	fixture.memberships->m_isListReadFailing = false;
	fixture.memberships->m_unreadableUserId = s_borisId;
	QCOMPARE(fixture.Update(s_olgaId, input), refusal);
	QVERIFY(fixture.IsUntouched());
}


I_ADD_TEST(CTenantUpdateControllerTest);


