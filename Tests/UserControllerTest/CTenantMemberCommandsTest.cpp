// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CTenantMemberCommandsTest.h"


// Qt includes
#include <QtCore/QMap>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CTenantInfo.h>
#include <imtauth/CTenantInvitation.h>
#include <imtauth/CTenantMembership.h>
#include <imtauth/CUserInfo.h>
#include <imtauthgql/CTenantMembershipManagerControllerComp.h>
#include <imtauthgql/TenantAccess.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/TenantMemberships.h>


namespace
{


namespace sdlauth = sdl::V1_0::imtauth;


const QByteArray s_invitationId = QByteArrayLiteral("5f0c3a86-7f0b-4b8e-9a53-0d6a5a3f7c11");


/// Alpha, created by Kira and owned by Olga
class CTestOrganizationsComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestOrganizationsComp);
		I_REGISTER_INTERFACE(imtauth::ITenantManager);
	I_END_COMPONENT;

	virtual QByteArrayList GetTenantIds() const override { return {"alpha"}; }
	virtual imtauth::ITenantInfoUniquePtr GetTenant(const QByteArray& tenantId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		if (tenantId != "alpha"){
			return imtauth::ITenantInfoUniquePtr();
		}

		imtauth::ITenantInfoUniquePtr tenantPtr(new imtauth::CIdentifiableTenantInfo);
		tenantPtr->SetTenantId(tenantId);
		tenantPtr->SetOwnerId("olga");
		tenantPtr->SetCreatorId("kira");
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
	virtual QByteArrayList FindTenantIdsByName(const QString& /*tenantName*/) const override { return {}; }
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
				const QByteArray& /*tenantId*/,
				const QString& /*tenantName*/,
				const QString& /*description*/,
				const QByteArray& /*ownerId*/ = QByteArray(),
				bool /*updateOwner*/ = false) override { return false; }
	virtual bool SetTenantActive(const QByteArray& /*tenantId*/, bool /*isActive*/) override { return false; }
	virtual bool SetTenantPermissions(const QByteArray& /*tenantId*/, const QByteArrayList& /*permissions*/) override { return false; }
	virtual QByteArray GetSystemTenantId() const override { return {}; }
	virtual bool EnsureSystemTenant() override { return false; }
};


/// The members of Alpha; the ID of a membership is the ID of its user. Every change is counted
class CTestMembersComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantMembershipManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestMembersComp);
		I_REGISTER_INTERFACE(imtauth::ITenantMembershipManager);
	I_END_COMPONENT;

	QMap<QByteArray, QByteArrayList> m_members = {
		{"olga", {}},
		{"plain", {}},
		{"target", {}},
		{"inviter", {imtauthgql::s_inviteOrganizationMemberPermission}},
		{"excluder", {imtauthgql::s_excludeOrganizationMemberPermission}},
		{"roles", {imtauthgql::s_changeOrganizationMemberRolePermission}},
		{"rights", {imtauthgql::s_changeOrganizationPermissionsPermission}}};
	int m_changeCount = 0;

	virtual MembershipIds GetMembershipsByTenant(const QByteArray& /*tenantId*/, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return m_members.keys();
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
		return FindMembership(membershipId, "alpha");
	}
	virtual imtauth::ITenantMembershipUniquePtr FindMembership(const QByteArray& userId, const QByteArray& tenantId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		if (!IsMember(userId, tenantId)){
			return {};
		}

		imtauth::ITenantMembershipUniquePtr membershipPtr(new imtauth::CIdentifiableTenantMembership);
		membershipPtr->SetUserId(userId);
		membershipPtr->SetTenantId(tenantId);
		membershipPtr->SetActive(true);
		membershipPtr->SetOrganizationPermissions(m_members.value(userId));

		return membershipPtr;
	}
	virtual QByteArray AddMembership(const QByteArray& userId, const QByteArray& /*tenantId*/) override
	{
		++m_changeCount;
		return userId;
	}
	virtual bool RemoveMembership(const QByteArray& /*membershipId*/) override
	{
		++m_changeCount;
		return true;
	}
	virtual bool UpdateMembershipOrganizationPermissions(const QByteArray& /*membershipId*/, const QByteArrayList& /*permissions*/) override
	{
		++m_changeCount;
		return true;
	}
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
		return tenantId == "alpha" && m_members.contains(userId);
	}
};


