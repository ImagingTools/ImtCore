// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CTenantUpdateControllerTest.h"


// STL includes
#include <map>

// Qt includes
#include <QtCore/QMap>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CTenantInfo.h>
#include <imtauth/CTenantMembership.h>
#include <imtauth/CUserInfo.h>
#include <imtauthgql/CTenantManagerControllerComp.h>
#include <imtauthgql/TenantAccess.h>
#include <imtbase/CObjectCollectionBase.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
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
		tenantPtr->SetCreatorId(s_kiraId);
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
	virtual bool SetTenantPermissions(const QByteArray& /*tenantId*/, const QByteArrayList& /*permissions*/) override { return false; }
	virtual bool SetTenantHierarchy(const QByteArray& /*tenantId*/, const QByteArray& /*parentTenantId*/) override { return false; }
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

		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetProductId("Puma");
		contextPtr->SetTenantId(contextTenantId);
		if (!userId.isEmpty()){
			contextPtr->SetUserInfo(&m_users[userId]);
			contextPtr->SetUserId(userId);
		}
		request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));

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
const QString s_ownerRefusal = QStringLiteral("Only the current owner can transfer ownership");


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