/// One pending invitation to Alpha. Every change is counted
class CTestInvitationsComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantInvitationManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestInvitationsComp);
		I_REGISTER_INTERFACE(imtauth::ITenantInvitationManager);
	I_END_COMPONENT;

	int m_changeCount = 0;

	virtual InvitationIds GetInvitationsByTenant(const QByteArray& /*tenantId*/, const Statuses& /*statuses*/ = Statuses()) const override { return {}; }
	virtual InvitationIds GetInvitationsByUser(const QByteArray& /*userId*/, const Statuses& /*statuses*/ = Statuses(), bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return {};
	}
	virtual imtauth::ITenantInvitationUniquePtr GetInvitation(const QByteArray& invitationId) const override
	{
		if (invitationId != s_invitationId){
			return {};
		}

		imtauth::ITenantInvitationUniquePtr invitationPtr(new imtauth::CIdentifiableTenantInvitation);
		invitationPtr->SetTenantId("alpha");
		invitationPtr->SetUserId("guest");
		invitationPtr->SetInvitedByUserId("olga");

		return invitationPtr;
	}
	virtual imtauth::ITenantInvitationUniquePtr FindPendingInvitation(const QByteArray& /*userId*/, const QByteArray& /*tenantId*/) const override { return {}; }
	virtual QByteArray CreateInvitation(const QByteArray& /*invitedByUserId*/, const QByteArray& /*userId*/, const QByteArray& /*tenantId*/) override
	{
		++m_changeCount;
		return s_invitationId;
	}
	virtual QByteArray AcceptInvitation(const QByteArray& /*invitationId*/, const QByteArray& /*userId*/) override { return {}; }
	virtual bool RejectInvitation(const QByteArray& /*invitationId*/, const QByteArray& /*userId*/) override { return false; }
	virtual bool RevokeInvitation(const QByteArray& /*invitationId*/, const QByteArray& /*revokedByUserId*/) override
	{
		++m_changeCount;
		return true;
	}
	virtual bool ResendInvitation(const QByteArray& /*invitationId*/) override
	{
		++m_changeCount;
		return true;
	}
	virtual bool RevokeInvitationsSentBy(
				const QByteArray& /*tenantId*/,
				const QByteArray& /*invitedByUserId*/,
				const QByteArray& /*revokedByUserId*/,
				QByteArrayList* /*revokedUserIdsPtr*/ = nullptr) override { return true; }
	virtual imtauth::ITenantInvitation::TenantInvitationStatus GetEffectiveStatus(const imtauth::ITenantInvitation& invitation) const override { return invitation.GetStatus(); }
};


class CTestMemberControllerComp: public imtauthgql::CTenantMembershipManagerControllerComp
{
public:
	using imtauthgql::CTenantMembershipManagerControllerComp::OnAddMembership;
	using imtauthgql::CTenantMembershipManagerControllerComp::OnCreateTenantInvitation;
	using imtauthgql::CTenantMembershipManagerControllerComp::OnRevokeTenantInvitation;
	using imtauthgql::CTenantMembershipManagerControllerComp::OnResendTenantInvitation;
	using imtauthgql::CTenantMembershipManagerControllerComp::OnRemoveMembership;
	using imtauthgql::CTenantMembershipManagerControllerComp::OnUpdateMembershipPermissions;
};


class CFixture
{
public:
	CFixture()
	{
		tenants->InitComponent();
		members->InitComponent();
		invitations->InitComponent();

		controller->SetRef("TenantManager", tenants);
		controller->SetRef("MembershipManager", members);
		controller->SetRef("InvitationManager", invitations);
		controller->InitComponent();
	}

	/// The error of the command, empty if it was done. The commands are named as in the table of testCommands
	QString Run(
				const QString& command,
				const QByteArray& userId,
				const QByteArray& contextTenantId = QByteArray(),
				const QByteArray& memberId = "target",
				const QByteArrayList& permissions = QByteArrayList())
	{
		if (command == QStringLiteral("add")){
			sdlauth::CAddMembershipInput input;
			input.userId = QByteArrayLiteral("guest");
			input.tenantId = QByteArrayLiteral("alpha");
			return Execute<sdlauth::CAddMembershipGqlRequest>(&CTestMemberControllerComp::OnAddMembership, input, userId, contextTenantId);
		}

		if (command == QStringLiteral("invite")){
			sdlauth::CCreateTenantInvitationInput input;
			input.userId = QByteArrayLiteral("guest");
			input.tenantId = QByteArrayLiteral("alpha");
			return Execute<sdlauth::CCreateTenantInvitationGqlRequest>(&CTestMemberControllerComp::OnCreateTenantInvitation, input, userId, contextTenantId);
		}

		if (command == QStringLiteral("revoke")){
			sdlauth::CRevokeTenantInvitationInput input;
			input.invitationId = s_invitationId;
			return Execute<sdlauth::CRevokeTenantInvitationGqlRequest>(&CTestMemberControllerComp::OnRevokeTenantInvitation, input, userId, contextTenantId);
		}

		if (command == QStringLiteral("resend")){
			sdlauth::CResendTenantInvitationInput input;
			input.invitationId = s_invitationId;
			return Execute<sdlauth::CResendTenantInvitationGqlRequest>(&CTestMemberControllerComp::OnResendTenantInvitation, input, userId, contextTenantId);
		}

		if (command == QStringLiteral("remove")){
			sdlauth::CRemoveMembershipInput input;
			input.membershipId = memberId;
			return Execute<sdlauth::CRemoveMembershipGqlRequest>(&CTestMemberControllerComp::OnRemoveMembership, input, userId, contextTenantId);
		}

		sdlauth::CUpdateMembershipPermissionsInput input;
		input.membershipId = memberId;
		input.permissions.Emplace().FromList(permissions);
		return Execute<sdlauth::CUpdateMembershipPermissionsGqlRequest>(&CTestMemberControllerComp::OnUpdateMembershipPermissions, input, userId, contextTenantId);
	}

	int GetChangeCount()
	{
		return members->m_changeCount + invitations->m_changeCount;
	}

	icomp::TSimSharedComponentPtr<CTestOrganizationsComp> tenants;
	icomp::TSimSharedComponentPtr<CTestMembersComp> members;
	icomp::TSimSharedComponentPtr<CTestInvitationsComp> invitations;
	icomp::TSimSharedComponentPtr<CTestMemberControllerComp> controller;

private:
	template <typename Request, typename Handler, typename Input>
	QString Execute(Handler handler, const Input& input, const QByteArray& userId, const QByteArray& contextTenantId)
	{
		imtgql::CGqlParamObject inputObject;
		if (!input.WriteToGraphQlObject(inputObject)){
			return QStringLiteral("<invalid input>");
		}

		imtgql::CGqlRequest request;
		request.SetCommandId(Request::GetCommandId());
		request.AddParam("input", inputObject);

		m_users[userId].SetId(userId);
		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetProductId("Puma");
		contextPtr->SetUserInfo(&m_users[userId]);
		contextPtr->SetUserId(userId);
		contextPtr->SetTenantId(contextTenantId);
		request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));

		QString errorMessage;
		const auto payload = (controller.operator->()->*handler)(Request(request, false), request, errorMessage);

		return payload.errorMessage ? QString(*payload.errorMessage) : errorMessage;
	}

	QMap<QByteArray, imtauth::CUserInfo> m_users;
};


const QStringList s_commands = {
	QStringLiteral("add"),
	QStringLiteral("invite"),
	QStringLiteral("revoke"),
	QStringLiteral("resend"),
	QStringLiteral("remove"),
	QStringLiteral("rights")};


} // namespace


void CTenantMemberCommandsTest::testCommands_data()
{
	QTest::addColumn<QByteArray>("userId");
	QTest::addColumn<QStringList>("allowed");

	const QStringList inviting = {QStringLiteral("add"), QStringLiteral("invite"), QStringLiteral("revoke"), QStringLiteral("resend")};

	QTest::newRow("owner") << QByteArray("olga") << s_commands;
	QTest::newRow("creator") << QByteArray("kira") << s_commands;
	QTest::newRow("invites") << QByteArray("inviter") << inviting;
	QTest::newRow("excludes") << QByteArray("excluder") << QStringList({QStringLiteral("remove")});
	QTest::newRow("changes roles") << QByteArray("roles") << QStringList();
	QTest::newRow("changes permissions") << QByteArray("rights") << QStringList({QStringLiteral("rights")});
	QTest::newRow("member without permissions") << QByteArray("plain") << QStringList();
	QTest::newRow("stranger") << QByteArray("stranger") << QStringList();
}


void CTenantMemberCommandsTest::testCommands()
{
	QFETCH(QByteArray, userId);
	QFETCH(QStringList, allowed);

	for (const QString& command : s_commands){
		CFixture fixture;
		const QString error = fixture.Run(command, userId);

		QVERIFY2(error.isEmpty() == allowed.contains(command), qPrintable(command + QStringLiteral(": ") + error));
		QCOMPARE(fixture.GetChangeCount(), allowed.contains(command) ? 1 : 0);
	}
}


void CTenantMemberCommandsTest::testCommands_OfAnotherContextAreDenied()
{
	for (const QString& command : s_commands){
		CFixture fixture;

		QCOMPARE(fixture.Run(command, "olga", "beta"), QStringLiteral("Access denied"));
		QCOMPARE(fixture.GetChangeCount(), 0);
		QCOMPARE(fixture.Run(command, "olga", "alpha"), QString());
	}
}


void CTenantMemberCommandsTest::testRemove_OneselfNeedsNoPermission()
{
	CFixture fixture;

	QCOMPARE(fixture.Run(QStringLiteral("remove"), "plain", QByteArray(), "plain"), QString());
	QCOMPARE(fixture.GetChangeCount(), 1);
}


void CTenantMemberCommandsTest::testRemove_TheOwnerStays()
{
	CFixture fixture;

	QVERIFY(!fixture.Run(QStringLiteral("remove"), "olga", QByteArray(), "olga").isEmpty());
	QVERIFY(!fixture.Run(QStringLiteral("remove"), "excluder", QByteArray(), "olga").isEmpty());
	QCOMPARE(fixture.GetChangeCount(), 0);
}


void CTenantMemberCommandsTest::testPermissions_OnlyTheOnesHeldAreGiven()
{
	CFixture fixture;
	fixture.members->m_members["target"] = {imtauthgql::s_viewContractsPermission};

	// A permission the member already holds stays, a new one must be held by the one who gives it
	QCOMPARE(fixture.Run(QStringLiteral("rights"), "rights", QByteArray(), "target", {imtauthgql::s_viewContractsPermission, imtauthgql::s_changeOrganizationPermissionsPermission}), QString());
	QVERIFY(!fixture.Run(QStringLiteral("rights"), "rights", QByteArray(), "target", {imtauthgql::s_editContractsPermission}).isEmpty());
	QCOMPARE(fixture.Run(QStringLiteral("rights"), "olga", QByteArray(), "target", {imtauthgql::s_editContractsPermission}), QString());
	QCOMPARE(fixture.GetChangeCount(), 2);
}


I_ADD_TEST(CTenantMemberCommandsTest);
