// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "COrganizationLookupTest.h"


// STL includes
#include <atomic>
#include <functional>
#include <thread>
#include <utility>

// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QScopedPointer>
#include <QtCore/QThread>
#include <QtCore/QUuid>

// ACF includes
#include <icomp/TMakeComponentWrap.h>
#include <icomp/TModelCompWrap.h>
#include <icomp/TSimComponentWrap.h>
#include <icomp/TSimComponentsFactory.h>
#include <imod/CModelBase.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CUserGroupInfo.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/AuditLog.h>
#include <imtauth/IAuditLog.h>
#include <imtauth/IContractGroupMembers.h>
#include <imtauth/IContractJournal.h>
#include <imtauth/imtauth.h>
#include <imtauth/CDocumentShareInfo.h>
#include <imtauth/CContractManagerComp.h>
#include <imtauth/CContractDelegatedAccessComp.h>
#include <imtauth/ContractState.h>
#include <imtauth/IContractAudience.h>
#include <imtauth/IUserTenantConnections.h>
#include <imtauth/CContractInfoComp.h>
#include <imtauth/CContractEventInfoComp.h>
#include <imtauth/CContractPartyPrivateInfoComp.h>
#include <imtauth/CContractMemberAcceptance.h>
#include <imtauth/CContractMemberAcceptanceComp.h>
#include <imtauth/CContractTypeCatalogComp.h>
#include <imtauth/CContractTypeInfoComp.h>
#include <imtauth/CPartyRoleInfo.h>
#include <imtauth/CPartyRoleTemplateSyncComp.h>
#include <imtauth/CRole.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauth/CPartyRoleCatalogComp.h>
#include <imtauth/CPartyRoleInfoComp.h>
#include <imtauth/IPartyRoleCatalog.h>
#include <imtauth/CProductPermissionSnapshot.h>
#include <imtauth/CDocumentShareInfoComp.h>
#include <imtauth/CDocumentShareManagerComp.h>
#include <imtauth/CTenantFilterParam.h>
#include <imtauth/CPersonalAccessToken.h>
#include <imtauth/CPersonalAccessTokenManagerComp.h>
#include <imtauth/CTenantInfo.h>
#include <imtauth/CTenantInfoComp.h>
#include <imtauth/CTenantInvitation.h>
#include <imtauth/CTenantInvitationComp.h>
#include <imtauth/CTenantInvitationManagerComp.h>
#include <imtauth/CTenantManagerComp.h>
#include <imtauth/CTenantMembership.h>
#include <imtauth/CTenantMembershipComp.h>
#include <imtauth/CTenantMembershipManagerComp.h>
#include <imtauth/TenantEvents.h>
#include <imtauth/CUserVerification.h>
#include <imtauth/CUserVerificationControllerComp.h>
#include <imtauthgql/CContractNotificationPublisherComp.h>
#include <imtauthgql/CContractProposalControllerComp.h>
#include <imtauthgql/CProfileControllerComp.h>
#include <imtauthgql/CTenantManagerControllerComp.h>
#include <imtauthgql/TenantAccess.h>
#include <imtauth/ITenantConnectionRequestManager.h>
#include <imtauth/IUserContractProposals.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ContractProposals.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Profile.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Tenants.h>
#include <imtauthgql/TenantNotifications.h>
#include <imtauthgql/ContractNotificationPlan.h>
#include <imtnotify/INotificationSender.h>
#include <imtdoc/imtdoc.h>

// Test includes
#include "CTestCollectionComp.h"


namespace
{


QByteArray NewId()
{
	return QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
}


QByteArrayList Sorted(QByteArrayList ids)
{
	std::sort(ids.begin(), ids.end());

	return ids;
}


class CMembershipFixture
{
public:
	CMembershipFixture()
	{
		collection->SetUuidFieldIds({"UserId", "TenantId"});
		collection->InitComponent();

		manager->SetRef("MembershipCollection", collection);
		manager->SetFactory("MembershipFactory", &membershipFactory);
		manager->InitComponent();
	}

	QByteArray Add(const QByteArray& userId, const QByteArray& tenantId, bool isActive = true)
	{
		const QByteArray membershipId = NewId();

		imtauth::CIdentifiableTenantMembership membership;
		membership.SetMembershipId(membershipId);
		membership.SetUserId(userId);
		membership.SetTenantId(tenantId);
		membership.SetActive(isActive);

		return collection->AddObject("TenantMembership", membership, membershipId);
	}

	CTestCollectionComp& Collection()
	{
		return collection.GetImpl();
	}

	imtauth::ITenantMembershipManager& Manager()
	{
		return manager.GetImpl();
	}

	icomp::TSimSharedComponentPtr<CTestCollectionComp> collection;
	icomp::TSimComponentsFactory<imtauth::CTenantMembershipComp> membershipFactory;
	icomp::TSimSharedComponentPtr<imtauth::CTenantMembershipManagerComp> manager;
};


class CTenantFixture
{
public:
	CTenantFixture()
	{
		collection->InitComponent();

		manager->SetRef("TenantCollection", collection);
		manager->SetFactory("TenantFactory", &tenantFactory);
		manager->InitComponent();
	}

	QByteArray Add(const QByteArray& ownerId, const QByteArray& creatorId, const QByteArray& parentTenantId = QByteArray())
	{
		const QByteArray tenantId = NewId();

		imtauth::CIdentifiableTenantInfo tenant;
		tenant.SetTenantId(tenantId);
		tenant.SetTenantName(QStringLiteral("Organization %1").arg(QString::fromUtf8(tenantId.left(8))));
		tenant.SetOwnerId(ownerId);
		tenant.SetCreatorId(creatorId);
		tenant.SetParentTenantId(parentTenantId);
		tenant.SetActive(true);

		return collection->AddObject("Tenant", tenant, tenantId);
	}

	void Rename(const QByteArray& tenantId, const QString& name)
	{
		imtbase::IObjectCollection::DataPtr dataPtr;
		QVERIFY(collection->GetObjectData(tenantId, dataPtr));

		imtauth::CIdentifiableTenantInfo tenant;
		QVERIFY(tenant.CopyFrom(*dataPtr));
		tenant.SetTenantName(name);
		QVERIFY(collection->SetObjectData(tenantId, tenant));
	}

	CTestCollectionComp& Collection()
	{
		return collection.GetImpl();
	}

	imtauth::ITenantManager& Manager()
	{
		return manager.GetImpl();
	}

	icomp::TSimSharedComponentPtr<CTestCollectionComp> collection;
	icomp::TSimComponentsFactory<imtauth::CTenantInfoComp> tenantFactory;
	icomp::TSimSharedComponentPtr<imtauth::CTenantManagerComp> manager;
};


class CInvitationFixture
{
public:
	CInvitationFixture()
	{
		collection->SetUuidFieldIds({"UserId", "TenantId"});
		// UqTenantInvitationsPending
		collection->SetUniqueKeyGetter([](const istd::IChangeable& object){
			const imtauth::ITenantInvitation* invitationPtr = dynamic_cast<const imtauth::ITenantInvitation*>(&object);

			return invitationPtr != nullptr && invitationPtr->GetStatus() == imtauth::ITenantInvitation::TIS_PENDING
						? QString::fromUtf8(invitationPtr->GetTenantId() + '|' + invitationPtr->GetUserId())
						: QString();
		});
		collection->InitComponent();

		manager->SetRef("InvitationCollection", collection);
		manager->SetFactory("InvitationFactory", &invitationFactory);
		manager->SetRef("MembershipManager", memberships.manager);
		manager->InitComponent();
	}

	QByteArray Add(
				const QByteArray& tenantId,
				const QByteArray& invitedByUserId,
				imtauth::ITenantInvitation::TenantInvitationStatus status = imtauth::ITenantInvitation::TIS_PENDING,
				int expiresInDays = 7)
	{
		const QByteArray invitationId = NewId();
		const QDateTime now = QDateTime::currentDateTimeUtc();

		imtauth::CIdentifiableTenantInvitation invitation;
		invitation.SetInvitationId(invitationId);
		invitation.SetUserId(NewId());
		invitation.SetTenantId(tenantId);
		invitation.SetInvitedByUserId(invitedByUserId);
		invitation.SetStatus(status);
		invitation.SetCreatedAt(now.toString(Qt::ISODateWithMs));
		invitation.SetExpiresAt(now.addDays(expiresInDays).toString(Qt::ISODateWithMs));

		return collection->AddObject("TenantInvitation", invitation, invitationId);
	}

	imtauth::ITenantInvitationUniquePtr Get(const QByteArray& invitationId)
	{
		return manager->GetInvitation(invitationId);
	}

	CTestCollectionComp& Collection()
	{
		return collection.GetImpl();
	}

	imtauth::ITenantInvitationManager& Manager()
	{
		return manager.GetImpl();
	}

	CMembershipFixture memberships;
	icomp::TSimSharedComponentPtr<CTestCollectionComp> collection;
	icomp::TSimComponentsFactory<imtauth::CTenantInvitationComp> invitationFactory;
	icomp::TSimSharedComponentPtr<imtauth::CTenantInvitationManagerComp> manager;
};


class CShareFixture
{
public:
	/**
		\param cacheTimeout	RelationshipCacheTimeout of the manager, in seconds.
	*/
	explicit CShareFixture(int cacheTimeout = 10)
	{
		collection->InitComponent();
		relationships->InitComponent();

		manager->SetRef("ShareCollection", collection);
		manager->SetFactory("ShareFactory", &shareFactory);
		manager->SetRef("RelationshipProvider", relationships);
		manager->SetBoolAttr("AutoAccept", true);
		manager->SetIntAttr("RelationshipCacheTimeout", cacheTimeout);
		manager->SetIdAttr("ProductId", CTestRelationshipProviderComp::s_productId);
		manager->InitComponent();
	}

	/**
		Store a share as it is. Without a contract it is a share made before the shares were bound to the contracts.
	*/
	QByteArray Add(
				const QByteArray& ownerTenantId,
				const QByteArray& targetTenantId,
				const QDateTime& createdAt = QDateTime(),
				const QByteArray& entityId = QByteArray(),
				const QByteArray& contractId = QByteArray(),
				imtauth::IDocumentShareInfo::AccessLevel accessLevel = imtauth::IDocumentShareInfo::DAL_VIEW)
	{
		const QByteArray shareId = NewId();

		imtauth::CIdentifiableDocumentShareInfo share;
		share.SetShareId(shareId);
		share.SetCollectionId("Customers");
		share.SetEntityId(entityId.isEmpty() ? NewId() : entityId);
		share.SetCreatedAt(createdAt);
		share.SetOwnerTenantId(ownerTenantId);
		share.SetTargetTenantId(targetTenantId);
		share.SetContractId(contractId);
		share.SetAccessLevel(accessLevel);
		share.SetStatus(imtauth::IDocumentShareInfo::DSS_ACTIVE);

		return collection->AddObject("DocumentShare", share, shareId);
	}

	imtauth::IDocumentShareInfoUniquePtr Stored(const QByteArray& shareId)
	{
		return manager.GetImpl().GetShare(shareId);
	}

	QByteArrayList StoredShareIds()
	{
		return Sorted(collection->GetElementIds());
	}

	CTestCollectionComp& Collection()
	{
		return collection.GetImpl();
	}

	CTestRelationshipProviderComp& Relationships()
	{
		return relationships.GetImpl();
	}

	imtauth::IDocumentShareManager& Manager()
	{
		return manager.GetImpl();
	}

	icomp::TSimSharedComponentPtr<CTestCollectionComp> collection;
	icomp::TSimSharedComponentPtr<CTestRelationshipProviderComp> relationships;
	icomp::TSimComponentsFactory<imtauth::CDocumentShareInfoComp> shareFactory;
	icomp::TSimSharedComponentPtr<imtauth::CDocumentShareManagerComp> manager;
};


imtauth::CIdentifiableDocumentShareInfo ShareOf(
			const QByteArray& entityId,
			const QByteArray& ownerTenantId,
			const QByteArray& targetTenantId,
			const QByteArray& contractId = QByteArray())
{
	imtauth::CIdentifiableDocumentShareInfo share;
	share.SetCollectionId("Customers");
	share.SetEntityId(entityId);
	share.SetOwnerTenantId(ownerTenantId);
	share.SetTargetTenantId(targetTenantId);
	share.SetContractId(contractId);
	share.SetAccessLevel(imtauth::IDocumentShareInfo::DAL_VIEW);

	return share;
}


QByteArray WrongCode(const QByteArray& code)
{
	return code == "000000" ? QByteArray("111111") : QByteArray("000000");
}


typedef icomp::TMakeComponentWrap<imtauth::CPersonalAccessToken, imtauth::IPersonalAccessToken, istd::IChangeable> CPersonalAccessTokenComp;


class CTokenFixture
{
public:
	CTokenFixture()
	{
		collection->SetUuidFieldIds({"UserId"});
		collection->InitComponent();

		manager->SetRef("TokenCollection", collection);
		manager->SetFactory("TokenFactory", &tokenFactory);
		// A private in-memory collection: the manager serializes the updates itself
		manager->SetBoolAttr("InMemoryUpdates", true);
		manager->InitComponent();
	}

	imtauth::IPersonalAccessTokenManager::TokenCreationResult Create(const QByteArray& userId)
	{
		return manager->CreateToken(userId, "Product", "Token", QString(), {"read"}, QDateTime());
	}

	CTestCollectionComp& Collection()
	{
		return collection.GetImpl();
	}

	imtauth::IPersonalAccessTokenManager& Manager()
	{
		return manager.GetImpl();
	}

	icomp::TSimSharedComponentPtr<CTestCollectionComp> collection;
	icomp::TSimComponentsFactory<CPersonalAccessTokenComp> tokenFactory;
	icomp::TSimSharedComponentPtr<imtauth::CPersonalAccessTokenManagerComp> manager;
};


class CVerificationFixture
{
public:
	CVerificationFixture()
	{
		collection->InitComponent();

		controller->SetRef("UserVerificationCollection", collection);
		controller->SetIntAttr("CodeValidityPeriod", 180);
		controller->InitComponent();
	}

	QByteArray Generate(const QByteArray& userId)
	{
		imtauth::CUserVerification verification;
		if (!controller->GenerateVerificationData(userId, &verification)){
			return QByteArray();
		}

		return verification.GetVerificationCode();
	}

	imtauth::IUserVerificationController& Controller()
	{
		return controller.GetImpl();
	}

	CTestCollectionComp& Collection()
	{
		return collection.GetImpl();
	}

	icomp::TSimSharedComponentPtr<CTestCollectionComp> collection;
	icomp::TSimSharedComponentPtr<imtauth::CUserVerificationControllerComp> controller;
};


} // anonymous namespace


// Memberships

void COrganizationLookupTest::testFindMembership_LoadsOnlyTheCandidate()
{
	CMembershipFixture fixture;

	const QByteArray userId = NewId();
	QByteArrayList tenantIds;
	for (int i = 0; i < 40; ++i){
		const QByteArray tenantId = NewId();
		tenantIds.append(tenantId);
		fixture.Add(NewId(), tenantId);
		fixture.Add(NewId(), tenantId);
	}
	const QByteArray membershipId = fixture.Add(userId, tenantIds[17]);

	fixture.Collection().ResetLoadCount();
	imtauth::ITenantMembershipUniquePtr membershipPtr = fixture.Manager().FindMembership(userId, tenantIds[17]);

	QVERIFY(membershipPtr.IsValid());
	QCOMPARE(membershipPtr->GetMembershipId(), membershipId);
	QCOMPARE(fixture.Collection().GetLoadCount(), 1);
	QVERIFY(fixture.Collection().GetUnknownFieldIds().isEmpty());

	fixture.Collection().ResetLoadCount();
	QVERIFY(!fixture.Manager().FindMembership(userId, tenantIds[3]).IsValid());
	QCOMPARE(fixture.Collection().GetLoadCount(), 0);
}


void COrganizationLookupTest::testFindMembership_CollectionWithoutFilters_FindsTheRightOne()
{
	CMembershipFixture fixture;
	fixture.Collection().SetFilterSupported(false);

	const QByteArray userId = NewId();
	const QByteArray otherUserId = NewId();
	const QByteArray tenantId = NewId();
	const QByteArray otherTenantId = NewId();
	fixture.Add(otherUserId, tenantId);
	fixture.Add(userId, otherTenantId);
	const QByteArray membershipId = fixture.Add(userId, tenantId);

	imtauth::ITenantMembershipUniquePtr membershipPtr = fixture.Manager().FindMembership(userId, tenantId);
	QVERIFY(membershipPtr.IsValid());
	QCOMPARE(membershipPtr->GetMembershipId(), membershipId);

	QVERIFY(!fixture.Manager().FindMembership(otherUserId, otherTenantId).IsValid());
}


void COrganizationLookupTest::testFindMembership_NonUuidIds_MatchNothing()
{
	CMembershipFixture fixture;

	const QByteArray tenantId = NewId();
	fixture.Add(NewId(), tenantId);
	fixture.Add("not-a-user", tenantId);

	fixture.Collection().ResetLoadCount();
	QVERIFY(!fixture.Manager().FindMembership("not-a-user", tenantId).IsValid());
	QVERIFY(fixture.Manager().GetMembershipsByUser("not-a-user").isEmpty());
	QVERIFY(fixture.Manager().GetMembershipsByTenant("not-a-tenant").isEmpty());
	QCOMPARE(fixture.Collection().GetLoadCount(), 0);
	QCOMPARE(fixture.Collection().GetUnfilteredSelectionCount(), 0);
}


void COrganizationLookupTest::testGetMembershipsByUser_ReturnsOnlyTheUsers()
{
	CMembershipFixture fixture;

	const QByteArray userId = NewId();
	QByteArrayList expectedIds;
	for (int i = 0; i < 30; ++i){
		const QByteArray tenantId = NewId();
		fixture.Add(NewId(), tenantId);
		if (i % 10 == 0){
			expectedIds.append(fixture.Add(userId, tenantId));
		}
	}

	fixture.Collection().ResetLoadCount();
	QCOMPARE(Sorted(fixture.Manager().GetMembershipsByUser(userId)), Sorted(expectedIds));
	QCOMPARE(fixture.Collection().GetLoadCount(), expectedIds.size());
}


void COrganizationLookupTest::testGetMembershipsByUser_WrongCandidateTypeIsReadFailure()
{
	CMembershipFixture fixture;

	const QByteArray userId = NewId();
	const QByteArray malformedId = fixture.Add(userId, NewId());
	const QByteArray validId = fixture.Add(userId, NewId());
	fixture.Add(NewId(), NewId());

	// The row still matches the filter, but the object provider returns a different type.
	fixture.Collection().SetWrongTypeIds({malformedId});
	bool isRead = true;
	const QByteArrayList selected = fixture.Manager().GetMembershipsByUser(userId, &isRead);
	QVERIFY(!isRead);
	QCOMPARE(selected, QByteArrayList{validId});
}


void COrganizationLookupTest::testGetMembershipsByTenant_ReturnsOnlyTheTenants()
{
	CMembershipFixture fixture;

	const QByteArray tenantId = NewId();
	QByteArrayList expectedIds;
	for (int i = 0; i < 30; ++i){
		fixture.Add(NewId(), NewId());
		if (i % 7 == 0){
			expectedIds.append(fixture.Add(NewId(), tenantId));
		}
	}

	fixture.Collection().ResetLoadCount();
	QCOMPARE(Sorted(fixture.Manager().GetMembershipsByTenant(tenantId)), Sorted(expectedIds));
	QCOMPARE(fixture.Collection().GetLoadCount(), expectedIds.size());
}


void COrganizationLookupTest::testContractGroups_ReadSharedAncestorsOnce()
{
	icomp::TSimSharedComponentPtr<CTestCollectionComp> users;
	icomp::TSimSharedComponentPtr<CTestCollectionComp> groups;
	users->InitComponent();
	groups->InitComponent();

	const QByteArray leafId = NewId();
	const QByteArray middleId = NewId();
	const QByteArray rootId = NewId();
	const QByteArray firstUserId = NewId();
	const QByteArray secondUserId = NewId();

	imtauth::CIdentifiableUserGroupInfo leaf, middle, root;
	QVERIFY(leaf.AddParentGroup(middleId));
	QVERIFY(middle.AddParentGroup(rootId));
	QVERIFY(root.AddParentGroup(leafId)); // A stored cycle must not repeat reads or hang.
	QCOMPARE(groups->AddObject("UserGroup", leaf, leafId), leafId);
	QCOMPARE(groups->AddObject("UserGroup", middle, middleId), middleId);
	QCOMPARE(groups->AddObject("UserGroup", root, rootId), rootId);

	imtauth::CIdentifiableUserInfo user;
	user.AddToGroup(leafId);
	QCOMPARE(users->AddObject("User", user, firstUserId), firstUserId);
	QCOMPARE(users->AddObject("User", user, secondUserId), secondUserId);

	groups->ResetLoadCount();
	const QSet<QByteArray> expected{leafId, middleId, rootId};
	QHash<QByteArray, imtauth::IUserGroupInfo::GroupIds> parents;
	QSet<QByteArray> inherited;
	QVERIFY(imtauth::ReadUserGroupIds(users.GetImpl(), groups.GetImpl(), firstUserId, inherited, &parents));
	QCOMPARE(inherited, expected);
	QCOMPARE(groups->GetLoadCount(), 3);

	inherited.clear();
	QVERIFY(imtauth::ReadUserGroupIds(users.GetImpl(), groups.GetImpl(), secondUserId, inherited, &parents));
	QCOMPARE(inherited, expected);
	QCOMPARE(groups->GetLoadCount(), 3);

	// A later operation does not use a previous snapshot, and a failed read is not cached.
	parents.clear();
	inherited.clear();
	groups->SetLoadFailingIds({middleId});
	QVERIFY(!imtauth::ReadUserGroupIds(users.GetImpl(), groups.GetImpl(), firstUserId, inherited, &parents));
	const QSet<QByteArray> partial{leafId, middleId};
	QCOMPARE(inherited, partial);
	QVERIFY(!parents.contains(middleId));

	groups->SetLoadFailingIds({});
	inherited.clear();
	QVERIFY(imtauth::ReadUserGroupIds(users.GetImpl(), groups.GetImpl(), secondUserId, inherited, &parents));
	QCOMPARE(inherited, expected);
}


void COrganizationLookupTest::testIsMember_InactiveMembershipIsNoMember()
{
	CMembershipFixture fixture;

	const QByteArray activeUserId = NewId();
	const QByteArray inactiveUserId = NewId();
	const QByteArray tenantId = NewId();
	fixture.Add(activeUserId, tenantId);
	fixture.Add(inactiveUserId, tenantId, false);

	QVERIFY(fixture.Manager().IsMember(activeUserId, tenantId));
	QVERIFY(!fixture.Manager().IsMember(inactiveUserId, tenantId));
	QVERIFY(!fixture.Manager().IsMember(NewId(), tenantId));
}


// Organizations

void COrganizationLookupTest::testOwnedOrCreated_ReturnsOwnedAndCreatedOnly()
{
	CTenantFixture fixture;

	const QByteArray userId = NewId();
	const QByteArray otherUserId = NewId();
	QByteArrayList expectedIds;
	expectedIds.append(fixture.Add(userId, userId));
	expectedIds.append(fixture.Add(otherUserId, userId));
	expectedIds.append(fixture.Add(userId, otherUserId));
	for (int i = 0; i < 25; ++i){
		fixture.Add(otherUserId, otherUserId);
	}

	fixture.Collection().ResetLoadCount();
	QCOMPARE(Sorted(fixture.Manager().GetOwnedOrCreatedTenantIds(userId)), Sorted(expectedIds));
	QCOMPARE(fixture.Collection().GetLoadCount(), expectedIds.size());
	QVERIFY(fixture.Collection().GetUnknownFieldIds().isEmpty());
}


void COrganizationLookupTest::testOwnedOrCreated_CollectionWithoutFilters_ReturnsOwnedAndCreatedOnly()
{
	CTenantFixture fixture;
	fixture.Collection().SetFilterSupported(false);

	const QByteArray userId = NewId();
	const QByteArray otherUserId = NewId();
	QByteArrayList expectedIds;
	expectedIds.append(fixture.Add(otherUserId, userId));
	expectedIds.append(fixture.Add(userId, otherUserId));
	fixture.Add(otherUserId, otherUserId);

	QCOMPARE(Sorted(fixture.Manager().GetOwnedOrCreatedTenantIds(userId)), Sorted(expectedIds));
}


void COrganizationLookupTest::testOwnedOrCreated_InvalidUserId_ReturnsNothing()
{
	CTenantFixture fixture;
	fixture.Add(QByteArray(), QByteArray());

	QVERIFY(fixture.Manager().GetOwnedOrCreatedTenantIds(QByteArray()).isEmpty());
	QVERIFY(fixture.Manager().GetOwnedOrCreatedTenantIds("not-a-user").isEmpty());
}


void COrganizationLookupTest::testChildTenantIds_ReturnsDirectChildrenOnly()
{
	CTenantFixture fixture;

	const QByteArray userId = NewId();
	const QByteArray parentId = fixture.Add(userId, userId);
	const QByteArray firstChildId = fixture.Add(userId, userId, parentId);
	const QByteArray secondChildId = fixture.Add(userId, userId, parentId);
	const QByteArray grandchildId = fixture.Add(userId, userId, firstChildId);
	const QByteArray otherRootId = fixture.Add(userId, userId);

	QCOMPARE(Sorted(fixture.Manager().GetChildTenantIds(parentId)), Sorted({firstChildId, secondChildId}));
	QCOMPARE(fixture.Manager().GetChildTenantIds(firstChildId), QByteArrayList({grandchildId}));
	QVERIFY(fixture.Manager().GetChildTenantIds(otherRootId).isEmpty());
	QVERIFY(fixture.Manager().GetChildTenantIds(QByteArray()).isEmpty());

	fixture.Collection().SetFilterSupported(false);
	QCOMPARE(Sorted(fixture.Manager().GetChildTenantIds(parentId)), Sorted({firstChildId, secondChildId}));
}


void COrganizationLookupTest::testFindTenantIdsByName_IgnoresCaseAndSpacesNotParts()
{
	CTenantFixture fixture;

	const QByteArray userId = NewId();
	const QByteArray acmeId = fixture.Add(userId, userId);
	fixture.Rename(acmeId, "  Acme Corp ");
	const QByteArray otherId = fixture.Add(userId, userId);
	fixture.Rename(otherId, "Acme Corporation");
	for (int i = 0; i < 20; ++i){
		fixture.Add(userId, userId);
	}

	fixture.Collection().ResetLoadCount();
	QCOMPARE(fixture.Manager().FindTenantIdsByName("acme corp"), QByteArrayList({acmeId}));
	QCOMPARE(fixture.Collection().GetLoadCount(), 2);
	QCOMPARE(fixture.Collection().GetUnfilteredSelectionCount(), 0);

	QCOMPARE(fixture.Manager().FindTenantIdsByName(" ACME CORPORATION "), QByteArrayList({otherId}));
	QVERIFY(fixture.Manager().FindTenantIdsByName("Acme").isEmpty());
	QVERIFY(fixture.Manager().FindTenantIdsByName("  ").isEmpty());

	fixture.Collection().SetFilterSupported(false);
	QCOMPARE(fixture.Manager().FindTenantIdsByName("ACME corp"), QByteArrayList({acmeId}));
}


// Invitations

void COrganizationLookupTest::testRevokeInvitationsSentBy_RevokesOnlyPendingInvitationsOfTheInviter()
{
	CInvitationFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray otherTenantId = NewId();
	const QByteArray inviterId = NewId();
	const QByteArray otherInviterId = NewId();
	const QByteArray adminId = NewId();

	const QByteArray firstPendingId = fixture.Add(tenantId, inviterId);
	const QByteArray secondPendingId = fixture.Add(tenantId, inviterId);
	const QByteArray otherInviterPendingId = fixture.Add(tenantId, otherInviterId);
	const QByteArray otherTenantPendingId = fixture.Add(otherTenantId, inviterId);
	const QByteArray acceptedId = fixture.Add(tenantId, inviterId, imtauth::ITenantInvitation::TIS_ACCEPTED);
	const QByteArray expiredId = fixture.Add(tenantId, inviterId, imtauth::ITenantInvitation::TIS_PENDING, -1);

	QByteArrayList revokedUserIds;
	QVERIFY(fixture.Manager().RevokeInvitationsSentBy(tenantId, inviterId, adminId, &revokedUserIds));

	// The invited users of exactly the revoked invitations are returned, for the audit log
	QByteArrayList expectedUserIds{fixture.Get(firstPendingId)->GetUserId(), fixture.Get(secondPendingId)->GetUserId()};
	std::sort(revokedUserIds.begin(), revokedUserIds.end());
	std::sort(expectedUserIds.begin(), expectedUserIds.end());
	QCOMPARE(revokedUserIds, expectedUserIds);

	for (const QByteArray& invitationId : {firstPendingId, secondPendingId}){
		imtauth::ITenantInvitationUniquePtr invitationPtr = fixture.Get(invitationId);
		QVERIFY(invitationPtr.IsValid());
		QCOMPARE(invitationPtr->GetStatus(), imtauth::ITenantInvitation::TIS_REVOKED);
		QCOMPARE(invitationPtr->GetRevokedByUserId(), adminId);
	}

	QCOMPARE(fixture.Get(otherInviterPendingId)->GetStatus(), imtauth::ITenantInvitation::TIS_PENDING);
	QCOMPARE(fixture.Get(otherTenantPendingId)->GetStatus(), imtauth::ITenantInvitation::TIS_PENDING);
	QCOMPARE(fixture.Get(acceptedId)->GetStatus(), imtauth::ITenantInvitation::TIS_ACCEPTED);
	QCOMPARE(fixture.Manager().GetEffectiveStatus(*fixture.Get(expiredId)), imtauth::ITenantInvitation::TIS_EXPIRED);

	// Nothing is left to revoke, so nothing is returned
	revokedUserIds.clear();
	QVERIFY(fixture.Manager().RevokeInvitationsSentBy(tenantId, inviterId, adminId, &revokedUserIds));
	QVERIFY(revokedUserIds.isEmpty());
	QVERIFY(fixture.Manager().RevokeInvitationsSentBy(tenantId, QByteArray(), adminId));
	QCOMPARE(fixture.Get(otherInviterPendingId)->GetStatus(), imtauth::ITenantInvitation::TIS_PENDING);
}


void COrganizationLookupTest::testGetInvitationsByUser_LoadsOnlyTheUsers()
{
	CInvitationFixture fixture;

	for (int i = 0; i < 20; ++i){
		fixture.Add(NewId(), NewId());
	}
	const QByteArray invitationId = fixture.Add(NewId(), NewId());
	const QByteArray userId = fixture.Get(invitationId)->GetUserId();

	fixture.Collection().ResetLoadCount();
	QCOMPARE(fixture.Manager().GetInvitationsByUser(userId), QByteArrayList({invitationId}));
	QCOMPARE(fixture.Collection().GetLoadCount(), 1);
	QVERIFY(fixture.Collection().GetUnknownFieldIds().isEmpty());
}


// Document shares

void COrganizationLookupTest::testRemoveUnrelatedShares_BindsTheSharesMadeBeforeTheContracts()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	const QByteArray formerPartnerId = NewId();
	const QByteArray otherTenantId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);

	const QByteArray givenToPartnerId = fixture.Add(tenantId, partnerId);
	const QByteArray receivedFromPartnerId = fixture.Add(partnerId, tenantId);
	fixture.Add(tenantId, formerPartnerId);
	fixture.Add(formerPartnerId, tenantId);
	const QByteArray foreignShareId = fixture.Add(otherTenantId, formerPartnerId);

	// The shares with the partner get its contract; the ones of two organizations without a contract grant nothing and go
	QCOMPARE(fixture.Manager().RemoveUnrelatedShares(tenantId), 4);
	QCOMPARE(fixture.StoredShareIds(), Sorted({givenToPartnerId, receivedFromPartnerId, foreignShareId}));
	const QByteArray contractId = CTestRelationshipProviderComp::ContractOf(tenantId, partnerId);
	QCOMPARE(fixture.Stored(givenToPartnerId)->GetContractId(), contractId);
	QCOMPARE(fixture.Stored(receivedFromPartnerId)->GetContractId(), contractId);
	QVERIFY(fixture.Stored(foreignShareId)->GetContractId().isEmpty());
	QVERIFY(fixture.Collection().GetUnknownFieldIds().isEmpty());

	QCOMPARE(fixture.Manager().RemoveUnrelatedShares(tenantId), 0);
	QCOMPARE(fixture.Manager().RemoveUnrelatedShares(QByteArray()), 0);
}


void COrganizationLookupTest::testRemoveUnrelatedShares_UnreadableRelationshipsRemoveNothing()
{
	CShareFixture fixture;
	fixture.Relationships().SetReadable(false);

	const QByteArray tenantId = NewId();
	fixture.Add(tenantId, NewId());
	fixture.Add(NewId(), tenantId);
	const QByteArrayList storedIds = fixture.StoredShareIds();

	QCOMPARE(fixture.Manager().RemoveUnrelatedShares(tenantId), 0);
	QCOMPARE(fixture.StoredShareIds(), storedIds);
}


void COrganizationLookupTest::testRemoveUnrelatedShares_CollectionWithoutFilters_KeepsSharesOfOtherTenants()
{
	CShareFixture fixture;
	fixture.Collection().SetFilterSupported(false);

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);

	const QByteArray givenToPartnerId = fixture.Add(tenantId, partnerId);
	fixture.Add(tenantId, NewId());
	const QByteArray foreignShareId = fixture.Add(NewId(), NewId());

	QCOMPARE(fixture.Manager().RemoveUnrelatedShares(tenantId), 2);
	QCOMPARE(fixture.StoredShareIds(), Sorted({givenToPartnerId, foreignShareId}));
	QVERIFY(fixture.Stored(foreignShareId)->GetContractId().isEmpty());
}


void COrganizationLookupTest::testRemoveUnrelatedShares_KeepsTheSharesOfAContractThatEnded()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	const QByteArray endedContractId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);

	const QByteArray endedShareId = fixture.Add(partnerId, tenantId, QDateTime(), NewId(), endedContractId);
	const QByteArray currentShareId = fixture.Add(partnerId, tenantId, QDateTime(), NewId(), CTestRelationshipProviderComp::ContractOf(tenantId, partnerId));

	// A share of a contract that ended grants nothing but stays as the history of the contract
	QCOMPARE(fixture.Manager().RemoveUnrelatedShares(tenantId), 0);
	QCOMPARE(fixture.StoredShareIds(), Sorted({endedShareId, currentShareId}));
	QCOMPARE(fixture.Manager().GetEffectiveShareKeys(tenantId), QByteArrayList({imtauth::MakeShareKey(partnerId, CTestRelationshipProviderComp::ContractOf(tenantId, partnerId))}));
}


void COrganizationLookupTest::testGetEffectiveShareKeys_TellsEveryContractInForce()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	const QByteArray firstContractId = NewId();
	const QByteArray secondContractId = NewId();
	const QByteArray endedContractId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId, QDateTime(), true, firstContractId);
	fixture.Relationships().AddRelationship(partnerId, tenantId, QDateTime(), true, secondContractId);
	fixture.Relationships().AddRelationship(tenantId, partnerId, QDateTime(), false, endedContractId);

	QCOMPARE(Sorted(fixture.Manager().GetEffectiveShareKeys(tenantId)), Sorted({imtauth::MakeShareKey(partnerId, firstContractId), imtauth::MakeShareKey(partnerId, secondContractId)}));
	QCOMPARE(fixture.Manager().GetShareOwnerTenantIds(tenantId), QByteArrayList({partnerId}));
	QVERIFY(fixture.Manager().GetEffectiveShareKeys(QByteArray()).isEmpty());
}


void COrganizationLookupTest::testShareDocument_SharesUnderEachContract()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	const QByteArray firstContractId = NewId();
	const QByteArray secondContractId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId, QDateTime(), true, firstContractId);
	fixture.Relationships().AddRelationship(tenantId, partnerId, QDateTime(), true, secondContractId);

	const QByteArray entityId = NewId();
	imtauth::CIdentifiableDocumentShareInfo share = ShareOf(entityId, tenantId, partnerId, firstContractId);

	QString errorMessage;
	const QByteArray firstShareId = fixture.Manager().ShareDocument(share, &errorMessage);
	QVERIFY2(!firstShareId.isEmpty(), qPrintable(errorMessage));

	// The same document goes to the same organization under another contract as another share
	share.SetContractId(secondContractId);
	share.SetAccessLevel(imtauth::IDocumentShareInfo::DAL_EDIT);
	const QByteArray secondShareId = fixture.Manager().ShareDocument(share, &errorMessage);
	QVERIFY2(!secondShareId.isEmpty(), qPrintable(errorMessage));
	QVERIFY(secondShareId != firstShareId);
	QCOMPARE(fixture.StoredShareIds(), Sorted({firstShareId, secondShareId}));
	QCOMPARE(fixture.Stored(secondShareId)->GetContractId(), secondContractId);
	QCOMPARE(fixture.Stored(secondShareId)->GetAccessLevel(), imtauth::IDocumentShareInfo::DAL_EDIT);

	// Sharing again under a contract changes its share; a request without a contract takes the first one of the two
	share.SetContractId(QByteArray());
	share.SetAccessLevel(imtauth::IDocumentShareInfo::DAL_EDIT);
	QCOMPARE(fixture.Manager().ShareDocument(share, &errorMessage), firstShareId);
	QCOMPARE(fixture.Stored(firstShareId)->GetAccessLevel(), imtauth::IDocumentShareInfo::DAL_EDIT);
	QCOMPARE(fixture.StoredShareIds(), Sorted({firstShareId, secondShareId}));
}


// Personal access tokens

void COrganizationLookupTest::testValidateToken_LoadsOnlyTheToken()
{
	CTokenFixture fixture;

	for (int i = 0; i < 20; ++i){
		QVERIFY(fixture.Create(NewId()).success);
	}
	const QByteArray userId = NewId();
	const imtauth::IPersonalAccessTokenManager::TokenCreationResult created = fixture.Create(userId);
	QVERIFY(created.success);

	fixture.Collection().ResetLoadCount();
	QByteArray foundUserId;
	QByteArray foundTokenId;
	QByteArrayList scopes;
	QVERIFY(fixture.Manager().ValidateToken(created.rawToken, foundUserId, foundTokenId, scopes));
	QCOMPARE(foundUserId, userId);
	QCOMPARE(foundTokenId, created.tokenId);
	QCOMPARE(fixture.Collection().GetLoadCount(), 1);
	QCOMPARE(fixture.Collection().GetUnfilteredSelectionCount(), 0);

	fixture.Collection().ResetLoadCount();
	QVERIFY(!fixture.Manager().ValidateToken(created.rawToken + "x", foundUserId, foundTokenId, scopes));
	QCOMPARE(fixture.Collection().GetLoadCount(), 0);
	QVERIFY(fixture.Collection().GetUnknownFieldIds().isEmpty());
}


void COrganizationLookupTest::testGetTokenIds_LoadsOnlyTheUsers()
{
	CTokenFixture fixture;

	for (int i = 0; i < 20; ++i){
		QVERIFY(fixture.Create(NewId()).success);
	}
	const QByteArray userId = NewId();
	const QByteArray firstId = fixture.Create(userId).tokenId;
	const QByteArray secondId = fixture.Create(userId).tokenId;

	fixture.Collection().ResetLoadCount();
	QCOMPARE(Sorted(fixture.Manager().GetTokenIds(userId)), Sorted({firstId, secondId}));
	QCOMPARE(fixture.Collection().GetLoadCount(), 2);
	QCOMPARE(fixture.Collection().GetUnfilteredSelectionCount(), 0);

	QVERIFY(fixture.Manager().GetTokenIds("not-a-user").isEmpty());
}


// Verification codes

void COrganizationLookupTest::testVerifyUser_RightCodeAfterSomeWrongOnes()
{
	CVerificationFixture fixture;

	const QByteArray userId = NewId();
	const QByteArray code = fixture.Generate(userId);
	for (int i = 0; i < 4; ++i){
		QVERIFY(!fixture.Controller().VerifyUser(userId, WrongCode(code)));
	}
	QVERIFY(!fixture.Controller().VerifyUser(NewId(), code));
	QVERIFY(fixture.Controller().VerifyUser(userId, code));

	// A right code clears the failures
	for (int i = 0; i < 4; ++i){
		QVERIFY(!fixture.Controller().VerifyUser(userId, WrongCode(code)));
	}
	QVERIFY(fixture.Controller().VerifyUser(userId, code));
}


void COrganizationLookupTest::testVerifyUser_TooManyWrongCodesEndTheVerification()
{
	CVerificationFixture fixture;

	const QByteArray userId = NewId();
	const QByteArray otherUserId = NewId();
	const QByteArray code = fixture.Generate(userId);
	const QByteArray otherCode = fixture.Generate(otherUserId);
	for (int i = 0; i < 4; ++i){
		QVERIFY(!fixture.Controller().VerifyUser(userId, WrongCode(code)));
	}
	QVERIFY(!fixture.Controller().VerifyUser(userId, QByteArray()));

	QVERIFY(!fixture.Controller().VerifyUser(userId, code));
	QVERIFY(fixture.Controller().GetVerificationData(userId) == nullptr);
	QVERIFY(fixture.Controller().VerifyUser(otherUserId, otherCode));
}


void COrganizationLookupTest::testVerifyUser_NewCodeResetsTheAttempts()
{
	CVerificationFixture fixture;

	const QByteArray userId = NewId();
	const QByteArray code = fixture.Generate(userId);
	for (int i = 0; i < 4; ++i){
		QVERIFY(!fixture.Controller().VerifyUser(userId, WrongCode(code)));
	}

	const QByteArray newCode = fixture.Generate(userId);
	for (int i = 0; i < 4; ++i){
		QVERIFY(!fixture.Controller().VerifyUser(userId, WrongCode(newCode)));
	}
	QVERIFY(fixture.Controller().VerifyUser(userId, newCode));
}


void COrganizationLookupTest::testRemoveVerificationData_EndsTheVerification()
{
	CVerificationFixture fixture;

	const QByteArray userId = NewId();
	const QByteArray code = fixture.Generate(userId);
	QVERIFY(fixture.Controller().VerifyUser(userId, code));

	QVERIFY(fixture.Controller().RemoveVerificationData(userId));
	QVERIFY(!fixture.Controller().VerifyUser(userId, code));
	QVERIFY(fixture.Controller().GetVerificationData(userId) == nullptr);
}


void COrganizationLookupTest::testRemoveUnrelatedShares_KeepsTheSharesOfARelationshipOutsideItsValidity()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId, QDateTime::currentDateTimeUtc().addDays(-30), false);

	fixture.Add(tenantId, partnerId, QDateTime::currentDateTimeUtc().addDays(-10));
	fixture.Add(partnerId, tenantId, QDateTime::currentDateTimeUtc().addDays(-10));
	const QByteArrayList storedIds = fixture.StoredShareIds();

	// The contract exists but its link is not in force now: its shares get it, grant nothing and stay until it is in force again
	QCOMPARE(fixture.Manager().RemoveUnrelatedShares(tenantId), 2);
	QVERIFY(fixture.Manager().GetEffectiveShareKeys(tenantId).isEmpty());
	QVERIFY(fixture.Manager().GetShareOwnerTenantIds(tenantId).isEmpty());
	QCOMPARE(fixture.StoredShareIds(), storedIds);
	for (const QByteArray& shareId : storedIds){
		QCOMPARE(fixture.Stored(shareId)->GetContractId(), CTestRelationshipProviderComp::ContractOf(tenantId, partnerId));
	}
}


void COrganizationLookupTest::testShareDocument_RefusesAPartnerWithoutAContractInForce()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId, QDateTime(), false);

	imtauth::CIdentifiableDocumentShareInfo share;
	share.SetCollectionId("Customers");
	share.SetEntityId(NewId());
	share.SetOwnerTenantId(tenantId);
	share.SetTargetTenantId(partnerId);
	share.SetAccessLevel(imtauth::IDocumentShareInfo::DAL_VIEW);

	QString errorMessage;
	QVERIFY(fixture.Manager().ShareDocument(share, &errorMessage).isEmpty());
	QCOMPARE(errorMessage, QStringLiteral("No contract in force allows the organizations to share documents"));
	QVERIFY(fixture.StoredShareIds().isEmpty());
}


void COrganizationLookupTest::testRemoveUnrelatedShares_ReadsTheRelationshipsEachTime()
{
	// The list of the shares reads the relationships as they are now; the access reuses the last reading
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);
	fixture.Add(tenantId, NewId());

	QCOMPARE(fixture.Manager().RemoveUnrelatedShares(tenantId), 1);
	QCOMPARE(fixture.Manager().RemoveUnrelatedShares(tenantId), 0);
	QCOMPARE(fixture.Relationships().GetReadCount(), 2);
	QCOMPARE(fixture.Manager().GetShareOwnerTenantIds(tenantId), QByteArrayList({partnerId}));
	QCOMPARE(fixture.Relationships().GetReadCount(), 2);
}


void COrganizationLookupTest::testRemoveUnrelatedShares_ReadsTheRelationshipsAgainAfterThePeriod()
{
	// A period of no time: every request reads the relationships again
	CShareFixture fixture(0);

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);

	QCOMPARE(fixture.Manager().GetShareOwnerTenantIds(tenantId), QByteArrayList({partnerId}));
	QCOMPARE(fixture.Manager().GetShareOwnerTenantIds(tenantId), QByteArrayList({partnerId}));
	QCOMPARE(fixture.Relationships().GetReadCount(), 2);
}


// Review findings

void COrganizationLookupTest::testFindTenantIdsByName_SemicolonAndBackslashStayOutOfTheSelection()
{
	CTenantFixture fixture;

	const QByteArray userId = NewId();
	const QByteArray semicolonId = fixture.Add(userId, userId);
	fixture.Rename(semicolonId, "Acme;North");
	const QByteArray backslashId = fixture.Add(userId, userId);
	fixture.Rename(backslashId, "A\\B Corp");
	const QByteArray separatorsOnlyId = fixture.Add(userId, userId);
	fixture.Rename(separatorsOnlyId, ";\\;");

	// A selection query gets a semicolon changed and a backslash escapes in LIKE: neither may reach it
	QCOMPARE(fixture.Manager().FindTenantIdsByName("acme;north"), QByteArrayList({semicolonId}));
	QCOMPARE(fixture.Manager().FindTenantIdsByName("a\\b corp"), QByteArrayList({backslashId}));
	QCOMPARE(fixture.Manager().FindTenantIdsByName(";\\;"), QByteArrayList({separatorsOnlyId}));
	for (const QString& filterValue : fixture.Collection().GetRequestedFilterValues()){
		QVERIFY2(!filterValue.contains(';') && !filterValue.contains('\\'), qPrintable(filterValue));
	}
}


void COrganizationLookupTest::testGetEffectiveShareKeys_FailedRemovalIsTriedAgain()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);
	fixture.Add(tenantId, partnerId);
	const QByteArray unrelatedShareId = fixture.Add(NewId(), tenantId);

	// A share without a contract grants nothing, so the partner is trusted while it stays; the removal is tried again
	const QByteArrayList expectedKeys = {imtauth::MakeShareKey(partnerId, CTestRelationshipProviderComp::ContractOf(tenantId, partnerId))};
	fixture.Collection().SetRemovalFailing(true);
	QCOMPARE(fixture.Manager().GetEffectiveShareKeys(tenantId), expectedKeys);
	QCOMPARE(fixture.Manager().GetEffectiveShareKeys(tenantId), expectedKeys);
	QCOMPARE(fixture.Relationships().GetReadCount(), 2);
	QVERIFY(fixture.StoredShareIds().contains(unrelatedShareId));

	fixture.Collection().SetRemovalFailing(false);
	QCOMPARE(fixture.Manager().GetEffectiveShareKeys(tenantId), expectedKeys);
	QVERIFY(!fixture.StoredShareIds().contains(unrelatedShareId));
	QCOMPARE(fixture.Manager().GetEffectiveShareKeys(tenantId), expectedKeys);
	QCOMPARE(fixture.Relationships().GetReadCount(), 3);
}


void COrganizationLookupTest::testRemoveMembership_RefusedWhenItCannotBeRead()
{
	CTenantFixture tenants;
	CMembershipFixture memberships;

	icomp::TSimSharedComponentPtr<imtauth::CTenantMembershipManagerComp> manager;
	manager->SetRef("MembershipCollection", memberships.collection);
	manager->SetRef("TenantManager", tenants.manager);
	manager->SetFactory("MembershipFactory", &memberships.membershipFactory);
	manager->InitComponent();

	const QByteArray ownerId = NewId();
	const QByteArray memberId = NewId();
	const QByteArray tenantId = tenants.Add(ownerId, ownerId);
	const QByteArray ownerMembershipId = memberships.Add(ownerId, tenantId);
	const QByteArray membershipId = memberships.Add(memberId, tenantId);

	// Without the member and the organization the removal would notify nobody and could not be repeated
	memberships.Collection().SetLoadFailingIds({membershipId});
	QVERIFY(!manager->RemoveMembership(membershipId));
	memberships.Collection().SetLoadFailingIds({});

	// An organization that cannot be read may be owned by the member
	tenants.Collection().SetLoadFailingIds({tenantId});
	QVERIFY(!manager->RemoveMembership(membershipId));
	QVERIFY(!manager->RemoveMembership(ownerMembershipId));
	tenants.Collection().SetLoadFailingIds({});
	QCOMPARE(Sorted(memberships.Collection().GetElementIds()), Sorted({ownerMembershipId, membershipId}));

	QVERIFY(!manager->RemoveMembership(ownerMembershipId));
	QVERIFY(manager->RemoveMembership(membershipId));
	QCOMPARE(memberships.Collection().GetElementIds(), QByteArrayList({ownerMembershipId}));
}


namespace
{


/**
	The membership manager keeping the events of each of its notifications.
*/
class CTestMembershipManagerComp: public imtauth::CTenantMembershipManagerComp
{
public:
	typedef imtauth::CTenantMembershipManagerComp BaseClass;

	I_BEGIN_COMPONENT(CTestMembershipManagerComp);
	I_END_COMPONENT;

	QList<QList<QVariantMap>> m_notifications;

	// reimplemented (istd::IChangeable)
	virtual void EndChanges(const ChangeSet& changeSet) override
	{
		const QList<QVariantMap> events = imtauth::TenantEvent::GetEvents(changeSet);
		if (!events.isEmpty()){
			m_notifications.append(events);
		}

		BaseClass::EndChanges(changeSet);
	}
};


/**
	The tenant manager keeping its events.
*/
class CTestTenantManagerComp: public imtauth::CTenantManagerComp
{
public:
	typedef imtauth::CTenantManagerComp BaseClass;

	I_BEGIN_COMPONENT(CTestTenantManagerComp);
	I_END_COMPONENT;

	QList<QVariantMap> m_events;

	// reimplemented (istd::IChangeable)
	virtual void EndChanges(const ChangeSet& changeSet) override
	{
		m_events += imtauth::TenantEvent::GetEvents(changeSet);

		BaseClass::EndChanges(changeSet);
	}
};


} // anonymous namespace


void COrganizationLookupTest::testUpdateTenant_ANewNameIsTold()
{
	namespace te = imtauth::TenantEvent;

	CTenantFixture tenants;
	const QByteArray tenantId = tenants.Add(NewId(), NewId());

	icomp::TSimSharedComponentPtr<CTestTenantManagerComp> manager;
	manager->SetRef("TenantCollection", tenants.collection);
	manager->SetFactory("TenantFactory", &tenants.tenantFactory);
	manager->InitComponent();

	QVERIFY(manager->UpdateTenant(tenantId, QStringLiteral("Acme Works"), QStringLiteral("First")));
	QCOMPARE(manager->m_events.count(), 1);
	QCOMPARE(manager->m_events.first().value(te::s_type).toString(), te::s_tenantRenamed);
	QCOMPARE(manager->m_events.first().value(te::s_tenantId).toByteArray(), tenantId);
	QCOMPARE(manager->m_events.first().value(te::s_tenantName).toString(), QStringLiteral("Acme Works"));

	// The same name with another description
	manager->m_events.clear();
	QVERIFY(manager->UpdateTenant(tenantId, QStringLiteral("Acme Works"), QStringLiteral("Second")));
	QVERIFY(manager->m_events.isEmpty());
}


void COrganizationLookupTest::testRemoveTenant_TheMembersAreToldTheirMembershipEnded()
{
	namespace te = imtauth::TenantEvent;

	CTenantFixture tenants;
	CMembershipFixture memberships;

	icomp::TSimSharedComponentPtr<CTestMembershipManagerComp> manager;
	manager->SetRef("MembershipCollection", memberships.collection);
	manager->SetRef("TenantManager", tenants.manager);
	manager->SetFactory("MembershipFactory", &memberships.membershipFactory);
	manager->InitComponent();

	const QByteArray ownerId = NewId();
	const QByteArray memberId = NewId();
	const QByteArray tenantId = tenants.Add(ownerId, ownerId);
	const QByteArray otherTenantId = tenants.Add(ownerId, ownerId);
	const QByteArray ownerMembershipId = memberships.Add(ownerId, tenantId);
	const QByteArray membershipId = memberships.Add(memberId, tenantId);
	memberships.Add(memberId, otherTenantId);

	const QList<QVariantMap> removals = imtauthgql::CollectMembershipRemovals(manager.GetImpl(), tenantId, QStringLiteral("Acme"));
	QCOMPARE(removals.count(), 2);

	// The database removes the memberships with the organization and publishes nothing
	QVERIFY(memberships.Collection().RemoveElements({ownerMembershipId, membershipId}));
	QVERIFY(manager->m_notifications.isEmpty());

	imtauthgql::PublishMembershipRemovals(manager.GetImpl(), removals);

	// The owner leaves too: an owner in the session of the organization is moved out of it
	QList<QVariantMap> events;
	for (const QList<QVariantMap>& notificationEvents : std::as_const(manager->m_notifications)){
		events += notificationEvents;
	}
	QCOMPARE(events.count(), 2);
	QMap<QByteArray, QByteArray> membershipOfUser;
	for (const QVariantMap& event : events){
		QCOMPARE(event.value(te::s_type).toString(), te::s_membershipRemoved);
		QCOMPARE(event.value(te::s_tenantId).toByteArray(), tenantId);
		QCOMPARE(event.value(te::s_tenantName).toString(), QStringLiteral("Acme"));
		membershipOfUser.insert(event.value(te::s_userId).toByteArray(), event.value(te::s_membershipId).toByteArray());
	}
	QCOMPARE(membershipOfUser, (QMap<QByteArray, QByteArray>{{ownerId, ownerMembershipId}, {memberId, membershipId}}));

	// The event says what the removal of a single member says
	manager->m_notifications.clear();
	const QByteArray otherMembershipId = memberships.Add(NewId(), otherTenantId);
	QVERIFY(manager->RemoveMembership(otherMembershipId));
	QCOMPARE(manager->m_notifications.count(), 1);
	for (const QString& key : manager->m_notifications.first().first().keys()){
		QVERIFY2(events.first().contains(key), qPrintable(key));
	}

	// Nothing to tell, nothing published
	manager->m_notifications.clear();
	imtauthgql::PublishMembershipRemovals(manager.GetImpl(), imtauthgql::CollectMembershipRemovals(manager.GetImpl(), tenantId, QString()));
	QVERIFY(manager->m_notifications.isEmpty());
}


void COrganizationLookupTest::testVerifyUser_CodeThatCannotBeRemovedStaysBlocked()
{
	CVerificationFixture fixture;

	const QByteArray userId = NewId();
	const QByteArray code = fixture.Generate(userId);
	fixture.Collection().SetRemovalFailing(true);
	for (int i = 0; i < 5; ++i){
		QVERIFY(!fixture.Controller().VerifyUser(userId, WrongCode(code)));
	}

	// The exhausted code is still stored: it must not come back with a fresh budget of attempts
	QVERIFY(fixture.Controller().GetVerificationData(userId) != nullptr);
	QVERIFY(!fixture.Controller().VerifyUser(userId, code));

	// A used code that cannot be removed cannot be used again either
	const QByteArray otherUserId = NewId();
	fixture.Collection().SetRemovalFailing(false);
	const QByteArray otherCode = fixture.Generate(otherUserId);
	fixture.Collection().SetRemovalFailing(true);
	QVERIFY(fixture.Controller().VerifyUser(otherUserId, otherCode));
	QVERIFY(!fixture.Controller().RemoveVerificationData(otherUserId));
	QVERIFY(!fixture.Controller().VerifyUser(otherUserId, otherCode));
}


void COrganizationLookupTest::testGenerateVerificationData_FailsWhileTheOldCodeStays()
{
	CVerificationFixture fixture;

	const QByteArray userId = NewId();
	const QByteArray code = fixture.Generate(userId);
	fixture.Collection().SetRemovalFailing(true);

	imtauth::CUserVerification verification;
	QVERIFY(!fixture.Controller().GenerateVerificationData(userId, &verification));
	QVERIFY(!fixture.Controller().VerifyUser(userId, code));

	fixture.Collection().SetRemovalFailing(false);
	const QByteArray newCode = fixture.Generate(userId);
	QVERIFY(fixture.Controller().VerifyUser(userId, newCode));
}


// Second review round

void COrganizationLookupTest::testChildTenantIds_ReportsAFailedRead()
{
	CTenantFixture fixture;

	const QByteArray userId = NewId();
	const QByteArray parentId = fixture.Add(userId, userId);
	const QByteArray childId = fixture.Add(userId, userId, parentId);

	bool isRead = false;
	QCOMPARE(fixture.Manager().GetChildTenantIds(parentId, &isRead), QByteArrayList({childId}));
	QVERIFY(isRead);

	// A sub-organization that cannot be read must not let the parent go
	fixture.Collection().SetLoadFailingIds({childId});
	QVERIFY(fixture.Manager().GetChildTenantIds(parentId, &isRead).isEmpty());
	QVERIFY(!isRead);

	fixture.Collection().SetLoadFailingIds({});
	fixture.Collection().SetSelectionFailing(true);
	QVERIFY(fixture.Manager().GetChildTenantIds(parentId, &isRead).isEmpty());
	QVERIFY(!isRead);
}


void COrganizationLookupTest::testOwnedOrCreated_ReportsAFailedRead()
{
	CTenantFixture fixture;

	const QByteArray userId = NewId();
	const QByteArray ownedId = fixture.Add(userId, userId);

	bool isRead = false;
	QCOMPARE(fixture.Manager().GetOwnedOrCreatedTenantIds(userId, &isRead), QByteArrayList({ownedId}));
	QVERIFY(isRead);

	// An organization that cannot be read may be owned by the user, who must not be removed then
	fixture.Collection().SetLoadFailingIds({ownedId});
	QVERIFY(fixture.Manager().GetOwnedOrCreatedTenantIds(userId, &isRead).isEmpty());
	QVERIFY(!isRead);

	fixture.Collection().SetLoadFailingIds({});
	fixture.Collection().SetSelectionFailing(true);
	QVERIFY(fixture.Manager().GetOwnedOrCreatedTenantIds(userId, &isRead).isEmpty());
	QVERIFY(!isRead);
}


class CTestProfileControllerComp: public imtauthgql::CProfileControllerComp
{
public:
	using imtauthgql::CProfileControllerComp::OnGetUserOrganizations;
};


void COrganizationLookupTest::testUserOrganizations_AnInactiveOneForThoseWhoActivateIt()
{
	CTenantFixture tenants;
	CMembershipFixture memberships;
	const QByteArray ownerId = NewId();
	const QByteArray creatorId = NewId();
	const QByteArray memberId = NewId();
	const QByteArray tenantId = tenants.Add(ownerId, creatorId);
	memberships.Add(ownerId, tenantId);
	memberships.Add(memberId, tenantId);

	icomp::TSimSharedComponentPtr<CTestProfileControllerComp> controller;
	controller->SetRef("TenantManager", tenants.manager);
	controller->SetRef("MembershipManager", memberships.manager);
	controller->InitComponent();

	// "<ID>:<is active>" of the organizations of the user
	const auto listOf = [&controller](const QByteArray& userId){
		imtgql::CGqlParamObject inputObject;
		inputObject.InsertParam("id", QString::fromUtf8(userId));
		imtgql::CGqlRequest request(imtgql::IGqlRequest::RT_QUERY, sdl::V1_0::imtauth::CGetUserOrganizationsGqlRequest::GetCommandId());
		request.AddParam("input", inputObject);
		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetUserId(userId);
		request.SetGqlContext(std::move(contextPtr));
		QString errorMessage;
		const sdl::V1_0::imtauth::CGetUserOrganizationsPayload payload = controller->OnGetUserOrganizations(
					sdl::V1_0::imtauth::CGetUserOrganizationsGqlRequest(request, false), request, errorMessage);
		QByteArrayList organizations;
		if (payload.organizations){
			for (const auto& organization : *payload.organizations){
				organizations.append(*organization->id + (*organization->isActive ? ":active" : ":inactive"));
			}
		}
		return organizations;
	};

	for (const QByteArray& userId : {ownerId, creatorId, memberId}){
		QCOMPARE(listOf(userId), QByteArrayList({tenantId + ":active"}));
	}

	// Without it in the list nobody could activate the organization again
	QVERIFY(tenants.Manager().SetTenantActive(tenantId, false));
	QCOMPARE(listOf(ownerId), QByteArrayList({tenantId + ":inactive"}));
	QCOMPARE(listOf(creatorId), QByteArrayList({tenantId + ":inactive"}));
	QCOMPARE(listOf(memberId), QByteArrayList());
}


void COrganizationLookupTest::testRemoveVerificationData_UnreadableCodeIsRemovedAnyway()
{
	CVerificationFixture fixture;

	const QByteArray userId = NewId();
	const QByteArray code = fixture.Generate(userId);
	QVERIFY(fixture.Controller().VerifyUser(userId, code));

	// A failed read is no proof that the used code is gone
	fixture.Collection().SetLoadFailingIds({userId});
	QVERIFY(fixture.Controller().RemoveVerificationData(userId));

	fixture.Collection().SetLoadFailingIds({});
	QVERIFY(fixture.Controller().GetVerificationData(userId) == nullptr);
	QVERIFY(!fixture.Controller().VerifyUser(userId, code));
}


void COrganizationLookupTest::testConsumeVerification_OnlyOneConcurrentCallerSucceeds()
{
	CVerificationFixture fixture;

	for (int round = 0; round < 20; ++round){
		const QByteArray userId = NewId();
		const QByteArray code = fixture.Generate(userId);

		std::atomic<int> successCount{0};
		auto consume = [&fixture, &userId, &code, &successCount](){
			if (fixture.Controller().ConsumeVerification(userId, code)){
				++successCount;
			}
		};
		std::thread first(consume);
		std::thread second(consume);
		first.join();
		second.join();

		QCOMPARE(successCount.load(), 1);
		QVERIFY(!fixture.Controller().VerifyUser(userId, code));
	}
}


// Third review round

void COrganizationLookupTest::testRevokeInvitationsSentBy_ReportsAnUnreadInvitation()
{
	CInvitationFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray inviterId = NewId();
	const QByteArray unreadId = fixture.Add(tenantId, inviterId);
	const QByteArray revokedId = fixture.Add(tenantId, inviterId);

	// The invitation that cannot be read may be a pending one of the member: the membership must stay
	fixture.Collection().SetLoadFailingIds({unreadId});
	QVERIFY(!fixture.Manager().RevokeInvitationsSentBy(tenantId, inviterId, NewId()));

	fixture.Collection().SetLoadFailingIds({});
	QCOMPARE(fixture.Get(revokedId)->GetStatus(), imtauth::ITenantInvitation::TIS_REVOKED);
	QCOMPARE(fixture.Get(unreadId)->GetStatus(), imtauth::ITenantInvitation::TIS_PENDING);

	fixture.Collection().SetSelectionFailing(true);
	QVERIFY(!fixture.Manager().RevokeInvitationsSentBy(tenantId, inviterId, NewId()));

	fixture.Collection().SetSelectionFailing(false);
	QVERIFY(fixture.Manager().RevokeInvitationsSentBy(tenantId, inviterId, NewId()));
	QCOMPARE(fixture.Get(unreadId)->GetStatus(), imtauth::ITenantInvitation::TIS_REVOKED);
}


void COrganizationLookupTest::testCreateInvitation_ClosesTheExpiredOne()
{
	CInvitationFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray inviterId = NewId();
	const QByteArray expiredId = fixture.Add(tenantId, inviterId, imtauth::ITenantInvitation::TIS_PENDING, -1);
	const QByteArray userId = fixture.Get(expiredId)->GetUserId();

	// The invitations of the user to other organizations stay
	imtauth::ITenantInvitationUniquePtr otherPtr = fixture.Get(expiredId);
	const QByteArray otherTenantInvitationId = NewId();
	otherPtr->SetInvitationId(otherTenantInvitationId);
	otherPtr->SetTenantId(NewId());
	QVERIFY(!fixture.Collection().AddObject("TenantInvitation", *otherPtr, otherTenantInvitationId).isEmpty());

	const QByteArray invitationId = fixture.Manager().CreateInvitation(inviterId, userId, tenantId);
	QVERIFY(!invitationId.isEmpty());
	QVERIFY(invitationId != expiredId);
	QCOMPARE(fixture.Get(invitationId)->GetStatus(), imtauth::ITenantInvitation::TIS_PENDING);
	QCOMPARE(fixture.Manager().GetEffectiveStatus(*fixture.Get(invitationId)), imtauth::ITenantInvitation::TIS_PENDING);
	QCOMPARE(fixture.Get(expiredId)->GetStatus(), imtauth::ITenantInvitation::TIS_EXPIRED);
	QCOMPARE(fixture.Get(otherTenantInvitationId)->GetStatus(), imtauth::ITenantInvitation::TIS_PENDING);

	// The new one is pending, and the user has one at a time
	QVERIFY(fixture.Manager().CreateInvitation(inviterId, userId, tenantId).isEmpty());
	QCOMPARE(fixture.Get(invitationId)->GetStatus(), imtauth::ITenantInvitation::TIS_PENDING);
	QVERIFY(!fixture.Manager().AcceptInvitation(invitationId, userId).isEmpty());
	QVERIFY(fixture.Manager().AcceptInvitation(expiredId, userId).isEmpty());
}


void COrganizationLookupTest::testCreateInvitation_RefusesWhatItCannotRead()
{
	CInvitationFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray inviterId = NewId();
	const QByteArray pendingId = fixture.Add(tenantId, inviterId);
	const QByteArray userId = fixture.Get(pendingId)->GetUserId();
	const int count = fixture.Collection().GetElementsCount();

	// The invitation that cannot be read may be a pending one
	fixture.Collection().SetLoadFailingIds({pendingId});
	QVERIFY(fixture.Manager().CreateInvitation(inviterId, userId, tenantId).isEmpty());
	fixture.Collection().SetLoadFailingIds({});

	fixture.Collection().SetSelectionFailing(true);
	QVERIFY(fixture.Manager().CreateInvitation(inviterId, userId, tenantId).isEmpty());
	fixture.Collection().SetSelectionFailing(false);

	// An expired one that cannot be closed
	const QByteArray expiredId = fixture.Add(tenantId, inviterId, imtauth::ITenantInvitation::TIS_PENDING, -1);
	fixture.Collection().SetStoreFailing(true);
	QVERIFY(fixture.Manager().CreateInvitation(inviterId, fixture.Get(expiredId)->GetUserId(), tenantId).isEmpty());
	fixture.Collection().SetStoreFailing(false);
	QCOMPARE(fixture.Collection().GetElementsCount(), count + 1);

	// Only the invitations of the user are loaded, not every pending one of the organization
	for (int i = 0; i < 20; ++i){
		fixture.Add(tenantId, inviterId);
	}
	fixture.Collection().ResetLoadCount();
	QVERIFY(!fixture.Manager().CreateInvitation(inviterId, NewId(), tenantId).isEmpty());
	QCOMPARE(fixture.Collection().GetLoadCount(), 0);
}


void COrganizationLookupTest::testExpiredInvitation_IsNeitherResentNorRevoked()
{
	CInvitationFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray inviterId = NewId();
	const QByteArray expiredId = fixture.Add(tenantId, inviterId, imtauth::ITenantInvitation::TIS_PENDING, -1);
	const QByteArray userId = fixture.Get(expiredId)->GetUserId();
	const QString expiresAt = fixture.Get(expiredId)->GetExpiresAt();

	// It is over: the user is invited again instead, before and after the new invitation closed it
	for (int i = 0; i < 2; ++i){
		QVERIFY(!fixture.Manager().ResendInvitation(expiredId));
		QVERIFY(!fixture.Manager().RevokeInvitation(expiredId, inviterId));
		QVERIFY(!fixture.Manager().RejectInvitation(expiredId, userId));
		QCOMPARE(fixture.Get(expiredId)->GetExpiresAt(), expiresAt);
		QCOMPARE(fixture.Manager().GetEffectiveStatus(*fixture.Get(expiredId)), imtauth::ITenantInvitation::TIS_EXPIRED);
		if (i == 0){
			QVERIFY(!fixture.Manager().CreateInvitation(inviterId, userId, tenantId).isEmpty());
		}
	}

	const QByteArray pendingId = fixture.Add(tenantId, inviterId, imtauth::ITenantInvitation::TIS_PENDING, 1);
	QVERIFY(fixture.Manager().ResendInvitation(pendingId));
	QVERIFY(fixture.Manager().RevokeInvitation(pendingId, inviterId));
}


void COrganizationLookupTest::testShareDocument_RefusesUnreadRelationships()
{
	CShareFixture fixture;

	// The contracts of the organization cannot be read completely: the share is refused, the existing one stays
	const QDateTime now = QDateTime::currentDateTimeUtc();
	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId, now);
	const QByteArray entityId = NewId();
	const QByteArray shareId = fixture.Add(tenantId, partnerId, now.addSecs(-3600), entityId);

	fixture.Relationships().SetPartialRead(true);
	QString errorMessage;
	QVERIFY(fixture.Manager().ShareDocument(ShareOf(entityId, tenantId, partnerId), &errorMessage).isEmpty());
	QVERIFY(!errorMessage.isEmpty());
	QCOMPARE(fixture.StoredShareIds(), QByteArrayList({shareId}));
}


void COrganizationLookupTest::testShareDocument_RefusesAnUnreadShareOfTheDocument()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId, QDateTime::currentDateTimeUtc());
	const QByteArray entityId = NewId();
	const QByteArray shareId = fixture.Add(tenantId, partnerId, QDateTime::currentDateTimeUtc(), entityId);

	// The share that cannot be read may be the existing one: no second share is created beside it
	fixture.Collection().SetLoadFailingIds({shareId});
	QString errorMessage;
	QVERIFY(fixture.Manager().ShareDocument(ShareOf(entityId, tenantId, partnerId), &errorMessage).isEmpty());
	QVERIFY(!errorMessage.isEmpty());

	fixture.Collection().SetLoadFailingIds({});
	QCOMPARE(fixture.StoredShareIds(), QByteArrayList({shareId}));
}


void COrganizationLookupTest::testShareDocument_BindsTheShareMadeBeforeTheContracts()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);
	const QByteArray entityId = NewId();
	const QByteArray unboundShareId = fixture.Add(tenantId, partnerId, QDateTime(), entityId);

	// The share without a contract becomes the share under the contract named, no second one is made beside it
	const QByteArray contractId = CTestRelationshipProviderComp::ContractOf(tenantId, partnerId);
	QString errorMessage;
	QCOMPARE(fixture.Manager().ShareDocument(ShareOf(entityId, tenantId, partnerId, contractId), &errorMessage), unboundShareId);
	QCOMPARE(fixture.StoredShareIds(), QByteArrayList({unboundShareId}));
	QCOMPARE(fixture.Stored(unboundShareId)->GetContractId(), contractId);
}


void COrganizationLookupTest::testShareDocument_RefusesAContractNotAllowingToShare()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	const QByteArray endedContractId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);
	fixture.Relationships().AddRelationship(tenantId, partnerId, QDateTime(), false, endedContractId);

	QString errorMessage;
	QVERIFY(fixture.Manager().ShareDocument(ShareOf(NewId(), tenantId, partnerId, endedContractId), &errorMessage).isEmpty());
	QCOMPARE(errorMessage, QStringLiteral("The contract is not in force or does not allow to share documents"));
	QVERIFY(fixture.Manager().ShareDocument(ShareOf(NewId(), tenantId, partnerId, NewId()), &errorMessage).isEmpty());
	QVERIFY(fixture.StoredShareIds().isEmpty());
}


void COrganizationLookupTest::testShareDocument_KeepsTheRefusalOfTheTarget()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);
	const QByteArray entityId = NewId();
	const QByteArray contractId = CTestRelationshipProviderComp::ContractOf(tenantId, partnerId);

	QString errorMessage;
	const QByteArray shareId = fixture.Manager().ShareDocument(ShareOf(entityId, tenantId, partnerId, contractId), &errorMessage);
	QVERIFY2(!shareId.isEmpty(), qPrintable(errorMessage));
	QCOMPARE(fixture.Stored(shareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_ACTIVE);
	QVERIFY(fixture.Manager().SetShareStatus({shareId}, imtauth::IDocumentShareInfo::DSS_DECLINED));

	// The owner changes the level, the refusal is the decision of the target and stays
	imtauth::CIdentifiableDocumentShareInfo share = ShareOf(entityId, tenantId, partnerId, contractId);
	share.SetAccessLevel(imtauth::IDocumentShareInfo::DAL_EDIT);
	QCOMPARE(fixture.Manager().ShareDocument(share, &errorMessage), shareId);
	QCOMPARE(fixture.Stored(shareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_DECLINED);
	QCOMPARE(fixture.Stored(shareId)->GetAccessLevel(), imtauth::IDocumentShareInfo::DAL_EDIT);
}


void COrganizationLookupTest::testShareDocument_RefusesAnOrganizationTheUserMayNotKnow()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);
	fixture.Relationships().SetNamesHidden(true);

	QString errorMessage;
	const QByteArray contractId = CTestRelationshipProviderComp::ContractOf(tenantId, partnerId);
	QVERIFY(fixture.Manager().ShareDocument(ShareOf(NewId(), tenantId, partnerId, contractId), &errorMessage).isEmpty());
	QCOMPARE(errorMessage, QStringLiteral("The organizations have no concluded contract"));

	// The shares of others under the contract stay
	fixture.Relationships().SetNamesHidden(false);
	const QByteArray shareId = fixture.Manager().ShareDocument(ShareOf(NewId(), tenantId, partnerId, contractId), &errorMessage);
	QVERIFY2(!shareId.isEmpty(), qPrintable(errorMessage));
	fixture.Relationships().SetNamesHidden(true);
	QCOMPARE(fixture.Manager().RemoveUnrelatedShares(tenantId), 0);
	QCOMPARE(fixture.Stored(shareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_ACTIVE);
}


void COrganizationLookupTest::testGetEffectiveAccessLevel_HighestOfTheEffectiveShares()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	const QByteArray viewContractId = NewId();
	const QByteArray editContractId = NewId();
	const QByteArray endedContractId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId, QDateTime(), true, viewContractId);
	fixture.Relationships().AddRelationship(tenantId, partnerId, QDateTime(), true, editContractId);

	const QByteArray entityId = NewId();
	fixture.Add(partnerId, tenantId, QDateTime(), entityId, viewContractId, imtauth::IDocumentShareInfo::DAL_VIEW);
	const QByteArray editShareId = fixture.Add(partnerId, tenantId, QDateTime(), entityId, editContractId, imtauth::IDocumentShareInfo::DAL_EDIT);
	fixture.Add(partnerId, tenantId, QDateTime(), entityId, endedContractId, imtauth::IDocumentShareInfo::DAL_EDIT);

	imtauth::CTenantFilterParam tenantFilter;
	tenantFilter.SetTenantId(tenantId);
	tenantFilter.SetUserGroupIds({}, true);

	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, tenantFilter), imtauth::IDocumentShareInfo::DAL_EDIT);

	// Declined, the share of edit gives nothing; the share of view stays
	QVERIFY(fixture.Manager().SetShareStatus({editShareId}, imtauth::IDocumentShareInfo::DSS_DECLINED));
	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, tenantFilter), imtauth::IDocumentShareInfo::DAL_VIEW);

	// Another organization and an unknown document get nothing
	tenantFilter.SetTenantId(NewId());
	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, tenantFilter), imtauth::IDocumentShareInfo::DAL_NONE);
	tenantFilter.SetTenantId(tenantId);
	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(NewId(), tenantFilter), imtauth::IDocumentShareInfo::DAL_NONE);
}


void COrganizationLookupTest::testGetEffectiveAccessLevel_FollowsTheDistribution()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	const QByteArray groupId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);

	const QByteArray entityId = NewId();
	const QByteArray shareId = fixture.Add(partnerId, tenantId, QDateTime(), entityId, CTestRelationshipProviderComp::ContractOf(tenantId, partnerId));
	QVERIFY(fixture.Manager().SetShareDistribution({shareId}, imtauth::IDocumentShareInfo::DDM_UNDISTRIBUTED, {}));

	imtauth::CTenantFilterParam memberFilter;
	memberFilter.SetTenantId(tenantId);
	memberFilter.SetUserGroupIds({groupId}, true);

	// Not distributed yet: only the distributors and the members without the group restriction see it
	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, memberFilter), imtauth::IDocumentShareInfo::DAL_NONE);
	memberFilter.SetShareDistributor(true);
	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, memberFilter), imtauth::IDocumentShareInfo::DAL_VIEW);
	memberFilter.SetShareDistributor(false);

	imtauth::CTenantFilterParam ownerFilter;
	ownerFilter.SetTenantId(tenantId);
	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, ownerFilter), imtauth::IDocumentShareInfo::DAL_VIEW);

	// Given to the group of the member, then to another group
	QVERIFY(fixture.Manager().SetShareDistribution({shareId}, imtauth::IDocumentShareInfo::DDM_GROUPS, {groupId}));
	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, memberFilter), imtauth::IDocumentShareInfo::DAL_VIEW);
	QVERIFY(fixture.Manager().SetShareDistribution({shareId}, imtauth::IDocumentShareInfo::DDM_GROUPS, {NewId()}));
	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, memberFilter), imtauth::IDocumentShareInfo::DAL_NONE);

	// Given to every member; giving to no group is giving to nobody but the distributors
	QVERIFY(fixture.Manager().SetShareDistribution({shareId}, imtauth::IDocumentShareInfo::DDM_ALL_MEMBERS, {groupId}));
	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, memberFilter), imtauth::IDocumentShareInfo::DAL_VIEW);
	QVERIFY(fixture.Stored(shareId)->GetTargetGroupIds().isEmpty());
	QVERIFY(fixture.Manager().SetShareDistribution({shareId}, imtauth::IDocumentShareInfo::DDM_GROUPS, {}));
	QCOMPARE(fixture.Stored(shareId)->GetDistributionMode(), imtauth::IDocumentShareInfo::DDM_UNDISTRIBUTED);
	QVERIFY(!fixture.Manager().SetShareDistribution({NewId()}, imtauth::IDocumentShareInfo::DDM_ALL_MEMBERS, {}));
}


void COrganizationLookupTest::testGetEffectiveShareKeys_ChangeOfTheManagerReadsThemAgain()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);

	QCOMPARE(fixture.Manager().GetEffectiveShareKeys(tenantId).size(), 1);
	QCOMPARE(fixture.Manager().GetEffectiveShareKeys(tenantId).size(), 1);
	QCOMPARE(fixture.Relationships().GetReadCount(), 1);

	// A subscription to the changes of the contracts changes the manager: the contracts are read again at once
	const int sharesRevision = fixture.Manager().GetSharesRevision();
	{
		istd::CChangeNotifier notifier(&fixture.Manager());
	}

	QVERIFY(fixture.Manager().GetSharesRevision() != sharesRevision);
	QCOMPARE(fixture.Manager().GetEffectiveShareKeys(tenantId).size(), 1);
	QCOMPARE(fixture.Relationships().GetReadCount(), 2);
}


void COrganizationLookupTest::testUpdateShares_ChangesTheTermsOfTheOwnerOnly()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	const QByteArray groupId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);
	const QByteArray contractId = CTestRelationshipProviderComp::ContractOf(tenantId, partnerId);
	const QByteArray shareId = fixture.Add(tenantId, partnerId, QDateTime(), NewId(), contractId);
	QVERIFY(fixture.Manager().SetShareDistribution({shareId}, imtauth::IDocumentShareInfo::DDM_GROUPS, {groupId}));
	QVERIFY(fixture.Manager().SetShareStatus({shareId}, imtauth::IDocumentShareInfo::DSS_DECLINED));

	const QDateTime validUntil = QDateTime::currentDateTimeUtc().addDays(30);
	QVERIFY(fixture.Manager().UpdateShares({shareId}, imtauth::IDocumentShareInfo::DAL_EDIT, validUntil, QStringLiteral("Edit the settings")));

	const imtauth::IDocumentShareInfoUniquePtr sharePtr = fixture.Stored(shareId);
	QCOMPARE(sharePtr->GetAccessLevel(), imtauth::IDocumentShareInfo::DAL_EDIT);
	QCOMPARE(sharePtr->GetValidUntil(), validUntil);
	QCOMPARE(sharePtr->GetMessage(), QStringLiteral("Edit the settings"));

	// The contract, the distribution and the refusal of the target stay
	QCOMPARE(sharePtr->GetContractId(), contractId);
	QCOMPARE(sharePtr->GetDistributionMode(), imtauth::IDocumentShareInfo::DDM_GROUPS);
	QCOMPARE(sharePtr->GetTargetGroupIds(), QByteArrayList({groupId}));
	QCOMPARE(sharePtr->GetStatus(), imtauth::IDocumentShareInfo::DSS_DECLINED);

	QVERIFY(!fixture.Manager().UpdateShares({shareId}, imtauth::IDocumentShareInfo::DAL_OWNER, QDateTime(), QString()));
	QVERIFY(!fixture.Manager().UpdateShares({NewId()}, imtauth::IDocumentShareInfo::DAL_VIEW, QDateTime(), QString()));
	QCOMPARE(fixture.Stored(shareId)->GetAccessLevel(), imtauth::IDocumentShareInfo::DAL_EDIT);
}


void COrganizationLookupTest::testIsShareEffective_ForBothOrganizations()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	const QByteArray endedContractId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);
	fixture.Relationships().AddRelationship(tenantId, partnerId, QDateTime(), false, endedContractId);
	const QByteArray contractId = CTestRelationshipProviderComp::ContractOf(tenantId, partnerId);

	const QByteArray shareId = fixture.Add(tenantId, partnerId, QDateTime(), NewId(), contractId);
	const imtauth::IDocumentShareInfoUniquePtr sharePtr = fixture.Stored(shareId);
	QVERIFY(fixture.Manager().IsShareEffective(*sharePtr, tenantId));
	QVERIFY(fixture.Manager().IsShareEffective(*sharePtr, partnerId));
	QVERIFY(!fixture.Manager().IsShareEffective(*sharePtr, NewId()));

	// Under a contract that ended, declined, expired, made before the contracts
	const QByteArray endedShareId = fixture.Add(tenantId, partnerId, QDateTime(), NewId(), endedContractId);
	QVERIFY(!fixture.Manager().IsShareEffective(*fixture.Stored(endedShareId), tenantId));
	QVERIFY(!fixture.Manager().IsShareEffective(*fixture.Stored(endedShareId), partnerId));

	QVERIFY(fixture.Manager().SetShareStatus({shareId}, imtauth::IDocumentShareInfo::DSS_DECLINED));
	QVERIFY(!fixture.Manager().IsShareEffective(*fixture.Stored(shareId), partnerId));
	QVERIFY(fixture.Manager().SetShareStatus({shareId}, imtauth::IDocumentShareInfo::DSS_ACTIVE));

	imtauth::IDocumentShareInfoUniquePtr expiredSharePtr = fixture.Stored(shareId);
	expiredSharePtr->SetValidUntil(QDateTime::currentDateTimeUtc().addSecs(-60));
	QVERIFY(!fixture.Manager().IsShareEffective(*expiredSharePtr, partnerId));

	imtauth::IDocumentShareInfoUniquePtr unboundSharePtr = fixture.Stored(shareId);
	unboundSharePtr->SetContractId(QByteArray());
	QVERIFY(!fixture.Manager().IsShareEffective(*unboundSharePtr, partnerId));
}


void COrganizationLookupTest::testShareDocument_NewShareFollowsTheDecisionForTheContract()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);
	const QByteArray contractId = CTestRelationshipProviderComp::ContractOf(tenantId, partnerId);

	QString errorMessage;
	const QByteArray shareId = fixture.Manager().ShareDocument(ShareOf(NewId(), tenantId, partnerId, contractId), &errorMessage);
	QVERIFY2(!shareId.isEmpty(), qPrintable(errorMessage));
	QCOMPARE(fixture.Stored(shareId)->GetDistributionMode(), imtauth::IDocumentShareInfo::DDM_CONTRACT_DEFAULT);

	// The target decides for the share itself, and goes back to the decision for the contract
	QVERIFY(fixture.Manager().SetShareDistribution({shareId}, imtauth::IDocumentShareInfo::DDM_ALL_MEMBERS, {}));
	QCOMPARE(fixture.Stored(shareId)->GetDistributionMode(), imtauth::IDocumentShareInfo::DDM_ALL_MEMBERS);
	QVERIFY(fixture.Manager().SetShareDistribution({shareId}, imtauth::IDocumentShareInfo::DDM_CONTRACT_DEFAULT, {NewId()}));
	QCOMPARE(fixture.Stored(shareId)->GetDistributionMode(), imtauth::IDocumentShareInfo::DDM_CONTRACT_DEFAULT);
	QVERIFY(fixture.Stored(shareId)->GetTargetGroupIds().isEmpty());
}


void COrganizationLookupTest::testGetEffectiveAccessLevel_FollowsTheDecisionForTheContract()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	const QByteArray groupId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);
	const QByteArray contractId = CTestRelationshipProviderComp::ContractOf(tenantId, partnerId);
	const QByteArray shareKey = imtauth::MakeShareKey(partnerId, contractId);

	const QByteArray entityId = NewId();
	const QByteArray shareId = fixture.Add(partnerId, tenantId, QDateTime(), entityId, contractId);
	QVERIFY(fixture.Manager().SetShareDistribution({shareId}, imtauth::IDocumentShareInfo::DDM_CONTRACT_DEFAULT, {}));

	imtauth::CTenantFilterParam memberFilter;
	memberFilter.SetTenantId(tenantId);
	memberFilter.SetUserGroupIds({groupId}, true);

	imtauth::CTenantFilterParam otherMemberFilter;
	otherMemberFilter.SetTenantId(tenantId);
	otherMemberFilter.SetUserGroupIds({NewId()}, true);

	// No decision for the contract: the product decides, here every member
	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, otherMemberFilter), imtauth::IDocumentShareInfo::DAL_VIEW);
	QCOMPARE(fixture.Manager().GetDefaultDistributedShareKeys(otherMemberFilter), QByteArrayList({shareKey}));

	// The documents of the contract go to the group of the member; the change of the contracts is announced to the manager
	fixture.Relationships().SetDistribution(tenantId, contractId, imtauth::IDocumentShareInfo::DDM_GROUPS, {groupId});
	{
		istd::CChangeNotifier notifier(&fixture.Manager());
	}

	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, memberFilter), imtauth::IDocumentShareInfo::DAL_VIEW);
	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, otherMemberFilter), imtauth::IDocumentShareInfo::DAL_NONE);
	QCOMPARE(fixture.Manager().GetDefaultDistributedShareKeys(memberFilter), QByteArrayList({shareKey}));
	QVERIFY(fixture.Manager().GetDefaultDistributedShareKeys(otherMemberFilter).isEmpty());

	// Not distributed: the distributors only
	fixture.Relationships().SetDistribution(tenantId, contractId, imtauth::IDocumentShareInfo::DDM_UNDISTRIBUTED);
	{
		istd::CChangeNotifier notifier(&fixture.Manager());
	}

	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, memberFilter), imtauth::IDocumentShareInfo::DAL_NONE);
	memberFilter.SetShareDistributor(true);
	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, memberFilter), imtauth::IDocumentShareInfo::DAL_VIEW);

	// A decision for the share itself wins over the one for the contract
	QVERIFY(fixture.Manager().SetShareDistribution({shareId}, imtauth::IDocumentShareInfo::DDM_ALL_MEMBERS, {}));
	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, otherMemberFilter), imtauth::IDocumentShareInfo::DAL_VIEW);
}


void COrganizationLookupTest::testGetEffectiveShareKeys_UnreadShareIsBoundLater()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);
	const QByteArray unboundShareId = fixture.Add(partnerId, tenantId);

	// The share cannot be read, so it cannot be bound now: the partner is trusted, the binding is tried again
	const QByteArrayList expectedKeys = {imtauth::MakeShareKey(partnerId, CTestRelationshipProviderComp::ContractOf(tenantId, partnerId))};
	fixture.Collection().SetLoadFailingIds({unboundShareId});
	QCOMPARE(fixture.Manager().GetEffectiveShareKeys(tenantId), expectedKeys);

	fixture.Collection().SetLoadFailingIds({});
	QCOMPARE(fixture.Manager().GetEffectiveShareKeys(tenantId), expectedKeys);
	QCOMPARE(fixture.Stored(unboundShareId)->GetContractId(), CTestRelationshipProviderComp::ContractOf(tenantId, partnerId));
}


namespace
{
class CTestBindingManagerComp: public icomp::CComponentBase, virtual public imtauth::ITenantEntityBindingManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestBindingManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantEntityBindingManager);
	I_END_COMPONENT;

	// reimplemented (imtauth::ITenantEntityBindingManager)
	virtual bool AddBinding(const QByteArray& tenantId, const QByteArray& entityType, const QByteArray& entityId) override
	{
		if (!HasBinding(tenantId, entityType, entityId)){
			m_bindings.append({tenantId, entityType, entityId});
		}

		return true;
	}

	virtual bool RemoveBinding(const QByteArray& tenantId, const QByteArray& entityType, const QByteArray& entityId) override
	{
		m_bindings.removeAll(QByteArrayList({tenantId, entityType, entityId}));

		return true;
	}

	virtual bool RemoveAllBindingsForEntity(const QByteArray& entityType, const QByteArray& entityId) override
	{
		for (const QByteArray& tenantId : GetTenantIds(entityType, entityId)){
			RemoveBinding(tenantId, entityType, entityId);
		}

		return true;
	}

	virtual bool RemoveAllBindingsForTenant(const QByteArray& tenantId, const QByteArray& entityType) override
	{
		for (const QByteArray& entityId : GetEntityIds(tenantId, entityType)){
			RemoveBinding(tenantId, entityType, entityId);
		}

		return true;
	}

	virtual bool HasBinding(const QByteArray& tenantId, const QByteArray& entityType, const QByteArray& entityId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return m_bindings.contains(QByteArrayList({tenantId, entityType, entityId}));
	}

	virtual bool FindBoundEntityIds(const QByteArray& tenantId, const QByteArray& entityType, const QByteArrayList& entityIds, QSet<QByteArray>& boundIds) const override
	{
		boundIds.clear();
		for (const QByteArray& entityId : entityIds){
			bool isRead = true;
			if (tenantId.isEmpty() ? HasOrganizationBinding(entityType, entityId, &isRead) : HasBinding(tenantId, entityType, entityId, &isRead)){
				boundIds.insert(entityId);
			}
			if (!isRead){
				return false;
			}
		}

		return true;
	}

	virtual QByteArrayList GetEntityIds(const QByteArray& tenantId, const QByteArray& entityType) const override
	{
		QByteArrayList retVal;
		for (const QByteArrayList& binding : m_bindings){
			if (binding[0] == tenantId && binding[1] == entityType){
				retVal.append(binding[2]);
			}
		}

		return retVal;
	}

	virtual QByteArrayList GetTenantIds(const QByteArray& entityType, const QByteArray& entityId) const override
	{
		QByteArrayList retVal;
		for (const QByteArrayList& binding : m_bindings){
			if (binding[1] == entityType && binding[2] == entityId){
				retVal.append(binding[0]);
			}
		}

		return retVal;
	}

	virtual bool HasOrganizationBinding(const QByteArray& entityType, const QByteArray& entityId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return !GetTenantIds(entityType, entityId).isEmpty();
	}

private:
	QList<QByteArrayList> m_bindings;
};


} // anonymous namespace


// A member who comes back starts without the former permissions
void COrganizationLookupTest::testRemoveMembership_TakesTheRolesAndGroupsOfTheOrganization()
{
	CTenantFixture tenants;
	CMembershipFixture memberships;
	icomp::TSimSharedComponentPtr<CTestBindingManagerComp> bindings;
	bindings->InitComponent();
	icomp::TSimSharedComponentPtr<CTestCollectionComp> users;
	users->InitComponent();

	icomp::TSimSharedComponentPtr<imtauth::CTenantMembershipManagerComp> manager;
	manager->SetRef("MembershipCollection", memberships.collection);
	manager->SetRef("TenantManager", tenants.manager);
	manager->SetRef("BindingManager", bindings);
	manager->SetRef("UserCollection", users);
	manager->SetFactory("MembershipFactory", &memberships.membershipFactory);
	manager->InitComponent();

	const QByteArray memberId = NewId();
	const QByteArray tenantId = tenants.Add(NewId(), NewId());
	const QByteArray otherTenantId = tenants.Add(NewId(), NewId());
	const QByteArray membershipId = memberships.Add(memberId, tenantId);
	memberships.Add(memberId, otherTenantId);

	// As the collections of the roles and groups bind them: by their table names
	bindings->AddBinding(tenantId, "Roles", "role");
	bindings->AddBinding(tenantId, "UserGroups", "group");
	bindings->AddBinding(otherTenantId, "Roles", "other-role");
	bindings->AddBinding(otherTenantId, "UserGroups", "other-group");

	imtauth::CIdentifiableUserInfo user;
	user.AddRole("Product", "role");
	user.AddRole("Product", "other-role");
	user.AddToGroup("group");
	user.AddToGroup("other-group");
	QCOMPARE(users->AddObject("User", user, memberId), memberId);

	QVERIFY(manager->RemoveMembership(membershipId));

	imtbase::IObjectCollection::DataPtr dataPtr;
	QVERIFY(users->GetObjectData(memberId, dataPtr));
	const imtauth::IUserInfo* storedUserPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
	QVERIFY(storedUserPtr != nullptr);
	QCOMPARE(storedUserPtr->GetGroups(), QByteArrayList({"other-group"}));
	QCOMPARE(storedUserPtr->GetRoles("Product"), QByteArrayList({"other-role"}));
}


namespace
{


typedef icomp::TModelCompWrap<CTestCollectionComp> CTestModelCollectionComp;


// The catalog itself: the roles of the parties are put into its collection directly, with the ids of the tests
class CTestRoleCatalogComp: public imtauth::CPartyRoleCatalogComp
{
public:
	typedef imtauth::CPartyRoleCatalogComp BaseClass;

	I_BEGIN_COMPONENT(CTestRoleCatalogComp);
	I_END_COMPONENT;

	void SetCollections(
				imtbase::IObjectCollection* partyRolesPtr,
				imtbase::IObjectCollection* organizationRolesPtr,
				imtauth::ITenantEntityBindingManager* bindingsPtr)
	{
		m_partyRolesPtr = partyRolesPtr;
		m_organizationRolesPtr = organizationRolesPtr;
		m_bindingsPtr = bindingsPtr;
	}

	/**
		A role of the organization of the owner with the permissions, its id with ".org", and a role of the parties giving it.
	*/
	void Put(const QByteArray& roleId, const QByteArray& ownerTenantId, const QByteArray& productId, const QByteArrayList& permissionIds, bool isAutoGiven)
	{
		const QByteArray organizationRoleId = roleId + ".org";
		PutOrganizationRole(organizationRoleId, ownerTenantId, productId, permissionIds);

		imtauth::CPartyRoleInfo role;
		role.SetRoleId(roleId);
		role.SetName(QString::fromUtf8(roleId));
		role.SetOwnerTenantId(ownerTenantId);
		role.SetTemplateProductId(productId);
		role.SetGrantedRoleIds({organizationRoleId});
		role.SetTemplateAutoGiven(isAutoGiven);
		PutRole(role);
	}

	void PutRole(const imtauth::IPartyRoleInfo& role)
	{
		// The collection keeps identifiable roles, as the one of the server
		imtauth::CIdentifiablePartyRoleInfo storedRole;
		storedRole.imtauth::CPartyRoleInfo::CopyFrom(role);

		imtbase::IObjectCollection::DataPtr dataPtr;
		if (m_partyRolesPtr->GetObjectData(role.GetRoleId(), dataPtr)){
			m_partyRolesPtr->SetObjectData(role.GetRoleId(), storedRole);
		}
		else{
			m_partyRolesPtr->InsertNewObject("PartyRole", role.GetName(), QString(), &storedRole, role.GetRoleId());
		}
	}

	void PutOrganizationRole(
				const QByteArray& organizationRoleId,
				const QByteArray& ownerTenantId,
				const QByteArray& productId,
				const QByteArrayList& permissionIds,
				const QByteArrayList& includedRoleIds = QByteArrayList())
	{
		imtauth::CRole organizationRole;
		organizationRole.SetRoleId(organizationRoleId);
		organizationRole.SetRoleName(QString::fromUtf8(organizationRoleId));
		organizationRole.SetProductId(productId);
		organizationRole.SetLocalPermissions(permissionIds);
		for (const QByteArray& includedRoleId : includedRoleIds){
			organizationRole.IncludeRole(includedRoleId);
		}

		imtbase::IObjectCollection::DataPtr dataPtr;
		if (m_organizationRolesPtr->GetObjectData(organizationRoleId, dataPtr)){
			m_organizationRolesPtr->SetObjectData(organizationRoleId, organizationRole);
		}
		else{
			m_organizationRolesPtr->InsertNewObject("Role", QString(), QString(), &organizationRole, organizationRoleId);
		}

		m_bindingsPtr->AddBinding(ownerTenantId, "Roles", organizationRoleId);
	}

private:
	imtbase::IObjectCollection* m_partyRolesPtr = nullptr;
	imtbase::IObjectCollection* m_organizationRolesPtr = nullptr;
	imtauth::ITenantEntityBindingManager* m_bindingsPtr = nullptr;
};


/**
	The contract manager keeping the events it publishes.
*/
/**
	The manager that keeps the events of its changes; a model, as in the product: the publishers follow its changes.
*/
class CTestContractManagerComp: public imtauth::CContractManagerComp, public imod::CModelBase
{
public:
	typedef imtauth::CContractManagerComp BaseClass;
	typedef imod::CModelBase BaseClass2;

	I_BEGIN_COMPONENT(CTestContractManagerComp);
		I_REGISTER_INTERFACE(imod::IModel);
	I_END_COMPONENT;

	QStringList TakeEventTypes()
	{
		QStringList retVal;
		for (const QVariantMap& event : TakeEvents()){
			retVal << event.value(imtauth::TenantEvent::s_type).toString();
		}

		return retVal;
	}

	QList<QVariantMap> TakeEvents()
	{
		QList<QVariantMap> retVal;
		retVal.swap(m_events);

		return retVal;
	}

	// reimplemented (istd::IChangeable)
	virtual void BeginChanges(const ChangeSet& changeSet) override
	{
		BaseClass2::NotifyBeforeChange(changeSet, false);
	}

	virtual void EndChanges(const ChangeSet& changeSet) override
	{
		BaseClass2::NotifyAfterChange(changeSet);
	}

	virtual void BeginChangeGroup(const ChangeSet& changeSet) override
	{
		BaseClass2::NotifyBeforeChange(changeSet, true);
	}

	virtual void EndChangeGroup(const ChangeSet& changeSet) override
	{
		BaseClass2::NotifyAfterChange(changeSet);
	}

protected:
	// reimplemented (istd::IChangeable)
	virtual void OnEndChanges(const ChangeSet& changeSet) override
	{
		m_events += imtauth::TenantEvent::GetEvents(changeSet);

		BaseClass::OnEndChanges(changeSet);
	}

	// reimplemented (imod::CModelBase)
	virtual void OnBeginGlobalChanges() override
	{
		BaseClass::OnBeginChanges();
	}

	virtual void OnEndGlobalChanges(const ChangeSet& changeSet) override
	{
		OnEndChanges(changeSet);
	}

private:
	QList<QVariantMap> m_events;
};


/**
	The users the contracts with people address, in memory: the organization may put the users in \c eligibleUserIds
	into its lists; an answer is taken from \c answeredKeys.
*/
class CTestContractAudienceComp: public icomp::CComponentBase, virtual public imtauth::IContractAudience
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestContractAudienceComp);
		I_REGISTER_INTERFACE(imtauth::IContractAudience);
	I_END_COMPONENT;

	// reimplemented (imtauth::IContractAudience)
	virtual bool AddUsers(const imtauth::ContractAudienceAddRequest& request, imtauth::ContractAudienceChange& change) override
	{
		change = imtauth::ContractAudienceChange();
		if (!isReadable){
			return false;
		}

		addRequests.append(request);
		QByteArrayList userIds = request.userIds;
		if (request.source == imtauth::ContractAudienceEntry::S_CREATED_USERS){
			userIds = Sorted(createdUserIds.values());
		}

		QMap<QByteArray, int>& entries = audiences[request.contractId];
		for (const QByteArray& userId : std::as_const(userIds)){
			if (!eligibleUserIds.contains(userId)){
				change.notFound.append(QString::fromUtf8(userId));
			}
			else if (entries.contains(userId)){
				++change.alreadyCount;
			}
			else{
				entries.insert(userId, request.acceptanceRequired);
				change.userIds.append(userId);
				++change.addedCount;
			}
		}

		// The database adds the created users in one statement, without naming them
		change.isTruncated = request.source == imtauth::ContractAudienceEntry::S_CREATED_USERS && change.addedCount > 0;
		if (change.isTruncated){
			change.userIds.clear();
		}

		return true;
	}

	virtual bool RemoveUsers(const QByteArray& contractId, const QByteArrayList& userIds, imtauth::ContractAudienceChange& change) override
	{
		change = imtauth::ContractAudienceChange();
		if (removableCount == 0){
			// The rolled back portion may be named, as by the database
			change.removedCount = int(userIds.size());
			change.userIds = userIds;

			return false;
		}

		if (removableCount > 0){
			--removableCount;
		}

		for (const QByteArray& userId : userIds){
			if (audiences[contractId].remove(userId) > 0){
				++change.removedCount;
				change.userIds.append(userId);
			}
		}

		return isReadable;
	}

	virtual bool RemoveAudience(const QByteArray& contractId) override
	{
		if (isReadable){
			audiences.remove(contractId);
			audienceRevisions.remove(contractId);
		}

		return isReadable;
	}

	virtual bool ListAudience(const imtauth::ContractAudienceListRequest& request, imtauth::ContractAudiencePage& page) const override
	{
		page = imtauth::ContractAudiencePage();
		const QMap<QByteArray, int> entries = audiences.value(request.contractId);
		page.totalCount = page.audienceCount = int(entries.size());
		const QByteArrayList userIds = entries.keys();
		for (int index = request.offset; index < userIds.size() && index < request.offset + request.count; ++index){
			imtauth::ContractAudienceEntry entry;
			entry.userId = userIds[index];
			entry.acceptanceRequired = entries.value(entry.userId);
			page.entries.append(entry);
		}

		return isReadable;
	}

	virtual bool ListCandidates(const imtauth::ContractAudienceCandidateRequest& request, imtauth::ContractAudienceCandidatePage& page) const override
	{
		page = imtauth::ContractAudienceCandidatePage();
		for (const QByteArray& userId : Sorted(eligibleUserIds.values())){
			if (!audiences.value(request.contractId).contains(userId)){
				page.candidates.append({userId, QString::fromUtf8(userId), !createdUserIds.contains(userId)});
			}
		}

		page.totalCount = int(page.candidates.size());

		return isReadable;
	}

	virtual bool GetUserAudiences(const QByteArray& userId, imtauth::UserAudienceEntries& entries) const override
	{
		entries.clear();
		for (auto iter = audiences.constBegin(); iter != audiences.constEnd(); ++iter){
			if (iter.value().contains(userId)){
				entries.append({iter.key(), iter.value().value(userId)});
			}
		}

		return isReadable;
	}

	virtual bool FindEntry(const QByteArray& contractId, const QByteArray& userId, bool& isFound, int& acceptanceRequired) const override
	{
		isFound = audiences.value(contractId).contains(userId);
		acceptanceRequired = audiences.value(contractId).value(userId, -1);

		return isReadable;
	}

	virtual bool FilterAudience(const QByteArray& contractId, const QByteArrayList& userIds, QByteArrayList& audienceUserIds) const override
	{
		const QByteArrayList candidateIds = userIds;
		audienceUserIds.clear();
		for (const QByteArray& userId : candidateIds){
			if (audiences.value(contractId).contains(userId)){
				audienceUserIds.append(userId);
			}
		}

		return isReadable;
	}

	virtual bool GetUnansweredUserIds(
				const QByteArray& contractId,
				bool isAcceptanceRequired,
				bool isAsked,
				const QByteArray& afterUserId,
				int count,
				QByteArrayList& userIds) const override
	{
		const QByteArray afterId = afterUserId;
		userIds.clear();
		const QMap<QByteArray, int> entries = audiences.value(contractId);
		for (auto iter = entries.constBegin(); iter != entries.constEnd() && userIds.size() < count; ++iter){
			const bool isRequired = iter.value() < 0 ? isAcceptanceRequired : iter.value() > 0;
			if (iter.key() > afterId && isRequired == isAsked && !answeredKeys.contains(contractId + '.' + iter.key())){
				userIds.append(iter.key());
			}
		}

		return isReadable;
	}

	virtual bool FilterBoundAudience(
				const QByteArray& contractId,
				bool isAcceptanceRequired,
				const QByteArrayList& userIds,
				QByteArrayList& boundUserIds) const override
	{
		const QByteArrayList askedIds = userIds;
		boundUserIds.clear();
		const QMap<QByteArray, int> entries = audiences.value(contractId);
		for (const QByteArray& userId : askedIds){
			if (!entries.contains(userId)){
				continue;
			}

			const QByteArray key = contractId + '.' + userId;
			const bool isRequired = entries.value(userId) < 0 ? isAcceptanceRequired : entries.value(userId) > 0;
			const bool isAccepted = answeredKeys.contains(key) && !declinedKeys.contains(key);
			if (isAccepted || (!isRequired && !answeredKeys.contains(key))){
				boundUserIds.append(userId);
			}
		}

		return isReadable;
	}

	virtual bool GetAudienceRevisions(const QByteArrayList& contractIds, QHash<QByteArray, qint64>& revisions) const override
	{
		revisions.clear();
		for (const QByteArray& contractId : contractIds){
			revisions.insert(contractId, audienceRevisions.value(contractId));
		}

		return isReadable;
	}

	virtual bool TouchAudience(const QByteArray& contractId) override
	{
		++audienceRevisions[contractId];

		return isReadable;
	}

	QSet<QByteArray> eligibleUserIds;
	// The users the organization created: the source S_CREATED_USERS puts them all
	QSet<QByteArray> createdUserIds;
	// For each contract its users, ordered by ID, with the need of the acceptance of their entries
	QMap<QByteArray, QMap<QByteArray, int>> audiences;
	// The contract and the user, as the ID of an answer
	QSet<QByteArray> answeredKeys;
	// The answers of answeredKeys that refused the contract
	QSet<QByteArray> declinedKeys;
	// The revisions of the lists: the answers make them grow
	QHash<QByteArray, qint64> audienceRevisions;
	QList<imtauth::ContractAudienceAddRequest> addRequests;
	// The number of the portions of users that are taken out before the next one fails; below 0 none fails
	int removableCount = -1;
	bool isReadable = true;
};


/**
	The connections of the users to the organizations, in memory: it keeps the connections it is asked to make;
	\c isWritable false fails them.
*/
class CTestUserTenantConnectionsComp: public icomp::CComponentBase, virtual public imtauth::IUserTenantConnections
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestUserTenantConnectionsComp);
		I_REGISTER_INTERFACE(imtauth::IUserTenantConnections);
	I_END_COMPONENT;

	// reimplemented (imtauth::IUserTenantConnections)
	virtual bool AddRequest(imtauth::UserConnectionRequest& /*request*/, bool& isDuplicate) override
	{
		isDuplicate = false;

		return false;
	}

	virtual bool GetRequest(const QByteArray& /*requestId*/, imtauth::UserConnectionRequest& /*request*/, bool& isFound) const override
	{
		isFound = false;

		return true;
	}

	virtual bool CloseRequest(const QByteArray& /*requestId*/, imtauth::UserConnectionRequest::Status /*status*/, const QByteArray& /*respondedByUserId*/, bool& isClosed) override
	{
		isClosed = false;

		return true;
	}

	virtual bool CountPendingRequests(const QByteArray& /*tenantId*/, const QByteArray& /*userId*/, imtauth::UserConnectionRequest::Direction /*direction*/, int& count) const override
	{
		count = 0;

		return true;
	}

	virtual bool ListRequests(const imtauth::UserConnectionRequestListRequest& /*request*/, imtauth::UserConnectionRequestPage& page) const override
	{
		page = imtauth::UserConnectionRequestPage();

		return true;
	}

	virtual bool Connect(const QByteArray& tenantId, const QByteArray& userId, imtauth::UserConnection::Channel channel, const QByteArray& connectedByUserId, bool& isNew) override
	{
		isNew = false;
		if (!isWritable){
			return false;
		}

		const QString connection = QString::fromLatin1(tenantId + " " + userId + " " + QByteArray::number(channel) + " " + connectedByUserId);
		isNew = !connections.contains(connection);
		if (isNew){
			connections.append(connection);
		}

		return true;
	}

	virtual bool Disconnect(const QByteArray& /*tenantId*/, const QByteArray& /*userId*/, bool& isRemoved) override
	{
		isRemoved = false;

		return true;
	}

	virtual bool FindConnection(const QByteArray& tenantId, const QByteArray& userId, bool& isConnected, imtauth::UserConnection::Channel& /*channel*/) const override
	{
		isConnected = knownConnections.contains(QString::fromLatin1(tenantId + " " + userId));

		return true;
	}

	virtual bool ListConnections(const imtauth::UserConnectionListRequest& /*request*/, imtauth::UserConnectionPage& page) const override
	{
		page = imtauth::UserConnectionPage();

		return true;
	}

	virtual bool FindUser(const QString& /*identifier*/, QByteArray& userId) const override
	{
		userId.clear();

		return true;
	}

	// "tenant user channel connectedBy" of each connection made
	QStringList connections;
	// "tenant user" of the connections that exist
	QSet<QString> knownConnections;
	bool isWritable = true;
};


/**
	The contracts of the users, in memory: it keeps the requests it gets and answers \c result.
*/
class CTestUserContractProviderComp: public icomp::CComponentBase, virtual public imtauth::IUserContractProvider
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestUserContractProviderComp);
		I_REGISTER_INTERFACE(imtauth::IUserContractProvider);
	I_END_COMPONENT;

	virtual bool ListUserContracts(const imtauth::UserContractListRequest& request, imtauth::UserContractPage& page) const override
	{
		requests.append(request);
		page = result;

		return isReadable;
	}

	mutable QList<imtauth::UserContractListRequest> requests;
	imtauth::UserContractPage result;
	bool isReadable = true;
};


/**
	The users of the groups as the database gives them: what the manager asks for is kept, the answers are the given ones.
*/
class CTestContractGroupMembersComp: public icomp::CComponentBase, virtual public imtauth::IContractGroupMembers
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestContractGroupMembersComp);
		I_REGISTER_INTERFACE(imtauth::IContractGroupMembers);
	I_END_COMPONENT;

	virtual bool ListMembers(const imtauth::ContractGroupMemberListRequest& request, imtauth::ContractGroupMemberPage& page) const override
	{
		scopes.append(request.scope);
		requests.append(request);
		page = listResult;

		return true;
	}

	virtual bool GetMembers(const imtauth::ContractGroupMemberScope& scope, imtauth::ContractGroupMemberEntries& members) const override
	{
		scopes.append(scope);
		members = entries;

		return true;
	}

	virtual bool FilterMembers(const imtauth::ContractGroupMemberScope& scope, const QByteArrayList& userIds, QByteArrayList& memberIds) const override
	{
		scopes.append(scope);
		memberIds.clear();
		for (const imtauth::ContractGroupMemberEntry& entry : entries){
			if (userIds.contains(entry.userId)){
				memberIds.append(entry.userId);
			}
		}

		return true;
	}

	virtual bool GetUnansweredMemberIds(const imtauth::ContractGroupMemberScope& scope, const QByteArray& afterUserId, int count, QByteArrayList& userIds) const override
	{
		scopes.append(scope);
		++unansweredReadCount;
		userIds.clear();
		for (const QByteArray& userId : unansweredIds){
			if (userId > afterUserId && userIds.size() < count){
				userIds.append(userId);
			}
		}

		return true;
	}

	mutable QList<imtauth::ContractGroupMemberScope> scopes;
	mutable QList<imtauth::ContractGroupMemberListRequest> requests;
	mutable int unansweredReadCount = 0;
	imtauth::ContractGroupMemberEntries entries;
	imtauth::ContractGroupMemberPage listResult;
	// Sorted, as the database gives them
	QByteArrayList unansweredIds;
};


/**
	The journals in the database: the pages it is asked for and the records looked for are kept, a page and a lookup
	answer as the test sets them.
*/
class CTestContractJournalComp: public icomp::CComponentBase, virtual public imtauth::IContractJournal
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestContractJournalComp);
		I_REGISTER_INTERFACE(imtauth::IContractJournal);
	I_END_COMPONENT;

	virtual bool ListEvents(const imtauth::ContractEventListRequest& request, imtauth::ContractEventPage& page) const override
	{
		requests.append(request);
		page = listResult;

		return true;
	}

	virtual bool FindEvent(
				const QByteArray& contractId,
				const QByteArray& tenantId,
				imtauth::IContractEventInfo::EventType eventType,
				const QByteArray& subjectId,
				bool& isFound) const override
	{
		lookups.append(contractId + '|' + tenantId + '|' + QByteArray::number(int(eventType)) + '|' + subjectId);
		isFound = foundSubjectIds.contains(subjectId);

		return isReadable;
	}

	mutable QList<imtauth::ContractEventListRequest> requests;
	mutable QByteArrayList lookups;
	imtauth::ContractEventPage listResult;
	QByteArrayList foundSubjectIds;
	bool isReadable = true;
};


/**
	The grants of the contracts as the database gives them: \c isReadable false fails the reading.
*/
class CTestContractGrantProviderComp: public icomp::CComponentBase, virtual public imtauth::IContractGrantProvider
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestContractGrantProviderComp);
		I_REGISTER_INTERFACE(imtauth::IContractGrantProvider);
	I_END_COMPONENT;

	virtual bool GetGrantsInForce(
				const QByteArrayList& granteeTenantIds,
				const QByteArrayList& /*groupIds*/,
				const QByteArray& grantorTenantId,
				const QByteArray& /*productId*/,
				imtauth::ContractGrants& grants) const override
	{
		grants.clear();
		for (const imtauth::ContractGrant& grant : stored){
			if (granteeTenantIds.contains(grant.granteeTenantId) && (grantorTenantId.isEmpty() || grant.grantorTenantId == grantorTenantId)){
				grants.append(grant);
			}
		}

		return isReadable;
	}

	imtauth::ContractGrants stored;
	bool isReadable = true;
};


/**
	The connections of the organizations in memory. Nobody has a connection code, and nobody asks for a connection.
*/
class CTestConnectionManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantConnectionRequestManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestConnectionManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantConnectionRequestManager);
	I_END_COMPONENT;

	// reimplemented (imtauth::ITenantConnectionRequestManager)
	virtual bool AreConnectionCodesEnabled() const override { return false; }
	virtual QString GetConnectionCode(const QByteArray& /*tenantId*/) override { return QString(); }
	virtual bool GetAllowConnectionsByCode(const QByteArray& /*tenantId*/) override { return false; }
	virtual QString RegenerateConnectionCode(const QByteArray& /*tenantId*/) override { return QString(); }
	virtual bool SetAllowConnectionsByCode(const QByteArray& /*tenantId*/, bool /*allow*/) override { return false; }
	virtual QByteArray FindTenantByConnectionCode(const QString& /*connectionCode*/) const override { return QByteArray(); }
	virtual QByteArray CreateConnectionRequest(const QByteArray&, const QString&, const QString& = QString(), QString* = nullptr) override { return QByteArray(); }
	virtual QByteArray CreateConnectionRequestToTenant(const QByteArray&, const QByteArray&, const QString& = QString(), QString* = nullptr) override { return QByteArray(); }
	virtual QByteArray ApproveConnectionRequest(const QByteArray& /*requestId*/, const QByteArray& /*approvingTenantId*/) override { return QByteArray(); }
	virtual bool RejectConnectionRequest(const QByteArray& /*requestId*/, const QByteArray& /*tenantId*/) override { return false; }
	virtual bool CancelConnectionRequest(const QByteArray& /*requestId*/, const QByteArray& /*tenantId*/) override { return false; }
	virtual QByteArrayList GetConnectionRequestIds(const QByteArray& /*tenantId*/) const override { return QByteArrayList(); }
	virtual bool GetConnectionRequest(const QByteArray& /*requestId*/, imtauth::TenantConnectionRequest& /*request*/) const override { return false; }
	virtual QByteArrayList GetConnectionIds(const QByteArray& /*tenantId*/) const override { return QByteArrayList(); }
	virtual QByteArrayList GetConnectedTenantIds(const QByteArray& /*tenantId*/) const override { return QByteArrayList(); }
	virtual bool GetConnection(const QByteArray& /*connectionId*/, imtauth::TenantConnection& /*connection*/) const override { return false; }
	virtual bool RemoveConnection(const QByteArray& /*connectionId*/, const QByteArray& /*tenantId*/) override { return false; }

	virtual bool AreConnected(const QByteArray& tenantId, const QByteArray& otherTenantId) const override
	{
		return connections.contains({qMin(tenantId, otherTenantId), qMax(tenantId, otherTenantId)});
	}

	virtual QByteArray EnsureConnection(const QByteArray& tenantId, const QByteArray& otherTenantId) override
	{
		if (tenantId == otherTenantId){
			return QByteArray();
		}

		if (onConnecting){
			const std::function<void()> callback = std::exchange(onConnecting, nullptr);
			callback();
		}

		QByteArray& connectionId = connections[{qMin(tenantId, otherTenantId), qMax(tenantId, otherTenantId)}];
		if (connectionId.isEmpty()){
			connectionId = NewId();
		}

		return connectionId;
	}

	QHash<QPair<QByteArray, QByteArray>, QByteArray> connections;
	/// Called once, before the next connection is made
	std::function<void()> onConnecting;
};


class CContractFixture

{
public:
	/**
		\param cacheSize	CacheSize of the manager; its default when 0.
		\param connectionManagerPtr	The connections of the organizations; the manager has none when not set.
	*/
	explicit CContractFixture(int cacheSize = 0, icomp::TSimSharedComponentPtr<CTestConnectionManagerComp>* connectionManagerPtr = nullptr)
	{
		users->InitComponent();
		groups->InitComponent();
		contracts->InitComponent();
		privateRecords->InitComponent();
		acceptances->InitComponent();
		events->InitComponent();
		snapshots->InitComponent();
		tenantCollection->InitComponent();
		partyRoles->InitComponent();
		organizationRoles->InitComponent();
		bindings->InitComponent();
		partner->SetRoleId("partnerRole");
		partner->SetName(QStringLiteral("Partner"));
		partner->InitComponent();
		roleCatalog->InsertMultiRef("SystemRoles", partner);
		roleCatalog->SetRef("RoleCollection", partyRoles);
		roleCatalog->SetFactory("RoleFactory", &partyRoleFactory);
		roleCatalog->InitComponent();
		roleCatalog->SetCollections(&partyRoles.GetImpl(), &organizationRoles.GetImpl(), &bindings.GetImpl());
		typeCollection->InitComponent();
		supply->SetTypeId("supply");
		supply->SetName(QStringLiteral("Supply"));
		supply->SetLinkScheme(imtauth::IContractTypeInfo::LS_STAR);
		supply->SetStarRoleId("partnerRole");
		supply->SetRoleSlots({{"partnerRole", 1, 1}});
		supply->InitComponent();
		typeCatalog->InsertMultiRef("SystemTypes", supply);
		typeCatalog->SetRef("TypeCollection", typeCollection);
		typeCatalog->SetFactory("TypeFactory", &typeFactory);
		typeCatalog->SetRef("PartyRoleCatalog", roleCatalog);
		typeCatalog->InitComponent();
		tenantManager->SetRef("TenantCollection", tenantCollection);
		tenantManager->SetFactory("TenantFactory", &tenantFactory);
		tenantManager->InitComponent();
		imtauth::CIdentifiableTenantInfo tenant;
		tenant.SetTenantId("11111111-1111-4111-8111-111111111111");
		tenant.SetTenantPermissions({"/Product/View", "/OtherProduct/Edit"});
		tenantCollection->AddObject("Tenant", tenant, "11111111-1111-4111-8111-111111111111");
		manager->SetRef("TenantManager", tenantManager);
		manager->SetRef("ContractCollection", contracts);
		manager->SetRef("PrivateInfoCollection", privateRecords);
		manager->SetRef("EventCollection", events);
		manager->SetRef("SnapshotCollection", snapshots);
		manager->SetRef("PartyRoleCatalog", roleCatalog);
		manager->SetRef("ContractTypeCatalog", typeCatalog);
		manager->SetRef("OrganizationRoleCollection", organizationRoles);
		manager->SetRef("TenantEntityBindingManager", bindings);
		manager->SetFactory("ContractFactory", &contractFactory);
		manager->SetFactory("EventFactory", &eventFactory);
		manager->SetFactory("PrivateInfoFactory", &privateFactory);
		manager->SetRef("AcceptanceCollection", acceptances);
		manager->SetFactory("AcceptanceFactory", &acceptanceFactory);
		if (cacheSize > 0){
			manager->SetIntAttr("CacheSize", cacheSize);
		}
		audience->InitComponent();
		manager->SetRef("ContractAudience", audience);
		connections->InitComponent();
		manager->SetRef("UserConnections", connections);
		manager->SetRef("UserCollection", users);
		manager->SetRef("GroupCollection", groups);
		userContracts->InitComponent();
		manager->SetRef("UserContractProvider", userContracts);
		groupMembers->InitComponent();
		manager->SetRef("ContractGroupMembers", groupMembers);
		manager->SetRef("MembershipManager", memberships.manager);
		journal->InitComponent();
		manager->SetRef("ContractJournal", journal);
		if (connectionManagerPtr != nullptr){
			manager->SetRef("ConnectionManager", *connectionManagerPtr);
		}
		manager->InitComponent();
	}

	/**
		A contract of the organization with a list of users, made by the manager.
	*/
	QByteArray CreateAudienceContract(const imtauth::ContractActor& actor, bool isAcceptanceRequired, QString& error)
	{
		imtauth::CContractInfo draft;
		draft.SetName(QStringLiteral("Terms of use"));
		draft.SetProductId(actor.productId);
		draft.SetPersonalAcceptanceRequired(isAcceptanceRequired);
		imtauth::IContractInfo::Party users;
		users.kind = imtauth::IContractInfo::PK_AUDIENCE;
		draft.SetParties({users});

		return manager->CreateContract(actor, draft, error);
	}

	/**
		The organization sends its contract with people and signs it: the contract is concluded.
	*/
	bool Conclude(const imtauth::ContractActor& actor, const QByteArray& contractId, QString& error)
	{
		if (!manager->SubmitContract(actor, contractId, manager->GetContract(contractId)->GetRevision(), error)){
			return false;
		}

		return manager->SignContract(actor, contractId, manager->GetContract(contractId)->GetRevision(), {}, error);
	}

	void AddSnapshot(const QByteArray& productId)
	{
		imtauth::CIdentifiableProductPermissionSnapshot snapshot;
		snapshot.SetProductId(productId);
		snapshot.SetTree(R"({"groups":[{"entries":[{"permissionId":"/Product/View"},{"permissionId":"/OtherProduct/Edit"}]}]})");
		snapshots->AddObject("ProductPermissionSnapshot", snapshot, NewId());
	}

	QByteArray Add(const QByteArray& productId, const QByteArray& partnerRoleId = QByteArray(), bool isNegotiated = false)
	{
		imtauth::CIdentifiableContractInfo contract;
		contract.SetContractId(NewId());
		contract.SetProductId(productId);
		contract.SetInitiatorTenantId("11111111-1111-4111-8111-111111111111");
		contract.SetRevision(1);
		imtauth::IContractInfo::Party owner;
		owner.tenantId = "11111111-1111-4111-8111-111111111111";
		imtauth::IContractInfo::Party partner;
		partner.tenantId = "partner";
		if (isNegotiated){
			contract.SetSubmittedAt(QDateTime::currentDateTimeUtc());
			owner.state = imtauth::IContractInfo::PS_REVIEWING;
			partner.state = imtauth::IContractInfo::PS_REVIEWING;
		}
		contract.SetParties({owner, partner});
		imtauth::IContractInfo::Link link;
		link.linkId = "link";
		link.tenantAId = "11111111-1111-4111-8111-111111111111";
		link.tenantBId = "partner";
		link.roleBId = partnerRoleId;
		contract.SetLinks({link});
		return contracts->AddObject("Contract", contract, contract.GetContractId());
	}

	/**
		The contract is concluded under the framework and signed: the parties are told of the permissions.
	*/
	void SignUnderFramework(const QByteArray& contractId, const QByteArray& frameworkId)
	{
		imtbase::IObjectCollection::DataPtr dataPtr;
		QVERIFY(contracts->GetObjectData(contractId, dataPtr));
		imtauth::IContractInfo* contractPtr = dynamic_cast<imtauth::IContractInfo*>(dataPtr.GetPtr());
		QVERIFY(contractPtr != nullptr);
		if (!frameworkId.isEmpty()){
			imtauth::IContractInfo::Reference reference;
			reference.contractId = frameworkId;
			reference.type = imtauth::IContractInfo::RT_FRAMEWORK;
			contractPtr->SetReferences({reference});
		}
		contractPtr->SetSubmittedAt(QDateTime::currentDateTimeUtc().addSecs(-60));
		contractPtr->SetSignedAt(QDateTime::currentDateTimeUtc().addSecs(-60));
		QVERIFY(contracts->SetObjectData(contractId, *contractPtr));
	}

	icomp::TSimSharedComponentPtr<CTestCollectionComp> contracts, privateRecords, events, snapshots, partyRoles, acceptances;
	// Followed by the synchronization of the templates
	icomp::TSimSharedComponentPtr<CTestModelCollectionComp> tenantCollection;
	// A system role of the parties: every organization sets its own template of it
	icomp::TSimSharedComponentPtr<imtauth::CPartyRoleInfoComp> partner;
	icomp::TSimComponentsFactory<imtauth::CPartyRoleInfoComp> partyRoleFactory;
	icomp::TSimSharedComponentPtr<CTestRoleCatalogComp> roleCatalog;
	// A system type of the contracts: every organization may set its own roles of the parties for it
	icomp::TSimSharedComponentPtr<imtauth::CContractTypeInfoComp> supply;
	icomp::TSimComponentsFactory<imtauth::CContractTypeInfoComp> typeFactory;
	icomp::TSimSharedComponentPtr<CTestCollectionComp> typeCollection;
	icomp::TSimSharedComponentPtr<imtauth::CContractTypeCatalogComp> typeCatalog;
	icomp::TSimSharedComponentPtr<CTestModelCollectionComp> organizationRoles;
	icomp::TSimSharedComponentPtr<CTestBindingManagerComp> bindings;
	icomp::TSimSharedComponentPtr<imtauth::CTenantManagerComp> tenantManager;
	icomp::TSimComponentsFactory<imtauth::CTenantInfoComp> tenantFactory;
	icomp::TSimComponentsFactory<imtauth::CContractInfoComp> contractFactory;
	icomp::TSimComponentsFactory<imtauth::CContractEventInfoComp> eventFactory;
	icomp::TSimComponentsFactory<imtauth::CContractPartyPrivateInfoComp> privateFactory;
	icomp::TSimComponentsFactory<imtauth::CContractMemberAcceptanceComp> acceptanceFactory;
	icomp::TSimSharedComponentPtr<CTestContractAudienceComp> audience;
	icomp::TSimSharedComponentPtr<CTestUserTenantConnectionsComp> connections;
	icomp::TSimSharedComponentPtr<CTestCollectionComp> users, groups;
	icomp::TSimSharedComponentPtr<CTestUserContractProviderComp> userContracts;
	icomp::TSimSharedComponentPtr<CTestContractGroupMembersComp> groupMembers;
	icomp::TSimSharedComponentPtr<CTestContractJournalComp> journal;
	CMembershipFixture memberships;
	icomp::TSimSharedComponentPtr<CTestContractManagerComp> manager;
};


/**
	The proposals of the users, in memory, as CUserContractProposalsComp keeps them. \c isWritable false fails the
	changes; \c isClosing false finds a proposal answered meanwhile; \c pendingCount forces the count.
*/
class CTestContractProposalsComp: public icomp::CComponentBase, virtual public imtauth::IUserContractProposals
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestContractProposalsComp);
		I_REGISTER_INTERFACE(imtauth::IUserContractProposals);
	I_END_COMPONENT;

	// reimplemented (imtauth::IUserContractProposals)
	virtual bool AddProposal(imtauth::UserContractProposal& proposal) override
	{
		if (!isWritable){
			return false;
		}

		proposal.proposalId = "proposal" + QByteArray::number(proposals.size() + 1);
		proposal.status = imtauth::UserContractProposal::S_PENDING;
		proposal.createdAt = QDateTime::currentDateTimeUtc();
		proposals.append(proposal);

		return true;
	}

	virtual bool GetProposal(const QByteArray& proposalId, imtauth::UserContractProposal& proposal, bool& isFound) const override
	{
		isFound = false;
		for (const imtauth::UserContractProposal& item : proposals){
			if (item.proposalId == proposalId){
				proposal = item;
				isFound = true;
			}
		}

		return true;
	}

	virtual bool CloseProposal(
				const QByteArray& proposalId,
				imtauth::UserContractProposal::Status status,
				const QByteArray& contractId,
				const QString& reason,
				const QByteArray& respondedByUserId,
				bool& isClosed) override
	{
		isClosed = false;
		if (!isWritable){
			return false;
		}

		for (imtauth::UserContractProposal& item : proposals){
			if (item.proposalId == proposalId && item.status == imtauth::UserContractProposal::S_PENDING && isClosing){
				item.status = status;
				item.contractId = contractId;
				item.reason = reason;
				item.respondedByUserId = respondedByUserId;
				isClosed = true;
			}
		}

		return true;
	}

	virtual bool CountPendingProposals(const QByteArray& userId, int& count) const override
	{
		count = 0;
		for (const imtauth::UserContractProposal& item : proposals){
			count += (item.userId == userId && item.status == imtauth::UserContractProposal::S_PENDING) ? 1 : 0;
		}

		if (pendingCount >= 0){
			count = pendingCount;
		}

		return true;
	}

	virtual bool ListProposals(const imtauth::UserContractProposalListRequest& request, imtauth::UserContractProposalPage& page) const override
	{
		listRequests.append(request);
		page = imtauth::UserContractProposalPage();
		for (imtauth::UserContractProposal item : proposals){
			const bool isOfSide = request.tenantId.isEmpty() ? item.userId == request.userId : item.tenantId == request.tenantId;
			if (isOfSide
						&& (request.productId.isEmpty() || item.productId == request.productId)
						&& (!request.isPendingOnly || item.status == imtauth::UserContractProposal::S_PENDING)){
				item.terms.clear();
				page.proposals.append(item);
			}
		}

		page.totalCount = int(page.proposals.size());

		return true;
	}

	const imtauth::UserContractProposal* Find(const QByteArray& proposalId) const
	{
		for (const imtauth::UserContractProposal& item : proposals){
			if (item.proposalId == proposalId){
				return &item;
			}
		}

		return nullptr;
	}

	QList<imtauth::UserContractProposal> proposals;
	mutable QList<imtauth::UserContractProposalListRequest> listRequests;
	int pendingCount = -1;
	bool isWritable = true;
	bool isClosing = true;
};


/**
	The members of the organization of the proposals and their permissions: Olga handles its contracts, Anna views them,
	Boris has no permission.
*/
class CTestProposalMembershipsComp: public icomp::CComponentBase, virtual public imtauth::ITenantMembershipManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestProposalMembershipsComp);
		I_REGISTER_INTERFACE(imtauth::ITenantMembershipManager);
	I_END_COMPONENT;

	QByteArray tenantId;
	QMap<QByteArray, QByteArrayList> permissionsOfMembers = {
		{"olga", {QByteArrayLiteral("/OrganizationManagement/Contracts/View"), QByteArrayLiteral("/OrganizationManagement/Contracts/Edit")}},
		{"anna", {QByteArrayLiteral("/OrganizationManagement/Contracts/View")}},
		{"boris", {}}};

	virtual MembershipIds GetMembershipsByTenant(const QByteArray& /*tenantId*/, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return {};
	}
	virtual MembershipIds GetMembershipsByUser(const QByteArray& /*userId*/, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return {};
	}
	virtual imtauth::ITenantMembershipUniquePtr GetMembership(const QByteArray& /*membershipId*/) const override { return {}; }
	virtual imtauth::ITenantMembershipUniquePtr FindMembership(const QByteArray& userId, const QByteArray& memberTenantId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		if (!IsMember(userId, memberTenantId)){
			return {};
		}

		imtauth::ITenantMembershipUniquePtr membershipPtr(new imtauth::CIdentifiableTenantMembership);
		membershipPtr->SetUserId(userId);
		membershipPtr->SetTenantId(memberTenantId);
		membershipPtr->SetActive(true);
		membershipPtr->SetOrganizationPermissions(permissionsOfMembers.value(userId));

		return membershipPtr;
	}
	virtual QByteArray AddMembership(const QByteArray& /*userId*/, const QByteArray& /*tenantId*/) override { return {}; }
	virtual bool RemoveMembership(const QByteArray& /*membershipId*/) override { return false; }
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
	virtual bool IsMember(const QByteArray& userId, const QByteArray& memberTenantId) const override
	{
		return memberTenantId == tenantId && permissionsOfMembers.contains(userId);
	}
};


class CTestContractProposalControllerComp: public imtauthgql::CContractProposalControllerComp
{
public:
	using imtauthgql::CContractProposalControllerComp::OnGetMyContractProposals;
	using imtauthgql::CContractProposalControllerComp::OnGetContractProposals;
	using imtauthgql::CContractProposalControllerComp::OnGetContractProposal;
	using imtauthgql::CContractProposalControllerComp::OnProposeContract;
	using imtauthgql::CContractProposalControllerComp::OnWithdrawContractProposal;
	using imtauthgql::CContractProposalControllerComp::OnAcceptContractProposal;
	using imtauthgql::CContractProposalControllerComp::OnDeclineContractProposal;
};


/**
	The proposals to the organization of the contract fixture: Eva is connected to it, Kira is not; its members are
	those of CTestProposalMembershipsComp. Every request is of the product ProLife unless another is given.
*/
class CProposalFixture
{
public:
	CProposalFixture()
	{
		contracts.audience->eligibleUserIds = {"eva", "boris"};
		contracts.connections->knownConnections = {QString::fromLatin1(s_tenantId + " eva")};
		proposals->InitComponent();
		memberships->tenantId = s_tenantId;
		memberships->InitComponent();

		controller->SetRef("ContractProposals", proposals);
		controller->SetRef("ContractManager", contracts.manager);
		controller->SetFactory("ContractFactory", &contracts.contractFactory);
		controller->SetRef("UserConnections", contracts.connections);
		controller->SetRef("TenantManager", contracts.tenantManager);
		controller->SetRef("MembershipManager", memberships);
		controller->InitComponent();
	}

	/// The request of the signed in user, nobody for an empty one, of the product
	template <typename Input>
	void SetupRequest(imtgql::CGqlRequest& request, const QByteArray& commandId, const Input& input, const QByteArray& userId, const QByteArray& productId)
	{
		imtgql::CGqlParamObject inputObject;
		QVERIFY(input.WriteToGraphQlObject(inputObject));

		request.SetCommandId(commandId);
		request.AddParam("input", inputObject);

		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetProductId(productId);
		if (!userId.isEmpty()){
			users[userId].SetId(userId);
			users[userId].SetName(QString::fromUtf8(userId));
			contextPtr->SetUserInfo(&users[userId]);
			contextPtr->SetUserId(userId);
		}

		request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));
	}

	/// The ID of the proposal, or the error
	QString Propose(
				const QByteArray& userId,
				const QString& name,
				const QString& terms = QStringLiteral("Terms"),
				const QString& message = QStringLiteral("Please"),
				const QByteArray& tenantId = s_tenantId,
				const QByteArray& productId = "ProLife")
	{
		sdl::V1_0::imtauth::CProposeContractInput input;
		input.tenantId = tenantId;
		input.name = name;
		input.terms = terms;
		input.message = message;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CProposeContractGqlRequest::GetCommandId(), input, userId, productId);

		QString errorMessage;
		const sdl::V1_0::imtauth::CContractProposalPayload payload = controller->OnProposeContract(
					sdl::V1_0::imtauth::CProposeContractGqlRequest(request, false), request, errorMessage);
		if (payload.errorMessage && !payload.errorMessage->isEmpty()){
			return *payload.errorMessage;
		}

		return payload.proposalId ? QString::fromUtf8(*payload.proposalId) : QStringLiteral("<none>");
	}

	/// "ok <contract>" or the error
	static QString Command(const sdl::V1_0::imtauth::CContractProposalCommandPayload& payload)
	{
		if (payload.errorMessage && !payload.errorMessage->isEmpty()){
			return *payload.errorMessage;
		}

		if (!(payload.success && *payload.success)){
			return QStringLiteral("<no success>");
		}

		return QStringLiteral("ok") + (payload.contractId && !payload.contractId->isEmpty() ? QStringLiteral(" ") + QString::fromUtf8(*payload.contractId) : QString());
	}

	QString Accept(const QByteArray& userId, const QByteArray& proposalId, const QByteArray& productId = "ProLife")
	{
		sdl::V1_0::imtauth::CAcceptContractProposalInput input;
		input.tenantId = s_tenantId;
		input.proposalId = proposalId;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CAcceptContractProposalGqlRequest::GetCommandId(), input, userId, productId);

		QString errorMessage;
		return Command(controller->OnAcceptContractProposal(sdl::V1_0::imtauth::CAcceptContractProposalGqlRequest(request, false), request, errorMessage));
	}

	QString Decline(const QByteArray& userId, const QByteArray& proposalId, const QString& reason = QString())
	{
		sdl::V1_0::imtauth::CDeclineContractProposalInput input;
		input.tenantId = s_tenantId;
		input.proposalId = proposalId;
		input.reason = reason;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CDeclineContractProposalGqlRequest::GetCommandId(), input, userId, "ProLife");

		QString errorMessage;
		return Command(controller->OnDeclineContractProposal(sdl::V1_0::imtauth::CDeclineContractProposalGqlRequest(request, false), request, errorMessage));
	}

	QString Withdraw(const QByteArray& userId, const QByteArray& proposalId)
	{
		sdl::V1_0::imtauth::CMyContractProposalInput input;
		input.proposalId = proposalId;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CWithdrawContractProposalGqlRequest::GetCommandId(), input, userId, "ProLife");

		QString errorMessage;
		return Command(controller->OnWithdrawContractProposal(sdl::V1_0::imtauth::CWithdrawContractProposalGqlRequest(request, false), request, errorMessage));
	}

	/// "<name>:<status>" of the proposals of the user, or the error
	QStringList MyProposals(const QByteArray& userId, int count = -1, bool isPendingOnly = false)
	{
		sdl::V1_0::imtauth::CGetMyContractProposalsInput input;
		if (count >= 0){
			input.count = count;
		}
		input.pendingOnly = isPendingOnly;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CGetMyContractProposalsGqlRequest::GetCommandId(), input, userId, "ProLife");

		QString errorMessage;
		return List(controller->OnGetMyContractProposals(sdl::V1_0::imtauth::CGetMyContractProposalsGqlRequest(request, false), request, errorMessage));
	}

	QStringList OrganizationProposals(const QByteArray& userId, const QByteArray& tenantId = s_tenantId)
	{
		sdl::V1_0::imtauth::CGetContractProposalsInput input;
		input.tenantId = tenantId;
		input.pendingOnly = true;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CGetContractProposalsGqlRequest::GetCommandId(), input, userId, "ProLife");

		QString errorMessage;
		return List(controller->OnGetContractProposals(sdl::V1_0::imtauth::CGetContractProposalsGqlRequest(request, false), request, errorMessage));
	}

	/// "<name>:<terms>" of one proposal, or the error
	QString Read(const QByteArray& userId, const QByteArray& proposalId, const QByteArray& tenantId = QByteArray())
	{
		sdl::V1_0::imtauth::CGetContractProposalInput input;
		input.proposalId = proposalId;
		if (!tenantId.isEmpty()){
			input.tenantId = tenantId;
		}

		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CGetContractProposalGqlRequest::GetCommandId(), input, userId, "ProLife");

		QString errorMessage;
		const sdl::V1_0::imtauth::CGetContractProposalPayload payload = controller->OnGetContractProposal(
					sdl::V1_0::imtauth::CGetContractProposalGqlRequest(request, false), request, errorMessage);
		if (payload.errorMessage && !payload.errorMessage->isEmpty()){
			return *payload.errorMessage;
		}

		return payload.proposal ? *payload.proposal->name + QLatin1Char(':') + *payload.proposal->terms : QStringLiteral("<none>");
	}

	static QStringList List(const sdl::V1_0::imtauth::CGetContractProposalsPayload& payload)
	{
		if (payload.errorMessage && !payload.errorMessage->isEmpty()){
			return {*payload.errorMessage};
		}

		static const QStringList statuses = {QStringLiteral("Pending"), QStringLiteral("Accepted"), QStringLiteral("Declined"), QStringLiteral("Withdrawn")};
		QStringList retVal;
		for (const auto& proposal : payload.proposals->ToList()){
			retVal << *proposal.name + QLatin1Char(':') + statuses.value(int(*proposal.status));
		}

		return retVal;
	}

	static inline const QByteArray s_tenantId = "11111111-1111-4111-8111-111111111111";

	CContractFixture contracts;
	icomp::TSimSharedComponentPtr<CTestContractProposalsComp> proposals;
	icomp::TSimSharedComponentPtr<CTestProposalMembershipsComp> memberships;
	icomp::TSimSharedComponentPtr<CTestContractProposalControllerComp> controller;
	QMap<QByteArray, imtauth::CUserInfo> users;
};


/**
	Keeps the events of the written audit messages.
*/
class CTestAuditLogComp:
			public icomp::CComponentBase,
			virtual public imtauth::IAuditLog
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestAuditLogComp);
		I_REGISTER_INTERFACE(imtauth::IAuditLog);
	I_END_COMPONENT;

	// reimplemented (imtauth::IAuditLog)
	virtual bool AddAuditMessage(const imtauth::IAuditMessage& message) override
	{
		eventIds.append(message.GetEventId());

		return true;
	}
	virtual bool GetAuditMessages(const Query&, int, int, AuditMessages&, int* = nullptr) const override { return false; }

	// reimplemented (ilog::IMessageConsumer)
	virtual bool IsMessageSupported(int = -1, int = -1, const istd::IInformationProvider* = nullptr) const override { return true; }
	virtual void AddMessage(const MessagePtr& messagePtr) override
	{
		const imtauth::IAuditMessage* auditMessagePtr = dynamic_cast<const imtauth::IAuditMessage*>(messagePtr.GetPtr());
		if (auditMessagePtr != nullptr){
			AddAuditMessage(*auditMessagePtr);
		}
	}

	QByteArrayList eventIds;
};


class CTestTenantManagerControllerComp: public imtauthgql::CTenantManagerControllerComp
{
public:
	using imtauthgql::CTenantManagerControllerComp::OnCreatePartnerTenant;
	using imtauthgql::CTenantManagerControllerComp::OnGetPartnerTenant;
	using imtauthgql::CTenantManagerControllerComp::OnSetPartnerTenantPermissions;
};


/**
	The organization that sets up partners, over the real managers. Its administrator may create organizations, make contracts
	and sign them; the owner of the partner may create organizations as well. The requests are sent from the organization given.
*/
class CPartnerFixture
{
public:
	struct Answer
	{
		QByteArray tenantId;
		QByteArray contractId;
		QString errorMessage;
	};

	CPartnerFixture()
		:contracts(0, &connectionManager)
	{
		connectionManager->InitComponent();
		contracts.tenantManager->SetTenantPermissions(s_tenantId, s_scope);
		AddUser(administratorId, QStringLiteral("Administrator"));
		AddUser(partnerOwnerId, QStringLiteral("Owner of the partner"));
		SetMember(administratorId, s_tenantId, {
					QByteArrayLiteral("/OrganizationManagement/Contracts/Edit"),
					QByteArrayLiteral("/OrganizationManagement/Contracts/Sign")});

		auditLog->InitComponent();
		ConfigureController(controller);
	}

	void ConfigureController(icomp::TSimSharedComponentPtr<CTestTenantManagerControllerComp>& handler)
	{
		handler->SetRef("TenantManager", contracts.tenantManager);
		handler->SetRef("MembershipManager", contracts.memberships.manager);
		handler->SetRef("UserCollection", contracts.users);
		handler->SetRef("TenantConnectionRequestManager", connectionManager);
		handler->SetRef("ContractManager", contracts.manager);
		handler->SetRef("AuditLog", auditLog);
		handler->InitComponent();
	}

	/**
		An organization stored by a request that was interrupted right after it: without a member, a contract and an entry in the log.
	*/
	QByteArray AddInterrupted(const QString& name)
	{
		return contracts.tenantManager->CreatePartnerTenant(
					NewId(),
					name,
					QString(),
					partnerOwnerId,
					s_tenantId,
					{QByteArrayLiteral("/Devices/View")});
	}

	imtauth::ContractActor GetActor(const QByteArray& userId, const QByteArray& tenantId) const
	{
		imtauth::ContractActor retVal;
		retVal.tenantId = tenantId;
		retVal.userId = userId;
		retVal.productId = s_productId;

		return retVal;
	}

	/**
		An offer of the organization to the partner, sent and not signed.
		\param otherPartnerId - Another partner that is a party too.
	*/
	QByteArray SendOffer(const QByteArray& partnerTenantId, const QByteArray& otherPartnerId = QByteArray())
	{
		const imtauth::ContractActor actor = GetActor(administratorId, s_tenantId);
		connectionManager->EnsureConnection(s_tenantId, partnerTenantId);

		imtauth::IContractInfo::Party ownParty;
		ownParty.tenantId = s_tenantId;
		ownParty.roleId = QByteArrayLiteral("partnerRole");
		imtauth::IContractInfo::Party partnerParty;
		partnerParty.tenantId = partnerTenantId;
		partnerParty.roleId = QByteArrayLiteral("partnerRole");
		imtauth::IContractInfo::Link link;
		link.tenantAId = s_tenantId;
		link.tenantBId = partnerTenantId;

		imtauth::CContractInfo draft;
		draft.SetName(QStringLiteral("Offer"));
		draft.SetParties({ownParty, partnerParty});
		draft.SetLinks({link});
		if (!otherPartnerId.isEmpty()){
			connectionManager->EnsureConnection(s_tenantId, otherPartnerId);

			imtauth::IContractInfo::Party otherParty = partnerParty;
			otherParty.tenantId = otherPartnerId;
			imtauth::IContractInfo::Link otherLink = link;
			otherLink.tenantBId = otherPartnerId;
			draft.SetParties({ownParty, partnerParty, otherParty});
			draft.SetLinks({link, otherLink});
		}

		QString error;
		const QByteArray contractId = contracts.manager->CreateContract(actor, draft, error);
		const imtauth::IContractInfoUniquePtr contractPtr = contracts.manager->GetContract(contractId);
		if (!contractPtr.IsValid() || !contracts.manager->SubmitContract(actor, contractId, contractPtr->GetRevision(), error)){
			return QByteArray();
		}

		return contractId;
	}

	/**
		The offer is signed by the organization and by its partners.
	*/
	void SignOffer(const QByteArray& contractId, const QByteArrayList& partnerTenantIds)
	{
		const imtauth::IContractInfoUniquePtr contractPtr = contracts.manager->GetContract(contractId);
		QVERIFY(contractPtr.IsValid());

		QString error;
		QVERIFY2(contracts.manager->SignContract(GetActor(administratorId, s_tenantId), contractId, contractPtr->GetRevision(), {}, error), qPrintable(error));
		for (const QByteArray& partnerTenantId : partnerTenantIds){
			QVERIFY2(contracts.manager->SignContract(GetActor(partnerOwnerId, partnerTenantId), contractId, contractPtr->GetRevision(), {}, error), qPrintable(error));
		}
	}

	void AddUser(const QByteArray& userId, const QString& name)
	{
		imtauth::CIdentifiableUserInfo user;
		user.SetId(userId);
		user.SetName(name);
		QVERIFY(!contracts.users->AddObject("User", user, userId).isEmpty());

		users[userId].SetId(userId);
		users[userId].SetName(name);
		users[userId].SetLocalPermissions(s_productId, {imtauth::s_addOrganizationPermission});
	}

	void SetMember(const QByteArray& userId, const QByteArray& tenantId, const QByteArrayList& organizationPermissions)
	{
		imtauth::ITenantMembershipManager& manager = contracts.memberships.Manager();
		const imtauth::ITenantMembershipUniquePtr membershipPtr = manager.FindMembership(userId, tenantId);
		const QByteArray membershipId = membershipPtr.IsValid() ? membershipPtr->GetMembershipId() : manager.AddMembership(userId, tenantId);
		QVERIFY(manager.UpdateMembershipOrganizationPermissions(membershipId, organizationPermissions));
	}

	template <typename Input>
	void SetupRequest(
				imtgql::CGqlRequest& request,
				const QByteArray& commandId,
				const Input& input,
				const QByteArray& userId,
				const QByteArray& tenantId)
	{
		imtgql::CGqlParamObject inputObject;
		QVERIFY(input.WriteToGraphQlObject(inputObject));

		request.SetCommandId(commandId);
		request.AddParam("input", inputObject);

		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetProductId(s_productId);
		contextPtr->SetUserInfo(&users[userId]);
		contextPtr->SetUserId(userId);
		contextPtr->SetTenantId(tenantId);
		contextPtr->SetTenantPermissions(contracts.tenantManager->GetTenantPermissions(tenantId));

		request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));
	}

	sdl::V1_0::imtauth::CCreatePartnerTenantInput MakeInput(const QString& name, const QByteArrayList& permissions, const QByteArray& tenantId = QByteArray()) const
	{
		sdl::V1_0::imtauth::CCreatePartnerTenantInput retVal;
		if (!tenantId.isEmpty()){
			retVal.tenantId = tenantId;
		}

		retVal.name = name;
		retVal.ownerId = partnerOwnerId;
		retVal.tenantPermissions.Emplace().FromList(permissions);
		retVal.roleId = QByteArrayLiteral("partnerRole");
		retVal.partnerRoleId = QByteArrayLiteral("partnerRole");

		return retVal;
	}

	Answer Create(const sdl::V1_0::imtauth::CCreatePartnerTenantInput& input, const QByteArray& userId, const QByteArray& tenantId = s_tenantId, CTestTenantManagerControllerComp* handlerPtr = nullptr)
	{
		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CCreatePartnerTenantGqlRequest::GetCommandId(), input, userId, tenantId);

		QString errorMessage;
		CTestTenantManagerControllerComp& handler = handlerPtr != nullptr ? *handlerPtr : controller.GetImpl();
		const sdl::V1_0::imtauth::CCreatePartnerTenantPayload payload = handler.OnCreatePartnerTenant(
					sdl::V1_0::imtauth::CCreatePartnerTenantGqlRequest(request, false),
					request,
					errorMessage);

		return {
					payload.tenantId.value_or(QByteArray()),
					payload.contractId.value_or(QByteArray()),
					payload.errorMessage.value_or(QString())};
	}

	/**
		The error of the command, empty when the scope was changed.
	*/
	QString SetPermissions(
				const QByteArray& partnerTenantId,
				const QByteArrayList& permissions,
				const QByteArray& userId,
				const QByteArray& tenantId = s_tenantId)
	{
		sdl::V1_0::imtauth::CSetPartnerTenantPermissionsInput input;
		input.tenantId = partnerTenantId;
		input.tenantPermissions.Emplace().FromList(permissions);

		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CSetPartnerTenantPermissionsGqlRequest::GetCommandId(), input, userId, tenantId);

		QString errorMessage;
		const sdl::V1_0::imtauth::CSetPartnerTenantPermissionsPayload payload = controller->OnSetPartnerTenantPermissions(
					sdl::V1_0::imtauth::CSetPartnerTenantPermissionsGqlRequest(request, false),
					request,
					errorMessage);
		if (payload.errorMessage && !payload.errorMessage->isEmpty()){
			return *payload.errorMessage;
		}

		return payload.success.value_or(false) ? QString() : QStringLiteral("<no success>");
	}

	sdl::V1_0::imtauth::CGetPartnerTenantPayload Get(const QByteArray& partnerTenantId, const QByteArray& userId, const QByteArray& tenantId = s_tenantId)
	{
		sdl::V1_0::imtauth::CGetPartnerTenantInput input;
		input.tenantId = partnerTenantId;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CGetPartnerTenantGqlRequest::GetCommandId(), input, userId, tenantId);

		QString errorMessage;
		return controller->OnGetPartnerTenant(sdl::V1_0::imtauth::CGetPartnerTenantGqlRequest(request, false), request, errorMessage);
	}

	int CountTenants() const
	{
		return contracts.tenantCollection.GetImpl().GetElementsCount();
	}

	static inline const QByteArray s_tenantId = "11111111-1111-4111-8111-111111111111";
	static inline const QByteArray s_productId = "ProLife";
	static inline const QByteArrayList s_scope = {"/OrganizationManagement/Add", "/Devices/View", "/Devices/Edit"};

	const QByteArray administratorId = NewId();
	const QByteArray partnerOwnerId = NewId();
	icomp::TSimSharedComponentPtr<CTestConnectionManagerComp> connectionManager;
	CContractFixture contracts;
	icomp::TSimSharedComponentPtr<CTestAuditLogComp> auditLog;
	icomp::TSimSharedComponentPtr<CTestTenantManagerControllerComp> controller;
	QMap<QByteArray, imtauth::CUserInfo> users;
};


/**
	The notifications sent and withdrawn, in memory.
*/
class CTestNotificationSenderComp: public icomp::CComponentBase, virtual public imtnotify::INotificationSender
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestNotificationSenderComp);
		I_REGISTER_INTERFACE(imtnotify::INotificationSender);
	I_END_COMPONENT;

	/**
		The users who received a message of the type, in their order; the list is emptied.
	*/
	QByteArrayList TakeRecipients(const QByteArray& typeId)
	{
		QByteArrayList retVal;
		QList<QPair<QByteArray, QByteArrayList>> others;
		for (const QPair<QByteArray, QByteArrayList>& sent : std::as_const(m_sent)){
			if (sent.first == typeId){
				retVal += sent.second;
			}
			else{
				others.append(sent);
			}
		}

		m_sent = others;

		return retVal;
	}

	// reimplemented (imtnotify::INotificationSender)
	virtual bool Send(const Audience& audience, const Message& message) override
	{
		m_sent.append({message.typeId, audience.userIds});
		subjectTypes.insert(message.typeId, message.subject.typeId);
		tenantIds.insert(message.typeId, audience.tenantId);
		groupKeys.insert(message.typeId, message.groupKey);

		return true;
	}

	virtual bool Withdraw(const Audience& audience, const QByteArray& groupKey) override
	{
		withdrawn.append({audience.tenantId + '|' + groupKey, audience.userIds});

		return true;
	}

	virtual bool WithdrawExcept(const Audience& retained, const QByteArray& key) override
	{
		retainedByKey.insert(retained.tenantId + '|' + key, Sorted(retained.userIds));

		return true;
	}

	// The group keys withdrawn as "tenant|key", with their users
	QList<QPair<QByteArray, QByteArrayList>> withdrawn;
	// The users kept by the last pruning of each group, as "tenant|key"
	QMap<QByteArray, QByteArrayList> retainedByKey;
	// The type of the subject of the last message of each type
	QMap<QByteArray, QByteArray> subjectTypes;
	// The inbox of the last message of each type: an organization, or empty for the personal one
	QMap<QByteArray, QByteArray> tenantIds;
	// The group key of the last message of each type
	QMap<QByteArray, QByteArray> groupKeys;

private:
	QList<QPair<QByteArray, QByteArrayList>> m_sent;
};


/**
	The user IDs of the offers of the terms among the events, in their order.
*/
QStringList OfferedUserIds(const QList<QVariantMap>& events)
{
	QStringList retVal;
	for (const QVariantMap& event : events){
		if (event.value(imtauth::TenantEvent::s_type).toString() == imtauth::TenantEvent::s_contractTermsOffered){
			retVal += event.value(imtauth::TenantEvent::s_userIds).toStringList();
		}
	}

	return retVal;
}


/**
	The types of the stored journal entries of the contract about its list of users, sorted.
*/
QList<int> AudienceJournalTypes(const imtbase::IObjectCollection& events, const QByteArray& contractId)
{
	QList<int> retVal;
	for (const QByteArray& eventId : events.GetElementIds()){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const imtauth::IContractEventInfo* eventPtr = events.GetObjectData(eventId, dataPtr)
					? dynamic_cast<const imtauth::IContractEventInfo*>(dataPtr.GetPtr())
					: nullptr;
		if (eventPtr != nullptr && eventPtr->GetContractId() == contractId
					&& (eventPtr->GetEventType() == imtauth::IContractEventInfo::ET_AUDIENCE_ADDED
								|| eventPtr->GetEventType() == imtauth::IContractEventInfo::ET_AUDIENCE_REMOVED)){
			retVal.append(int(eventPtr->GetEventType()));
		}
	}

	std::sort(retVal.begin(), retVal.end());

	return retVal;
}
}

void COrganizationLookupTest::testContracts_ForeignProductCommandsAreUnavailable()
{
	CContractFixture fixture;
	const QByteArray contractId = fixture.Add("ProLife");
	const imtauth::ContractActor actor = {"11111111-1111-4111-8111-111111111111", "user", QStringLiteral("User"), "Puma"};
	imtauth::IContractInfo::Allocation allocation;
	allocation.granteeTenantId = "partner";
	allocation.permissionIds = {"/Product/View"};
	imtauth::IContractInfo::Attachment attachment;
	attachment.attachmentId = "file";
	attachment.fileName = QStringLiteral("file.txt");
	using Command = std::function<bool(const QByteArray&, QString&)>;
	const QList<Command> commands = {
		[&](const QByteArray& id, QString& e){ imtauth::CContractInfo draft; draft.SetContractId(id); return fixture.manager->UpdateContract(actor, draft, 1, e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->RemoveContract(actor, id, e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->AddPartyByCode(actor, id, 1, "code", QByteArray(), e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->SubmitContract(actor, id, 1, e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->CancelContract(actor, id, QStringLiteral("Reason"), e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->RequestChanges(actor, id, 1, QStringLiteral("Reason"), e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->ApproveContract(actor, id, 1, e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->SignContract(actor, id, 1, {}, e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->DeclineContract(actor, id, QStringLiteral("Reason"), e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->GiveNotice(actor, id, QStringLiteral("Reason"), true, e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->RevokeNotice(actor, id, e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->GiveNonRenewalNotice(actor, id, e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->GiveAllocation(actor, id, allocation, e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->WithdrawAllocation(actor, id, "allocation", e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->SetPrivateInfo(actor, id, {}, e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->SetAllocationGroups(actor, id, "allocation", {}, e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->SetDocumentDistribution(actor, id, imtauth::IDocumentShareInfo::DDM_ALL_MEMBERS, {}, e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->AddAttachment(actor, id, attachment, true, e); },
		[&](const QByteArray& id, QString& e){ return fixture.manager->AddAttachment(actor, id, attachment, false, e); }
	};
	for (const Command& command : commands){
		QString foreignError, missingError;
		QVERIFY(!command(contractId, foreignError));
		QVERIFY(!command(NewId(), missingError));
		QCOMPARE(foreignError, missingError);
	}
	QCOMPARE(fixture.manager->GetContract(contractId)->GetRevision(), 1);
	QVERIFY(fixture.privateRecords->GetElementIds().isEmpty());
	QVERIFY(fixture.events->GetElementIds().isEmpty());
}

void COrganizationLookupTest::testContracts_SelectionAndCacheAreProductScoped()
{
	for (bool filtered : {true, false}){
		CContractFixture fixture;
		const QByteArray p = fixture.Add("ProLife");
		const QByteArray q = fixture.Add("Puma");
		fixture.contracts->SetFilterSupported(filtered);
		bool isRead = false;
		const auto prolife = fixture.manager->GetContractsOfParty("11111111-1111-4111-8111-111111111111", "ProLife", &isRead);
		QVERIFY(isRead);
		QCOMPARE(prolife.size(), 1);
		QCOMPARE(prolife.first()->GetContractId(), p);
		const auto puma = fixture.manager->GetContractsOfParty("11111111-1111-4111-8111-111111111111", "Puma", &isRead);
		QVERIFY(isRead);
		QCOMPARE(puma.size(), 1);
		QCOMPARE(puma.first()->GetContractId(), q);
		QString error;
		QVERIFY(fixture.manager->RemoveContract({"11111111-1111-4111-8111-111111111111", "user", {}, "ProLife"}, p, error));
		QVERIFY(fixture.manager->GetContractsOfParty("11111111-1111-4111-8111-111111111111", "ProLife").isEmpty());
		QCOMPARE(fixture.manager->GetContractsOfParty("11111111-1111-4111-8111-111111111111", "Puma").size(), 1);
	}
}


void COrganizationLookupTest::testContracts_ListShowsOnlyTheContractsOfTheOrganization()
{
	// A collection that ignores the list filter gives every contract
	CContractFixture fixture;
	fixture.contracts->SetFilterSupported(false);
	const QByteArray own = fixture.Add("ProLife");

	auto addOther = [&fixture](const QByteArray& initiatorId, const QByteArray& otherId, bool isSent){
		imtauth::CIdentifiableContractInfo contract;
		contract.SetContractId(NewId());
		contract.SetProductId("ProLife");
		contract.SetInitiatorTenantId(initiatorId);
		contract.SetRevision(1);
		if (isSent){
			contract.SetSubmittedAt(QDateTime::currentDateTimeUtc());
		}
		imtauth::IContractInfo::Party initiator;
		initiator.tenantId = initiatorId;
		imtauth::IContractInfo::Party other;
		other.tenantId = otherId;
		contract.SetParties({initiator, other});

		return fixture.contracts->AddObject("Contract", contract, contract.GetContractId());
	};

	const QByteArray received = addOther("partner", QByteArrayLiteral("11111111-1111-4111-8111-111111111111"), true);
	addOther("partner", QByteArrayLiteral("11111111-1111-4111-8111-111111111111"), false);
	addOther("partner", "stranger", true);

	imtauth::ContractListRequest request;
	request.tenantId = QByteArrayLiteral("11111111-1111-4111-8111-111111111111");
	request.includeOrganization = true;
	imtauth::ContractListPage page;
	QVERIFY(fixture.manager->ListContracts(request, page));

	QByteArrayList contractIds;
	for (const imtauth::IContractInfoSharedPtr& contractPtr : std::as_const(page.contracts)){
		contractIds.append(contractPtr->GetContractId());
	}
	std::sort(contractIds.begin(), contractIds.end());
	QByteArrayList expectedIds = {own, received};
	std::sort(expectedIds.begin(), expectedIds.end());

	// Neither the contract of two others nor the draft of the partner it was not sent yet
	QCOMPARE(contractIds, expectedIds);
}


namespace
{


const QByteArray s_cacheTenantId = "11111111-1111-4111-8111-111111111111";


QByteArray AddPrivateRecord(CContractFixture& fixture, const QByteArray& contractId)
{
	imtauth::CIdentifiableContractPartyPrivateInfo record;
	record.SetContractId(contractId);
	record.SetTenantId(s_cacheTenantId);

	return fixture.privateRecords->AddObject("ContractPartyPrivateInfo", record, contractId + '.' + s_cacheTenantId);
}


QByteArray AddAnswer(CContractFixture& fixture, const QByteArray& contractId, const QByteArray& userId)
{
	imtauth::CIdentifiableContractMemberAcceptance answer;
	answer.SetContractId(contractId);
	answer.SetUserId(userId);
	answer.SetAccepted(true);

	return fixture.acceptances->AddObject("ContractMemberAcceptance", answer, contractId + '.' + userId);
}


/**
	Reads the contract, the record of the organization in it and the answer of the user to it; the loads of the three collections after.
*/
QList<int> ReadAll(CContractFixture& fixture, const QByteArray& contractId, const QByteArray& userId)
{
	const bool isRead = fixture.manager->GetContract(contractId).IsValid()
				&& fixture.manager->GetPrivateInfo(contractId, s_cacheTenantId).IsValid()
				&& fixture.manager->GetMemberAcceptance(contractId, userId).IsValid();

	return {isRead ? 1 : 0, fixture.contracts->GetLoadCount(), fixture.privateRecords->GetLoadCount(), fixture.acceptances->GetLoadCount()};
}


}


void COrganizationLookupTest::testContracts_TheCachesKeepTheirSize()
{
	// More than a small default of a cache would keep
	CContractFixture fixture;
	QByteArrayList contractIds;
	for (int i = 0; i < 150; ++i){
		contractIds << fixture.Add("ProLife");
		AddPrivateRecord(fixture, contractIds.last());
		AddAnswer(fixture, contractIds.last(), "user");
	}

	for (const QByteArray& contractId : std::as_const(contractIds)){
		QCOMPARE(ReadAll(fixture, contractId, "user").first(), 1);
	}

	fixture.contracts->ResetLoadCount();
	fixture.privateRecords->ResetLoadCount();
	fixture.acceptances->ResetLoadCount();
	for (const QByteArray& contractId : std::as_const(contractIds)){
		QCOMPARE(ReadAll(fixture, contractId, "user"), QList<int>({1, 0, 0, 0}));
	}

	// The list of the contracts of an organization is kept as well
	const int selectionCount = fixture.contracts->GetUnfilteredSelectionCount();
	QCOMPARE(fixture.manager->GetContractsOfParty(s_cacheTenantId, "ProLife").size(), 150);
	QCOMPARE(fixture.manager->GetContractsOfParty(s_cacheTenantId, "ProLife").size(), 150);
	QCOMPARE(fixture.contracts->GetUnfilteredSelectionCount(), selectionCount + 1);
	QCOMPARE(fixture.contracts->GetLoadCount(), 0);
}


void COrganizationLookupTest::testContracts_TheCachesAreBounded()
{
	CContractFixture fixture(2);
	QByteArrayList contractIds;
	for (int i = 0; i < 3; ++i){
		contractIds << fixture.Add("ProLife");
		AddPrivateRecord(fixture, contractIds.last());
		AddAnswer(fixture, contractIds.last(), "user");
	}

	const QByteArray first = contractIds[0];
	const QByteArray second = contractIds[1];
	const QByteArray third = contractIds[2];

	// Read once, then kept
	QCOMPARE(ReadAll(fixture, first, "user"), QList<int>({1, 1, 1, 1}));
	QCOMPARE(ReadAll(fixture, second, "user"), QList<int>({1, 2, 2, 2}));
	QCOMPARE(ReadAll(fixture, first, "user"), QList<int>({1, 2, 2, 2}));

	// The third pushes out the least recently used, the second
	QCOMPARE(ReadAll(fixture, third, "user"), QList<int>({1, 3, 3, 3}));
	QCOMPARE(ReadAll(fixture, first, "user"), QList<int>({1, 3, 3, 3}));
	QCOMPARE(ReadAll(fixture, second, "user"), QList<int>({1, 4, 4, 4}));

	// The list of the contracts of an organization costs as many as its contracts: up to 100 per entry of the cache
	const int selectionCount = fixture.contracts->GetUnfilteredSelectionCount();
	QCOMPARE(fixture.manager->GetContractsOfParty(s_cacheTenantId, "ProLife").size(), 3);
	QCOMPARE(fixture.manager->GetContractsOfParty(s_cacheTenantId, "ProLife").size(), 3);
	QCOMPARE(fixture.contracts->GetUnfilteredSelectionCount(), selectionCount + 1);

	for (int i = 0; i < 201; ++i){
		fixture.Add("Puma");
	}

	const int pumaSelectionCount = fixture.contracts->GetUnfilteredSelectionCount();
	QCOMPARE(fixture.manager->GetContractsOfParty(s_cacheTenantId, "Puma").size(), 201);
	QCOMPARE(fixture.manager->GetContractsOfParty(s_cacheTenantId, "Puma").size(), 201);
	QCOMPARE(fixture.contracts->GetUnfilteredSelectionCount(), pumaSelectionCount + 2);
}


void COrganizationLookupTest::testContracts_AnAnswerIsLookedForByItsUser()
{
	const QByteArray answered = "22222222-2222-4222-8222-222222222222";
	const QByteArray silent = "33333333-3333-4333-8333-333333333333";

	// A collection of another kind ignores the filters and gives every answer to the contract
	for (bool filtered : {true, false}){
		CContractFixture fixture;
		const QByteArray contractId = fixture.Add("ProLife");
		AddAnswer(fixture, contractId, answered);
		fixture.acceptances->SetFilterSupported(filtered);

		bool isRead = false;
		const imtauth::IContractMemberAcceptanceUniquePtr answerPtr = fixture.manager->GetMemberAcceptance(contractId, answered, &isRead);
		QVERIFY(isRead);
		QVERIFY(answerPtr.IsValid());
		QVERIFY(answerPtr->IsAccepted());
		QVERIFY(fixture.acceptances->GetRequestedFilterValues().isEmpty());

		isRead = false;
		QVERIFY(!fixture.manager->GetMemberAcceptance(contractId, silent, &isRead).IsValid());
		QVERIFY(isRead);

		// Only the answer of this user is looked for, not every answer to the contract
		QCOMPARE(fixture.acceptances->GetRequestedFilterValues(), QStringList({QString::fromUtf8(contractId), QString::fromUtf8(silent)}));
		QVERIFY(fixture.acceptances->GetUnknownFieldIds().isEmpty());

		// No answer is kept as well
		isRead = false;
		QVERIFY(!fixture.manager->GetMemberAcceptance(contractId, silent, &isRead).IsValid());
		QVERIFY(isRead);
		QCOMPARE(fixture.acceptances->GetRequestedFilterValues().size(), 2);
	}
}


void COrganizationLookupTest::testContracts_ProductIsFixedByActor()
{
	CContractFixture fixture;
	const imtauth::ContractActor actor = {"11111111-1111-4111-8111-111111111111", "user", {}, "ProLife"};
	imtauth::CContractInfo draft;
	draft.SetName(QStringLiteral("Fixed product"));
	draft.SetProductId("Puma");
	QString error;
	const QByteArray id = fixture.manager->CreateContract(actor, draft, error);
	QVERIFY2(!id.isEmpty(), qPrintable(error));
	QCOMPARE(fixture.manager->GetContract(id)->GetProductId(), QByteArray("ProLife"));
	draft.SetContractId(id);
	draft.SetName(QStringLiteral("Updated"));
	QVERIFY2(fixture.manager->UpdateContract(actor, draft, 1, error), qPrintable(error));
	QCOMPARE(fixture.manager->GetContract(id)->GetProductId(), QByteArray("ProLife"));
}

void COrganizationLookupTest::testContracts_DocumentDistributionOfAParty()
{
	CContractFixture fixture;
	const QByteArray id = fixture.Add("ProLife");
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};

	QString error;
	QVERIFY2(fixture.manager->SetDocumentDistribution(actor, id, imtauth::IDocumentShareInfo::DDM_ALL_MEMBERS, {}, error), qPrintable(error));
	QCOMPARE(fixture.manager->GetPrivateInfo(id, tenantId)->GetDocumentDistributionMode(), int(imtauth::IDocumentShareInfo::DDM_ALL_MEMBERS));
	QCOMPARE(fixture.events->GetElementIds().size(), 1);

	// Giving the documents to no group is giving them to the distributors only; the same decision again changes nothing
	QVERIFY2(fixture.manager->SetDocumentDistribution(actor, id, imtauth::IDocumentShareInfo::DDM_GROUPS, {}, error), qPrintable(error));
	QCOMPARE(fixture.manager->GetPrivateInfo(id, tenantId)->GetDocumentDistributionMode(), int(imtauth::IDocumentShareInfo::DDM_UNDISTRIBUTED));
	QVERIFY2(fixture.manager->SetDocumentDistribution(actor, id, imtauth::IDocumentShareInfo::DDM_UNDISTRIBUTED, {}, error), qPrintable(error));
	QCOMPARE(fixture.events->GetElementIds().size(), 2);

	// Taken back, the product decides; the decision for the contract cannot follow itself
	QVERIFY2(fixture.manager->SetDocumentDistribution(actor, id, -1, {}, error), qPrintable(error));
	QCOMPARE(fixture.manager->GetPrivateInfo(id, tenantId)->GetDocumentDistributionMode(), -1);
	QVERIFY(!fixture.manager->SetDocumentDistribution(actor, id, imtauth::IDocumentShareInfo::DDM_CONTRACT_DEFAULT, {}, error));

	// An organization that is not a party decides nothing
	QVERIFY(!fixture.manager->SetDocumentDistribution({"stranger", "user", {}, "ProLife"}, id, imtauth::IDocumentShareInfo::DDM_ALL_MEMBERS, {}, error));
}

void COrganizationLookupTest::testContracts_PermissionsMustBelongToProduct()
{
	CContractFixture fixture;
	const QByteArray id = fixture.Add("ProLife");
	imtauth::CIdentifiableProductPermissionSnapshot snapshot;
	snapshot.SetProductId("ProLife");
	snapshot.SetTree(R"({"groups":[{"entries":[{"permissionId":"/Product/View"}]}]})");
	QVERIFY(!fixture.snapshots->AddObject("ProductPermissionSnapshot", snapshot, NewId()).isEmpty());
	imtauth::IContractInfo::Allocation allocation;
	allocation.granteeTenantId = "partner";
	allocation.permissionIds = {"/OtherProduct/Edit"};
	QString error;
	QVERIFY(!fixture.manager->GiveAllocation({"11111111-1111-4111-8111-111111111111", "user", {}, "ProLife"}, id, allocation, error));
	QCOMPARE(error, QStringLiteral("The permission is not part of the contract product"));
	QVERIFY(fixture.manager->GetContract(id)->GetAllocations().isEmpty());
	allocation.permissionIds = {"/Product/View"};
	QVERIFY2(fixture.manager->GiveAllocation({"11111111-1111-4111-8111-111111111111", "user", {}, "ProLife"}, id, allocation, error), qPrintable(error));
	QCOMPARE(fixture.manager->GetContract(id)->GetAllocations().size(), 1);
}


void COrganizationLookupTest::testContracts_TemplateGivenToManyFollowsTheRole()
{
	CContractFixture fixture;
	fixture.AddSnapshot("ProLife");
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	fixture.roleCatalog->Put("subscriber", tenantId, "ProLife", {"/Product/View"}, false);
	fixture.roleCatalog->Put("foreign", "other", "ProLife", {"/Product/View"}, false);
	const QByteArray first = fixture.Add("ProLife", "subscriber");
	const QByteArray second = fixture.Add("ProLife", "subscriber");
	const QByteArray otherProduct = fixture.Add("Puma", "subscriber");
	// The partner is in another role there: the template of the subscribers is not given to it
	const QByteArray otherRole = fixture.Add("ProLife", "partnerRole");

	// Permissions chosen one by one stay as given when the template changes
	imtauth::IContractInfo::Allocation manual;
	manual.granteeTenantId = "partner";
	manual.permissionIds = {"/Product/View"};
	QString error;
	QVERIFY2(fixture.manager->GiveAllocation(actor, first, manual, error), qPrintable(error));

	imtauth::IContractInfo::Allocation byTemplate;
	byTemplate.templateRoleId = "subscriber";
	// The permissions of the template are given, not the ones asked
	byTemplate.permissionIds = {"/OtherProduct/Edit"};
	const imtauth::ContractAllocationTargets targets = {{first, "partner"}, {second, "partner"}, {otherProduct, "partner"}, {first, "stranger"}, {otherRole, "partner"}};
	imtauth::ContractAllocationResults results;
	QVERIFY2(fixture.manager->GiveAllocations(actor, byTemplate, targets, results, error), qPrintable(error));
	QCOMPARE(results.size(), 5);
	QCOMPARE(int(results[0].status), int(imtauth::ContractAllocationResult::RS_DONE));
	QCOMPARE(int(results[1].status), int(imtauth::ContractAllocationResult::RS_DONE));
	QCOMPARE(int(results[2].status), int(imtauth::ContractAllocationResult::RS_FAILED));
	QCOMPARE(int(results[3].status), int(imtauth::ContractAllocationResult::RS_FAILED));
	QVERIFY(!results[3].errorMessage.isEmpty());
	QCOMPARE(int(results[4].status), int(imtauth::ContractAllocationResult::RS_FAILED));
	QCOMPARE(results[4].errorMessage, QStringLiteral("The template of a role is given to a party in this role"));
	QVERIFY(fixture.manager->GetContract(otherProduct)->GetAllocations().isEmpty());
	QVERIFY(fixture.manager->GetContract(otherRole)->GetAllocations().isEmpty());

	// Given in the contract itself, it is refused the same way
	imtauth::IContractInfo::Allocation toOtherRole = byTemplate;
	toOtherRole.granteeTenantId = "partner";
	QVERIFY(!fixture.manager->GiveAllocation(actor, otherRole, toOtherRole, error));
	QCOMPARE(error, QStringLiteral("The template of a role is given to a party in this role"));

	const imtauth::IContractInfo::Allocations given = fixture.manager->GetContract(second)->GetAllocations();
	QCOMPARE(given.size(), 1);
	QCOMPARE(given.first().templateRoleId, QByteArray("subscriber"));
	QCOMPARE(given.first().permissionIds, QByteArrayList({"/Product/View"}));
	QCOMPARE(given.first().allocationId, results[1].allocationId);

	// Given again, nothing changes: the same template once per party
	QVERIFY2(fixture.manager->GiveAllocations(actor, byTemplate, {{second, "partner"}}, results, error), qPrintable(error));
	QCOMPARE(int(results.first().status), int(imtauth::ContractAllocationResult::RS_UNCHANGED));
	QCOMPARE(results.first().allocationId, given.first().allocationId);
	QVERIFY(!fixture.manager->GiveAllocation(actor, second, byTemplate, error));
	QCOMPARE(fixture.manager->GetContract(second)->GetAllocations().size(), 1);

	// A template of another organization is not given at all
	imtauth::IContractInfo::Allocation foreign;
	foreign.templateRoleId = "foreign";
	QVERIFY(!fixture.manager->GiveAllocations(actor, foreign, {{second, "partner"}}, results, error));
	QVERIFY(results.isEmpty());

	// The changed template changes the permissions it gave, in every contract, and only them
	fixture.roleCatalog->Put("subscriber", tenantId, "ProLife", {"/Product/View", "/OtherProduct/Edit"}, false);
	QVERIFY2(fixture.manager->ApplyRoleTemplate(actor, "subscriber", results, error), qPrintable(error));
	QCOMPARE(results.size(), 2);
	for (const imtauth::ContractAllocationResult& result : std::as_const(results)){
		QCOMPARE(int(result.status), int(imtauth::ContractAllocationResult::RS_DONE));
	}

	for (const QByteArray& contractId : {first, second}){
		for (const imtauth::IContractInfo::Allocation& allocation : fixture.manager->GetContract(contractId)->GetAllocations()){
			const QByteArrayList expected = allocation.templateRoleId.isEmpty()
						? QByteArrayList({"/Product/View"})
						: QByteArrayList({"/OtherProduct/Edit", "/Product/View"});
			QCOMPARE(allocation.permissionIds, expected);
		}
	}

	const int eventCount = fixture.events->GetElementIds().size();
	QVERIFY2(fixture.manager->ApplyRoleTemplate(actor, "subscriber", results, error), qPrintable(error));
	for (const imtauth::ContractAllocationResult& result : std::as_const(results)){
		QCOMPARE(int(result.status), int(imtauth::ContractAllocationResult::RS_UNCHANGED));
	}
	QCOMPARE(fixture.events->GetElementIds().size(), eventCount);

	// A permission the organization may not give stays out of the allocations: the rest of the template is given
	fixture.roleCatalog->Put("subscriber", tenantId, "ProLife", {"/Product/View", "/Product/Delete"}, false);
	QVERIFY2(fixture.manager->ApplyRoleTemplate(actor, "subscriber", results, error), qPrintable(error));
	QCOMPARE(results.size(), 2);
	QCOMPARE(int(results.first().status), int(imtauth::ContractAllocationResult::RS_DONE));
	QCOMPARE(fixture.manager->GetContract(second)->GetAllocations().first().permissionIds, QByteArrayList({"/Product/View"}));

	// An empty template gives nothing any more, the allocation stays to follow it
	fixture.roleCatalog->Put("subscriber", tenantId, "ProLife", {}, false);
	QVERIFY2(fixture.manager->ApplyRoleTemplate(actor, "subscriber", results, error), qPrintable(error));
	QCOMPARE(int(results.first().status), int(imtauth::ContractAllocationResult::RS_DONE));
	QCOMPARE(fixture.manager->GetContract(second)->GetAllocations().size(), 1);
	QVERIFY(fixture.manager->GetContract(second)->GetAllocations().first().permissionIds.isEmpty());

	// The template moved to another product gives nothing in this one any more: what it gave here is taken back
	fixture.roleCatalog->Put("subscriber", tenantId, "ProLife", {"/Product/View"}, false);
	QVERIFY2(fixture.manager->ApplyRoleTemplate(actor, "subscriber", results, error), qPrintable(error));
	QCOMPARE(fixture.manager->GetContract(second)->GetAllocations().first().permissionIds, QByteArrayList({"/Product/View"}));
	fixture.roleCatalog->Put("subscriber", tenantId, "Puma", {"/Product/View"}, false);
	QVERIFY2(fixture.manager->ApplyRoleTemplate(actor, "subscriber", results, error), qPrintable(error));
	QCOMPARE(int(results.first().status), int(imtauth::ContractAllocationResult::RS_DONE));
	QVERIFY(fixture.manager->GetContract(second)->GetAllocations().first().permissionIds.isEmpty());

	QVERIFY(!fixture.manager->ApplyRoleTemplate(actor, "foreign", results, error));
}


void COrganizationLookupTest::testContracts_TemplateIsGivenOnSigning()
{
	CContractFixture fixture;
	fixture.AddSnapshot("ProLife");
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	fixture.roleCatalog->Put("subscriber", tenantId, "ProLife", {"/Product/View"}, true);
	fixture.roleCatalog->Put("byHand", tenantId, "ProLife", {"/Product/View"}, false);

	const QByteArray automatic = fixture.Add("ProLife", "subscriber", true);
	const QByteArray byHand = fixture.Add("ProLife", "byHand", true);

	QString error;
	QVERIFY2(fixture.manager->SignContract(actor, automatic, 1, {}, error), qPrintable(error));
	const imtauth::IContractInfo::Allocations given = fixture.manager->GetContract(automatic)->GetAllocations();
	QCOMPARE(given.size(), 1);
	QCOMPARE(given.first().grantorTenantId, tenantId);
	QCOMPARE(given.first().granteeTenantId, QByteArray("partner"));
	QCOMPARE(given.first().templateRoleId, QByteArray("subscriber"));
	QCOMPARE(given.first().permissionIds, QByteArrayList({"/Product/View"}));

	QVERIFY2(fixture.manager->SignContract(actor, byHand, 1, {}, error), qPrintable(error));
	QVERIFY(fixture.manager->GetContract(byHand)->GetAllocations().isEmpty());
}


void COrganizationLookupTest::testContracts_TemplateGivesTheRolesOfTheOrganization()
{
	CContractFixture fixture;
	fixture.AddSnapshot("ProLife");
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};

	// The operator includes the viewer; a permission out of the product stays out; a role of another product is not offered
	fixture.roleCatalog->PutOrganizationRole("viewer", tenantId, "ProLife", {"/Product/View"});
	fixture.roleCatalog->PutOrganizationRole("operator", tenantId, "ProLife", {"/OtherProduct/Edit", "/Product/Delete"}, {"viewer"});
	fixture.roleCatalog->PutOrganizationRole("pumaRole", tenantId, "Puma", {"/Product/View"});
	fixture.roleCatalog->PutOrganizationRole("theirs", "other", "ProLife", {"/Product/View"});

	imtauth::ContractGrantableRoles grantable;
	QString error;
	QVERIFY2(fixture.manager->GetGrantableRoles(actor, grantable, error), qPrintable(error));
	QCOMPARE(grantable.size(), 2);
	QCOMPARE(grantable[0].roleId, QByteArray("operator"));
	QCOMPARE(grantable[0].permissionIds, QByteArrayList({"/OtherProduct/Edit", "/Product/View"}));
	QCOMPARE(grantable[0].excludedPermissionIds, QByteArrayList({"/Product/Delete"}));
	QCOMPARE(grantable[1].roleId, QByteArray("viewer"));
	QVERIFY(grantable[1].excludedPermissionIds.isEmpty());

	imtauth::CPartyRoleInfo subscriber;
	subscriber.SetRoleId("subscriber");
	subscriber.SetOwnerTenantId(tenantId);
	subscriber.SetTemplateProductId("ProLife");
	subscriber.SetGrantedRoleIds({"operator", "pumaRole", "removed"});
	fixture.roleCatalog->PutRole(subscriber);

	const QByteArray contractId = fixture.Add("ProLife", "subscriber");
	imtauth::IContractInfo::Allocation byTemplate;
	byTemplate.granteeTenantId = "partner";
	byTemplate.templateRoleId = "subscriber";
	QVERIFY2(fixture.manager->GiveAllocation(actor, contractId, byTemplate, error), qPrintable(error));
	QCOMPARE(fixture.manager->GetContract(contractId)->GetAllocations().first().permissionIds, QByteArrayList({"/OtherProduct/Edit", "/Product/View"}));

	// Roles giving nothing the organization may give in a contract give no allocation
	subscriber.SetRoleId("outOfScope");
	fixture.roleCatalog->PutOrganizationRole("deleter", tenantId, "ProLife", {"/Product/Delete"});
	subscriber.SetGrantedRoleIds({"deleter"});
	fixture.roleCatalog->PutRole(subscriber);
	const QByteArray otherContractId = fixture.Add("ProLife", "outOfScope");
	byTemplate.templateRoleId = "outOfScope";
	QVERIFY(!fixture.manager->GiveAllocation(actor, otherContractId, byTemplate, error));
	QCOMPARE(error, QStringLiteral("The roles of the template give nothing your organization may give in this contract"));
}


/**
	The server of a product publishes its permissions only with a server token: with the tokens switched off nothing can be
	given in a contract. The administrator is told what to do, unlike when the published permissions cannot be read.
*/
void COrganizationLookupTest::testContracts_ProductWithoutPublishedPermissionsIsTold()
{
	CContractFixture fixture;
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};

	imtauth::ContractGrantableRoles roles;
	QByteArrayList permissionIds;
	QString error;
	QVERIFY(!fixture.manager->GetGrantableRoles(actor, roles, error));
	QVERIFY2(error.contains(QStringLiteral("Enable the server tokens")), qPrintable(error));
	QVERIFY(!fixture.manager->GetGrantablePermissions(actor, permissionIds, error));
	QVERIFY2(error.contains(QStringLiteral("Enable the server tokens")), qPrintable(error));

	fixture.AddSnapshot("ProLife");
	fixture.snapshots->SetSelectionFailing(true);
	QVERIFY(!fixture.manager->GetGrantableRoles(actor, roles, error));
	QCOMPARE(error, QStringLiteral("The permissions of the product could not be read"));

	fixture.snapshots->SetSelectionFailing(false);
	QVERIFY2(fixture.manager->GetGrantableRoles(actor, roles, error), qPrintable(error));
}


void COrganizationLookupTest::testContracts_TemplateFollowsTheRolesOfTheOrganization()
{
	CContractFixture fixture;
	fixture.AddSnapshot("ProLife");
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	fixture.roleCatalog->Put("subscriber", tenantId, "ProLife", {"/Product/View", "/OtherProduct/Edit"}, false);

	icomp::TSimSharedComponentPtr<imtauth::CPartyRoleTemplateSyncComp> sync;
	sync->SetRef("OrganizationRoleCollection", fixture.organizationRoles);
	sync->SetRef("PartyRoleCatalog", fixture.roleCatalog);
	sync->SetRef("ContractManager", fixture.manager);
	sync->SetRef("TenantEntityBindingManager", fixture.bindings);
	sync->SetRef("TenantManager", fixture.tenantManager);
	sync->InitComponent();

	const QByteArray contractId = fixture.Add("ProLife", "subscriber");
	imtauth::IContractInfo::Allocation byTemplate;
	byTemplate.granteeTenantId = "partner";
	byTemplate.templateRoleId = "subscriber";
	QString error;
	QVERIFY2(fixture.manager->GiveAllocation(actor, contractId, byTemplate, error), qPrintable(error));
	QCOMPARE(fixture.manager->GetContract(contractId)->GetAllocations().first().permissionIds, QByteArrayList({"/OtherProduct/Edit", "/Product/View"}));

	// The role of the organization changes: the allocation follows it without saving the role of the parties
	fixture.roleCatalog->PutOrganizationRole("subscriber.org", tenantId, "ProLife", {"/Product/View"});
	QCOMPARE(fixture.manager->GetContract(contractId)->GetAllocations().first().permissionIds, QByteArrayList({"/Product/View"}));

	// A role of the organization no template gives changes nothing
	const int eventCount = fixture.events->GetElementIds().size();
	fixture.roleCatalog->PutOrganizationRole("unused", tenantId, "ProLife", {"/Product/View"});
	fixture.roleCatalog->PutOrganizationRole("unused", tenantId, "ProLife", {"/OtherProduct/Edit"});
	QCOMPARE(fixture.events->GetElementIds().size(), eventCount);

	// A role included by the role given changes: the allocation follows it too, without a change of the role given
	fixture.roleCatalog->PutOrganizationRole("included", tenantId, "ProLife", {"/OtherProduct/Edit"});
	fixture.roleCatalog->PutOrganizationRole("subscriber.org", tenantId, "ProLife", {"/Product/View"}, {"included"});
	QCOMPARE(fixture.manager->GetContract(contractId)->GetAllocations().first().permissionIds, QByteArrayList({"/OtherProduct/Edit", "/Product/View"}));
	fixture.roleCatalog->PutOrganizationRole("included", tenantId, "ProLife", {});
	QCOMPARE(fixture.manager->GetContract(contractId)->GetAllocations().first().permissionIds, QByteArrayList({"/Product/View"}));

	// Removed with its binding, as the server removes a role: the included role leaves the allocation
	fixture.roleCatalog->PutOrganizationRole("included", tenantId, "ProLife", {"/OtherProduct/Edit"});
	QCOMPARE(fixture.manager->GetContract(contractId)->GetAllocations().first().permissionIds.size(), 2);
	QVERIFY(fixture.bindings->RemoveBinding(tenantId, "Roles", "included"));
	QVERIFY(fixture.organizationRoles->RemoveElements({"included"}));
	QCOMPARE(fixture.manager->GetContract(contractId)->GetAllocations().first().permissionIds, QByteArrayList({"/Product/View"}));

	// The role given is removed with its binding: no user tells its organization, it leaves the template all the same
	QVERIFY(fixture.bindings->RemoveBinding(tenantId, "Roles", "subscriber.org"));
	QVERIFY(fixture.organizationRoles->RemoveElements({"subscriber.org"}));
	QVERIFY(fixture.roleCatalog->GetRole("subscriber")->GetGrantedRoleIds().isEmpty());
	QVERIFY(fixture.manager->GetContract(contractId)->GetAllocations().first().permissionIds.isEmpty());
}



void COrganizationLookupTest::testContracts_TemplateFollowsTheFrameworkFirst()
{
	// The contract under the framework comes first in the collection, then last: the framework is given first either way
	for (bool isFrameworkFirst : {false, true}){
		CContractFixture fixture;
		fixture.AddSnapshot("ProLife");
		const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
		const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
		fixture.roleCatalog->Put("subscriber", tenantId, "ProLife", {"/Product/View"}, false);

		const QByteArray first = fixture.Add("ProLife", "subscriber");
		const QByteArray second = fixture.Add("ProLife", "subscriber");
		const QByteArray framework = isFrameworkFirst ? first : second;
		const QByteArray underFramework = isFrameworkFirst ? second : first;
		fixture.SignUnderFramework(framework, QByteArray());
		fixture.SignUnderFramework(underFramework, framework);

		// Given to both at once: the contract under the framework is given once the framework gives the permissions
		imtauth::IContractInfo::Allocation byTemplate;
		byTemplate.templateRoleId = "subscriber";
		imtauth::ContractAllocationResults results;
		QString error;
		QVERIFY2(fixture.manager->GiveAllocations(actor, byTemplate, {{underFramework, "partner"}, {framework, "partner"}}, results, error), qPrintable(error));
		QCOMPARE(results.size(), 2);
		QCOMPARE(results[0].contractId, underFramework);
		for (const imtauth::ContractAllocationResult& result : std::as_const(results)){
			QVERIFY2(result.status == imtauth::ContractAllocationResult::RS_DONE, qPrintable(result.errorMessage));
		}
		QCOMPARE(fixture.manager->TakeEventTypes().count(imtauth::TenantEvent::s_contractPermissionsReceived), 2);

		// The template grows: the framework gives more first, the contract under it follows
		fixture.roleCatalog->Put("subscriber", tenantId, "ProLife", {"/Product/View", "/OtherProduct/Edit"}, false);
		QVERIFY2(fixture.manager->ApplyRoleTemplate(actor, "subscriber", results, error), qPrintable(error));
		QCOMPARE(results.size(), 2);
		for (const imtauth::ContractAllocationResult& result : std::as_const(results)){
			QVERIFY2(result.status == imtauth::ContractAllocationResult::RS_DONE, qPrintable(result.errorMessage));
		}
		QCOMPARE(fixture.manager->GetContract(underFramework)->GetAllocations().first().permissionIds, QByteArrayList({"/OtherProduct/Edit", "/Product/View"}));
		QCOMPARE(fixture.manager->TakeEventTypes().count(imtauth::TenantEvent::s_contractPermissionsReceived), 2);

		// Only taken away, the permissions are withdrawn, not received
		fixture.roleCatalog->Put("subscriber", tenantId, "ProLife", {"/Product/View"}, false);
		QVERIFY2(fixture.manager->ApplyRoleTemplate(actor, "subscriber", results, error), qPrintable(error));
		QCOMPARE(fixture.manager->GetContract(underFramework)->GetAllocations().first().permissionIds, QByteArrayList({"/Product/View"}));
		const QStringList eventTypes = fixture.manager->TakeEventTypes();
		QCOMPARE(eventTypes.count(imtauth::TenantEvent::s_contractPermissionsWithdrawn), 2);
		QCOMPARE(eventTypes.count(imtauth::TenantEvent::s_contractPermissionsReceived), 0);
	}
}


void COrganizationLookupTest::testContracts_RevokedFrameworkEndAfterRestart()
{
	CContractFixture fixture;
	const QByteArray framework = fixture.Add("ProLife", "subscriber");
	const QByteArray child = fixture.Add("ProLife", "subscriber");
	const QByteArray withdrawn = fixture.Add("ProLife", "subscriber");
	const QDateTime oldEnd = QDateTime::currentDateTimeUtc().addSecs(-10);

	// At restart the framework already has the revocation, both children still have its former end.
	for (const QByteArray& id : {framework, child, withdrawn}){
		fixture.SignUnderFramework(id, id == framework ? QByteArray() : framework);
		imtbase::IObjectCollection::DataPtr dataPtr;
		QVERIFY(fixture.contracts->GetObjectData(id, dataPtr));
		auto* contractPtr = dynamic_cast<imtauth::IContractInfo*>(dataPtr.GetPtr());
		QVERIFY(contractPtr != nullptr);
		auto parties = contractPtr->GetParties();
		for (auto& party : parties){
			party.state = imtauth::IContractInfo::PS_SIGNED;
			if (id != framework){
				party.frameworkEndAt = oldEnd;
			}
		}
		if (id == framework){
			contractPtr->SetPendingEndTenantIds({parties[0].tenantId, parties[1].tenantId});
			contractPtr->SetUpdatedAt(oldEnd.addSecs(-1));
		}
		if (id == withdrawn){
			parties[0].state = imtauth::IContractInfo::PS_NOTICE_GIVEN;
			parties[0].withdrawAt = oldEnd.addSecs(1);
		}
		contractPtr->SetParties(parties);
		QVERIFY(fixture.contracts->SetObjectData(id, *contractPtr));
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();
	QVERIFY(!imtauth::IsContractInForce(*fixture.manager->GetContract(child), now));
	QVERIFY(fixture.manager->ChangeNextContractsUnderFrameworks());
	QVERIFY(imtauth::IsContractInForce(*fixture.manager->GetContract(child), now));
	QVERIFY(!imtauth::IsContractInForce(*fixture.manager->GetContract(withdrawn), now));
	QVERIFY(fixture.manager->GetContract(framework)->GetPendingEndTenantIds().isEmpty());
}


void COrganizationLookupTest::testContracts_ContractEndsWithItsFramework()
{
	CContractFixture fixture;
	fixture.AddSnapshot("ProLife");
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};

	const QByteArray framework = fixture.Add("ProLife", "subscriber");
	const QByteArray child = fixture.Add("ProLife", "subscriber");
	const QByteArray grandchild = fixture.Add("ProLife", "subscriber");
	const QByteArray other = fixture.Add("ProLife", "subscriber");
	fixture.SignUnderFramework(framework, QByteArray());
	fixture.SignUnderFramework(child, framework);
	fixture.SignUnderFramework(grandchild, child);
	fixture.SignUnderFramework(other, QByteArray());
	for (const QByteArray& contractId : {framework, child, grandchild, other}){
		imtbase::IObjectCollection::DataPtr dataPtr;
		QVERIFY(fixture.contracts->GetObjectData(contractId, dataPtr));
		imtauth::IContractInfo* contractPtr = dynamic_cast<imtauth::IContractInfo*>(dataPtr.GetPtr());
		QVERIFY(contractPtr != nullptr);
		imtauth::IContractInfo::Parties parties = contractPtr->GetParties();
		for (imtauth::IContractInfo::Party& party : parties){
			party.state = imtauth::IContractInfo::PS_SIGNED;
		}
		contractPtr->SetParties(parties);
		contractPtr->SetTerminationNoticeDays(30);
		// The framework is signed first and ends on the same day a moment before the others
		contractPtr->SetTermDays(365);
		contractPtr->SetSignedAt(contractPtr->GetSignedAt().addMSecs(contractId == framework ? -5 : 0));
		QVERIFY(fixture.contracts->SetObjectData(contractId, *contractPtr));
	}

	const auto getParty = [&](const QByteArray& contractId, int index){
		return fixture.manager->GetContract(contractId)->GetParties()[index];
	};

	// The contracts under a contract under the framework follow in the background
	const auto finishFrameworkChanges = [&](){
		int count = 0;
		while (count < 100 && fixture.manager->ChangeNextContractsUnderFrameworks()){
			++count;
		}

		return count < 100;
	};

	// The organization leaves the framework with a notice: it leaves the contracts under it on the same day
	QString error;
	QVERIFY2(fixture.manager->GiveNotice(actor, framework, QString(), false, error), qPrintable(error));
	QVERIFY(imtauth::GetPartyLeaveTime(getParty(child, 0)).isValid());
	QVERIFY(finishFrameworkChanges());
	const QDateTime end = getParty(framework, 0).withdrawAt;
	QVERIFY(end.isValid());
	for (const QByteArray& contractId : {child, grandchild}){
		// It gave no notice here
		QCOMPARE(int(getParty(contractId, 0).state), int(imtauth::IContractInfo::PS_SIGNED));
		QVERIFY(!getParty(contractId, 0).withdrawAt.isValid());
		QCOMPARE(imtauth::GetPartyLeaveTime(getParty(contractId, 0)), end);
		QCOMPARE(int(getParty(contractId, 1).state), int(imtauth::IContractInfo::PS_SIGNED));
	}
	QCOMPARE(int(getParty(other, 0).state), int(imtauth::IContractInfo::PS_SIGNED));

	// The end that comes from the framework is revoked there only
	QVERIFY(!fixture.manager->RevokeNotice(actor, child, error));
	QVERIFY2(fixture.manager->RevokeNotice(actor, framework, error), qPrintable(error));
	QVERIFY(finishFrameworkChanges());
	for (const QByteArray& contractId : {child, grandchild}){
		QCOMPARE(int(getParty(contractId, 0).state), int(imtauth::IContractInfo::PS_SIGNED));
		QVERIFY(!imtauth::GetPartyLeaveTime(getParty(contractId, 0)).isValid());
	}

	// The framework itself cannot be stored: nothing is changed
	fixture.contracts->SetStoreFailing(true);
	QVERIFY(!fixture.manager->GiveNotice(actor, framework, QString(), false, error));
	fixture.contracts->SetStoreFailing(false);
	QCOMPARE(int(getParty(framework, 0).state), int(imtauth::IContractInfo::PS_SIGNED));
	QVERIFY(!imtauth::GetPartyLeaveTime(getParty(child, 0)).isValid());

	// A contract under it cannot be stored: the notice stands, and the contract follows later
	fixture.contracts->SetFailingStoreId(child);
	QVERIFY2(fixture.manager->GiveNotice(actor, framework, QString(), false, error), qPrintable(error));
	QVERIFY(!imtauth::GetPartyLeaveTime(getParty(child, 0)).isValid());
	// Without one of its two parties the framework ends for the other one too
	QByteArrayList pendingIds = fixture.manager->GetContract(framework)->GetPendingEndTenantIds();
	std::sort(pendingIds.begin(), pendingIds.end());
	QCOMPARE(pendingIds, QByteArrayList({tenantId, "partner"}));
	fixture.contracts->SetFailingStoreId(QByteArray());
	QVERIFY(finishFrameworkChanges());

	// After a failed pass in the background the framework contract waits, but a new change of it does not
	QVERIFY2(fixture.manager->RevokeNotice(actor, framework, error), qPrintable(error));
	QVERIFY(finishFrameworkChanges());
	fixture.contracts->SetFailingStoreId(child);
	QVERIFY2(fixture.manager->GiveNotice(actor, framework, QString(), false, error), qPrintable(error));
	QVERIFY(finishFrameworkChanges());
	QVERIFY(!fixture.manager->ChangeNextContractsUnderFrameworks());
	QVERIFY(!imtauth::GetPartyLeaveTime(getParty(child, 0)).isValid());
	QVERIFY2(fixture.manager->RevokeNotice(actor, framework, error), qPrintable(error));
	QVERIFY2(fixture.manager->GiveNotice(actor, framework, QString(), false, error), qPrintable(error));
	fixture.contracts->SetFailingStoreId(QByteArray());
	QVERIFY(finishFrameworkChanges());
	QCOMPARE(imtauth::GetPartyLeaveTime(getParty(child, 0)), getParty(framework, 0).withdrawAt);
	QCOMPARE(imtauth::GetPartyLeaveTime(getParty(grandchild, 0)), getParty(framework, 0).withdrawAt);
	QVERIFY(fixture.manager->GetContract(framework)->GetPendingEndTenantIds().isEmpty());
	QVERIFY2(fixture.manager->RevokeNotice(actor, framework, error), qPrintable(error));

	// The framework is left at once: nothing under it works any more
	QVERIFY2(fixture.manager->GiveNotice(actor, framework, QStringLiteral("Breach"), true, error), qPrintable(error));
	QVERIFY(finishFrameworkChanges());
	const QDateTime now = QDateTime::currentDateTimeUtc();
	for (const QByteArray& contractId : {framework, child, grandchild}){
		QVERIFY(!imtauth::IsContractInForce(*fixture.manager->GetContract(contractId), now));
	}
	QVERIFY(imtauth::IsContractInForce(*fixture.manager->GetContract(other), now));
}


void COrganizationLookupTest::testContracts_TimeChangesAreNotAnnouncedTwice()
{
	const QDateTime start = QDateTime::currentDateTimeUtc().addDays(-10);
	const QDateTime end = start.addDays(5);
	auto getAnnouncements = [&](const QDateTime& updatedAt, const QDateTime& from, const QDateTime& to){
		// Another manager each time: it keeps the contracts it has read
		CContractFixture fixture;
		fixture.AddSnapshot("ProLife");
		const QByteArray contractId = fixture.Add("ProLife", "subscriber");
		fixture.SignUnderFramework(contractId, QByteArray());

		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!fixture.contracts->GetObjectData(contractId, dataPtr)){
			return -1;
		}

		imtauth::IContractInfo* contractPtr = dynamic_cast<imtauth::IContractInfo*>(dataPtr.GetPtr());
		contractPtr->SetSignedAt(start);
		contractPtr->SetEffectiveFrom(start);
		contractPtr->SetValidUntil(end);
		contractPtr->SetAllocations({});
		contractPtr->SetUpdatedAt(updatedAt);
		if (!fixture.contracts->SetObjectData(contractId, *contractPtr)){
			return -1;
		}

		fixture.manager->TakeEventTypes();
		if (!fixture.manager->AnnounceTimeChanges(from, to)){
			return -1;
		}

		return int(fixture.manager->TakeEventTypes().count(imtauth::TenantEvent::s_contractChanged));
	};

	// In force at once by the last signature, announced with it
	QCOMPARE(getAnnouncements(start.addMSecs(2), start.addSecs(-5), start.addSecs(10)), 0);
	// Signed before, in force by the time alone
	QCOMPARE(getAnnouncements(start.addSecs(-3), start.addSecs(-5), start.addSecs(10)), 1);
	// The end comes by the time alone
	QCOMPARE(getAnnouncements(start.addMSecs(2), end.addSecs(-5), end.addSecs(10)), 1);
	// Changed between the start and the end of the same interval
	QCOMPARE(getAnnouncements(start.addDays(1), start.addSecs(-5), end.addSecs(10)), 1);
}


void COrganizationLookupTest::testContracts_OwnNoticeOutlivesTheFrameworkNotice()
{
	CContractFixture fixture;
	fixture.AddSnapshot("ProLife");
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};

	const QByteArray framework = fixture.Add("ProLife", "subscriber");
	const QByteArray child = fixture.Add("ProLife", "subscriber");
	const QByteArray laterFramework = fixture.Add("ProLife", "subscriber");
	const QByteArray earlierChild = fixture.Add("ProLife", "subscriber");
	fixture.SignUnderFramework(framework, QByteArray());
	fixture.SignUnderFramework(child, framework);
	fixture.SignUnderFramework(laterFramework, QByteArray());
	fixture.SignUnderFramework(earlierChild, laterFramework);

	const auto setNoticeDays = [&](const QByteArray& contractId, int days){
		imtbase::IObjectCollection::DataPtr dataPtr;
		fixture.contracts->GetObjectData(contractId, dataPtr);
		imtauth::IContractInfo* contractPtr = dynamic_cast<imtauth::IContractInfo*>(dataPtr.GetPtr());
		imtauth::IContractInfo::Parties parties = contractPtr->GetParties();
		for (imtauth::IContractInfo::Party& party : parties){
			party.state = imtauth::IContractInfo::PS_SIGNED;
		}
		contractPtr->SetParties(parties);
		contractPtr->SetTerminationNoticeDays(days);
		fixture.contracts->SetObjectData(contractId, *contractPtr);
	};
	const auto getParty = [&](const QByteArray& contractId){
		return fixture.manager->GetContract(contractId)->GetParties()[0];
	};
	setNoticeDays(framework, 10);
	setNoticeDays(child, 30);
	setNoticeDays(laterFramework, 40);
	setNoticeDays(earlierChild, 30);

	// The own notice of 30 days, then the framework ends in 10 days: the earlier end counts
	QString error;
	QVERIFY2(fixture.manager->GiveNotice(actor, child, QStringLiteral("Own reason"), false, error), qPrintable(error));
	const QDateTime ownEnd = getParty(child).withdrawAt;
	QVERIFY2(fixture.manager->GiveNotice(actor, framework, QString(), false, error), qPrintable(error));
	QCOMPARE(imtauth::GetPartyLeaveTime(getParty(child)), getParty(framework).withdrawAt);
	QCOMPARE(getParty(child).withdrawAt, ownEnd);

	// The framework goes on: the organization leaves by its own notice, and may revoke it
	QVERIFY2(fixture.manager->RevokeNotice(actor, framework, error), qPrintable(error));
	QCOMPARE(int(getParty(child).state), int(imtauth::IContractInfo::PS_NOTICE_GIVEN));
	QCOMPARE(imtauth::GetPartyLeaveTime(getParty(child)), ownEnd);
	QCOMPARE(getParty(child).withdrawReason, QStringLiteral("Own reason"));
	QVERIFY2(fixture.manager->RevokeNotice(actor, child, error), qPrintable(error));
	QCOMPARE(int(getParty(child).state), int(imtauth::IContractInfo::PS_SIGNED));

	// The own notice ends before the framework does: revoked, the end of the framework counts
	QVERIFY2(fixture.manager->GiveNotice(actor, earlierChild, QString(), false, error), qPrintable(error));
	const QDateTime earlierEnd = getParty(earlierChild).withdrawAt;
	QVERIFY2(fixture.manager->GiveNotice(actor, laterFramework, QString(), false, error), qPrintable(error));
	QCOMPARE(imtauth::GetPartyLeaveTime(getParty(earlierChild)), earlierEnd);
	QVERIFY2(fixture.manager->RevokeNotice(actor, earlierChild, error), qPrintable(error));
	QCOMPARE(int(getParty(earlierChild).state), int(imtauth::IContractInfo::PS_SIGNED));
	QCOMPARE(imtauth::GetPartyLeaveTime(getParty(earlierChild)), getParty(laterFramework).withdrawAt);
}


void COrganizationLookupTest::testContracts_TemplateFollowsThePermissionsOfTheOrganization()
{
	CContractFixture fixture;
	fixture.AddSnapshot("ProLife");
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	QVERIFY(fixture.tenantManager->SetTenantPermissions(tenantId, {"/Product/View"}));
	fixture.roleCatalog->Put("subscriber", tenantId, "ProLife", {"/Product/View", "/OtherProduct/Edit"}, false);

	icomp::TSimSharedComponentPtr<imtauth::CPartyRoleTemplateSyncComp> sync;
	sync->SetRef("OrganizationRoleCollection", fixture.organizationRoles);
	sync->SetRef("TenantCollection", fixture.tenantCollection);
	sync->SetRef("PartyRoleCatalog", fixture.roleCatalog);
	sync->SetRef("ContractManager", fixture.manager);
	sync->SetRef("TenantEntityBindingManager", fixture.bindings);
	sync->SetRef("TenantManager", fixture.tenantManager);
	sync->InitComponent();

	// The organization may not give a permission of the role: it stays out
	const QByteArray contractId = fixture.Add("ProLife", "subscriber");
	imtauth::IContractInfo::Allocation byTemplate;
	byTemplate.granteeTenantId = "partner";
	byTemplate.templateRoleId = "subscriber";
	QString error;
	QVERIFY2(fixture.manager->GiveAllocation(actor, contractId, byTemplate, error), qPrintable(error));
	QCOMPARE(fixture.manager->GetContract(contractId)->GetAllocations().first().permissionIds, QByteArrayList({"/Product/View"}));

	// Now it may: the allocation gets it without a change of the roles
	QVERIFY(fixture.tenantManager->SetTenantPermissions(tenantId, {"/Product/View", "/OtherProduct/Edit"}));
	QCOMPARE(fixture.manager->GetContract(contractId)->GetAllocations().first().permissionIds, QByteArrayList({"/OtherProduct/Edit", "/Product/View"}));

	// And not any more: the allocation loses it
	QVERIFY(fixture.tenantManager->SetTenantPermissions(tenantId, {"/OtherProduct/Edit"}));
	QCOMPARE(fixture.manager->GetContract(contractId)->GetAllocations().first().permissionIds, QByteArrayList({"/OtherProduct/Edit"}));
}


void COrganizationLookupTest::testContracts_SystemTypeTakesTheRolesOfTheOrganization()
{
	CContractFixture fixture;
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	imtauth::CPartyRoleInfo buyer;
	buyer.SetRoleId("buyer");
	buyer.SetName(QStringLiteral("Buyer"));
	buyer.SetOwnerTenantId(tenantId);
	fixture.roleCatalog->PutRole(buyer);
	imtauth::CPartyRoleInfo theirs;
	theirs.SetRoleId("theirs");
	theirs.SetName(QStringLiteral("Theirs"));
	theirs.SetOwnerTenantId("other");
	fixture.roleCatalog->PutRole(theirs);

	// The organization sets its own roles of the parties; the system type and the other organizations keep the system ones
	const imtauth::IContractInfo::RoleSlots ownSlots = {{"partnerRole", 1, 1}, {"buyer", 1, 0}};
	QString error;
	QVERIFY2(fixture.typeCatalog->SetTypeRoles(tenantId, "supply", ownSlots, "buyer", error), qPrintable(error));
	imtauth::IContractTypeInfoUniquePtr ownTypePtr = fixture.typeCatalog->GetTenantType(tenantId, "supply");
	QVERIFY(ownTypePtr.IsValid());
	QCOMPARE(ownTypePtr->GetRoleSlots(), ownSlots);
	QCOMPARE(ownTypePtr->GetStarRoleId(), QByteArray("buyer"));
	QCOMPARE(ownTypePtr->GetName(), QStringLiteral("Supply"));
	QVERIFY(ownTypePtr->GetOwnerTenantId().isEmpty());
	QCOMPARE(fixture.typeCatalog->GetTenantType("other", "supply")->GetRoleSlots().size(), 1);
	QCOMPARE(fixture.typeCatalog->GetType("supply")->GetStarRoleId(), QByteArray("partnerRole"));

	// The list of the organization has the system type once, with its roles, and no record of them
	bool isRead = false;
	const imtauth::ContractTypeInfoList types = fixture.typeCatalog->GetTypes(tenantId, true, &isRead);
	QVERIFY(isRead);
	QCOMPARE(types.size(), 1);
	QCOMPARE(types.first()->GetTypeId(), QByteArray("supply"));
	QCOMPARE(types.first()->GetRoleSlots(), ownSlots);

	// The record of the roles is no type: it is neither read, changed nor archived as one
	const QByteArray recordId = QByteArray("supply@") + tenantId;
	QVERIFY(fixture.typeCatalog->GetType(recordId) == nullptr);
	QVERIFY(fixture.typeCatalog->GetTenantType(tenantId, recordId) == nullptr);
	QVERIFY(!fixture.typeCatalog->SetTypeArchived(tenantId, recordId, true, error));
	imtauth::CContractTypeInfo record;
	record.SetTypeId(recordId);
	record.SetName(QStringLiteral("Renamed"));
	record.SetOwnerTenantId(tenantId);
	QVERIFY(!fixture.typeCatalog->UpdateType(record, error));
	QVERIFY(!fixture.typeCatalog->SetTypeRoles(tenantId, recordId, ownSlots, "buyer", error));

	// Refused: a role of another organization, a role twice, a center of the links that is not one of the roles, a type of an organization
	QVERIFY(!fixture.typeCatalog->SetTypeRoles(tenantId, "supply", {{"theirs", 1, 1}}, "theirs", error));
	QVERIFY(!fixture.typeCatalog->SetTypeRoles(tenantId, "supply", {{"buyer", 1, 1}, {"buyer", 0, 1}}, "buyer", error));
	QVERIFY(!fixture.typeCatalog->SetTypeRoles(tenantId, "supply", {{"buyer", 1, 1}}, "partnerRole", error));
	QVERIFY(!fixture.typeCatalog->SetTypeRoles(tenantId, "unknown", ownSlots, "buyer", error));
	QCOMPARE(fixture.typeCatalog->GetTenantType(tenantId, "supply")->GetRoleSlots(), ownSlots);

	// A contract of the type takes the roles its initiator set
	imtauth::CContractInfo draft;
	draft.SetName(QStringLiteral("Supply of the organization"));
	draft.SetTypeId("supply");
	const QByteArray contractId = fixture.manager->CreateContract(actor, draft, error);
	QVERIFY2(!contractId.isEmpty(), qPrintable(error));
	QCOMPARE(fixture.manager->GetContract(contractId)->GetRoleSlots(), ownSlots);

	// The roles of the system again: the record is gone, the contract keeps the roles it took
	QVERIFY2(fixture.typeCatalog->ResetTypeRoles(tenantId, "supply", error), qPrintable(error));
	QCOMPARE(fixture.typeCatalog->GetTenantType(tenantId, "supply")->GetRoleSlots(), fixture.typeCatalog->GetType("supply")->GetRoleSlots());
	QVERIFY(fixture.typeCollection->GetElementIds().isEmpty());
	QCOMPARE(fixture.manager->GetContract(contractId)->GetRoleSlots(), ownSlots);

	// Setting the roles of the system type keeps no record either
	QVERIFY2(fixture.typeCatalog->SetTypeRoles(tenantId, "supply", {{"partnerRole", 1, 1}}, "partnerRole", error), qPrintable(error));
	QVERIFY(fixture.typeCollection->GetElementIds().isEmpty());
}


void COrganizationLookupTest::testContracts_SystemRoleHasTheTemplateOfEachOrganization()
{
	CContractFixture fixture;
	fixture.AddSnapshot("ProLife");
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	fixture.roleCatalog->PutOrganizationRole("viewer", tenantId, "ProLife", {"/Product/View"});
	fixture.roleCatalog->PutOrganizationRole("editor", tenantId, "ProLife", {"/OtherProduct/Edit"});
	fixture.roleCatalog->PutOrganizationRole("theirs", "other", "ProLife", {"/Product/Delete"});

	icomp::TSimSharedComponentPtr<imtauth::CPartyRoleTemplateSyncComp> sync;
	sync->SetRef("OrganizationRoleCollection", fixture.organizationRoles);
	sync->SetRef("PartyRoleCatalog", fixture.roleCatalog);
	sync->SetRef("ContractManager", fixture.manager);
	sync->SetRef("TenantEntityBindingManager", fixture.bindings);
	sync->SetRef("TenantManager", fixture.tenantManager);
	sync->InitComponent();

	// Each organization sets its own template of the system role; the system role itself stays without one
	QString error;
	QVERIFY2(fixture.roleCatalog->SetRoleTemplate(tenantId, "partnerRole", "ProLife", {"viewer"}, true, error), qPrintable(error));
	QVERIFY2(fixture.roleCatalog->SetRoleTemplate("other", "partnerRole", "ProLife", {"theirs"}, false, error), qPrintable(error));
	QCOMPARE(fixture.roleCatalog->GetTenantRole(tenantId, "partnerRole")->GetGrantedRoleIds(), QByteArrayList({"viewer"}));
	QVERIFY(fixture.roleCatalog->GetTenantRole(tenantId, "partnerRole")->IsTemplateAutoGiven());
	QCOMPARE(fixture.roleCatalog->GetTenantRole("other", "partnerRole")->GetGrantedRoleIds(), QByteArrayList({"theirs"}));
	QVERIFY(fixture.roleCatalog->GetTenantRole("third", "partnerRole")->GetGrantedRoleIds().isEmpty());
	QVERIFY(fixture.roleCatalog->GetRole("partnerRole")->GetGrantedRoleIds().isEmpty());
	QVERIFY(fixture.roleCatalog->GetTenantRole("other", "subscriber") == nullptr);

	// The list of the organization has the system role once, with its template, and no record of the template
	bool isRead = false;
	const imtauth::PartyRoleInfoList roles = fixture.roleCatalog->GetRoles(tenantId, true, &isRead);
	QVERIFY(isRead);
	QCOMPARE(roles.size(), 1);
	QCOMPARE(roles.first()->GetRoleId(), QByteArray("partnerRole"));
	QVERIFY(roles.first()->GetOwnerTenantId().isEmpty());
	QCOMPARE(roles.first()->GetGrantedRoleIds(), QByteArrayList({"viewer"}));

	// The record of a template is no role: it is neither read, changed nor archived as one
	const QByteArray recordId = QByteArray("partnerRole@") + tenantId;
	QVERIFY(fixture.roleCatalog->GetRole(recordId) == nullptr);
	QVERIFY(fixture.roleCatalog->GetTenantRole(tenantId, recordId) == nullptr);
	QVERIFY(!fixture.roleCatalog->SetRoleArchived(tenantId, recordId, true, error));
	imtauth::CPartyRoleInfo record;
	record.SetRoleId(recordId);
	record.SetName(QStringLiteral("Renamed"));
	record.SetOwnerTenantId(tenantId);
	QVERIFY(!fixture.roleCatalog->UpdateRole(record, error));
	QVERIFY(!fixture.roleCatalog->SetRoleTemplate(tenantId, recordId, "ProLife", {"viewer"}, false, error));

	// Given on signing and by hand, as the template of the organization
	const QByteArray signedId = fixture.Add("ProLife", "partnerRole", true);
	QVERIFY2(fixture.manager->SignContract(actor, signedId, 1, {}, error), qPrintable(error));
	QCOMPARE(fixture.manager->GetContract(signedId)->GetAllocations().size(), 1);
	QCOMPARE(fixture.manager->GetContract(signedId)->GetAllocations().first().templateRoleId, QByteArray("partnerRole"));
	QCOMPARE(fixture.manager->GetContract(signedId)->GetAllocations().first().permissionIds, QByteArrayList({"/Product/View"}));

	const QByteArray contractId = fixture.Add("ProLife", "partnerRole");
	imtauth::IContractInfo::Allocation byTemplate;
	byTemplate.granteeTenantId = "partner";
	byTemplate.templateRoleId = "partnerRole";
	QVERIFY2(fixture.manager->GiveAllocation(actor, contractId, byTemplate, error), qPrintable(error));

	// The changed template changes what it gave in every contract of the organization
	QVERIFY2(fixture.roleCatalog->SetRoleTemplate(tenantId, "partnerRole", "ProLife", {"viewer", "editor"}, true, error), qPrintable(error));
	imtauth::ContractAllocationResults results;
	QVERIFY2(fixture.manager->ApplyRoleTemplate(actor, "partnerRole", results, error), qPrintable(error));
	QCOMPARE(results.size(), 2);
	for (const QByteArray& id : {signedId, contractId}){
		QCOMPARE(fixture.manager->GetContract(id)->GetAllocations().first().permissionIds, QByteArrayList({"/OtherProduct/Edit", "/Product/View"}));
	}

	// A removed role of the organization leaves its template of the system role; the template of the other stays
	QVERIFY(fixture.organizationRoles->RemoveElements({"editor"}));
	QCOMPARE(fixture.roleCatalog->GetTenantRole(tenantId, "partnerRole")->GetGrantedRoleIds(), QByteArrayList({"viewer"}));
	QCOMPARE(fixture.manager->GetContract(contractId)->GetAllocations().first().permissionIds, QByteArrayList({"/Product/View"}));
	QCOMPARE(fixture.roleCatalog->GetTenantRole("other", "partnerRole")->GetGrantedRoleIds(), QByteArrayList({"theirs"}));

	// An empty template gives nothing by itself any more
	QVERIFY2(fixture.roleCatalog->SetRoleTemplate(tenantId, "partnerRole", "ProLife", {}, true, error), qPrintable(error));
	QVERIFY(!fixture.roleCatalog->GetTenantRole(tenantId, "partnerRole")->IsTemplateAutoGiven());
}


// Contracts with people

void COrganizationLookupTest::testContracts_UserListIsAPartyOfTheInitiator()
{
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	QString error;

	CContractFixture fixture;
	const QByteArray contractId = fixture.CreateAudienceContract(actor, true, error);
	QVERIFY2(!contractId.isEmpty(), qPrintable(error));
	imtauth::IContractInfoUniquePtr contractPtr = fixture.manager->GetContract(contractId);
	QVERIFY(contractPtr.IsValid());
	QVERIFY(imtauth::IsInternalContract(*contractPtr));

	// The list is the contract's own: its ID comes from the contract, it agrees by the answers of its users
	const int audienceIndex = imtauth::FindAudienceParty(*contractPtr);
	QVERIFY(audienceIndex >= 0);
	const imtauth::IContractInfo::Party users = contractPtr->GetParties()[audienceIndex];
	QCOMPARE(users.tenantId, imtauth::GetAudiencePartyId(contractId));
	QCOMPARE(int(users.state), int(imtauth::IContractInfo::PS_SIGNED));
	QCOMPARE(int(users.channel), int(imtauth::IContractInfo::PC_INITIATOR));
	QCOMPARE(users.tenantName, QStringLiteral("Users"));
	QVERIFY(imtauth::FindContractParty(contractPtr->GetParties(), tenantId) >= 0);
	QVERIFY(imtauth::FindContractLinkOfPair(contractPtr->GetLinks(), tenantId, users.tenantId) >= 0);

	// A contract has one list
	imtauth::CContractInfo draft;
	draft.SetName(QStringLiteral("Twice"));
	imtauth::IContractInfo::Party list;
	list.kind = imtauth::IContractInfo::PK_AUDIENCE;
	draft.SetParties({list, list});
	QVERIFY(fixture.manager->CreateContract(actor, draft, error).isEmpty());
	QCOMPARE(error, QStringLiteral("An organization is a party once"));
}


void COrganizationLookupTest::testContracts_UserListChangesAreJournaled()
{
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	CContractFixture fixture;
	fixture.audience->eligibleUserIds = {"u1", "u2", "u3"};
	QString error;
	const QByteArray contractId = fixture.CreateAudienceContract(actor, true, error);
	QVERIFY2(!contractId.isEmpty(), qPrintable(error));
	const int revision = fixture.manager->GetContract(contractId)->GetRevision();
	fixture.manager->TakeEvents();

	// The organization of the contract and the user who adds: the actor's, not the request's
	imtauth::ContractAudienceAddRequest request;
	request.contractId = contractId;
	request.tenantId = "other";
	request.addedByUserId = "someone";
	request.userIds = {"u1", "u2", "stranger"};
	imtauth::ContractAudienceChange change;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	QCOMPARE(change.addedCount, 2);
	QCOMPARE(change.notFound, QStringList({QStringLiteral("stranger")}));
	QCOMPARE(fixture.audience->addRequests.constLast().tenantId, tenantId);
	QCOMPARE(fixture.audience->addRequests.constLast().addedByUserId, QByteArray("user"));

	// A draft offers nothing; the list is no part of the terms
	QStringList eventTypes = fixture.manager->TakeEventTypes();
	QVERIFY(eventTypes.contains(imtauth::TenantEvent::s_contractAudienceChanged));
	QVERIFY(eventTypes.contains(imtauth::TenantEvent::s_contractChanged));
	QVERIFY(!eventTypes.contains(imtauth::TenantEvent::s_contractTermsOffered));
	QCOMPARE(fixture.manager->GetContract(contractId)->GetRevision(), revision);
	QCOMPARE(AudienceJournalTypes(*fixture.events, contractId), QList<int>({int(imtauth::IContractEventInfo::ET_AUDIENCE_ADDED)}));

	// The users already listed change nothing and tell nothing
	request.userIds = {"u1"};
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	QCOMPARE(change.addedCount, 0);
	QCOMPARE(change.alreadyCount, 1);
	QVERIFY(fixture.manager->TakeEvents().isEmpty());

	// Another organization does not choose the users
	QVERIFY(!fixture.manager->AddContractAudience({"other", "user", {}, "ProLife"}, request, change, error));
	QCOMPARE(error, QStringLiteral("The organization that made the contract chooses its users"));
	QVERIFY(!fixture.manager->RemoveContractAudience({"other", "user", {}, "ProLife"}, contractId, {"u1"}, change, error));
	QVERIFY(!fixture.manager->AddContractAudience({tenantId, "user", {}, "Puma"}, request, change, error));
	QCOMPARE(error, QStringLiteral("The contract could not be read"));

	QVERIFY2(fixture.manager->RemoveContractAudience(actor, contractId, {"u2", "u3"}, change, error), qPrintable(error));
	QCOMPARE(change.removedCount, 1);
	QVERIFY(fixture.manager->TakeEventTypes().contains(imtauth::TenantEvent::s_contractAudienceChanged));
	QCOMPARE(fixture.audience->audiences.value(contractId).keys(), QByteArrayList({"u1"}));
	QCOMPARE(AudienceJournalTypes(*fixture.events, contractId), QList<int>({
				int(imtauth::IContractEventInfo::ET_AUDIENCE_ADDED),
				int(imtauth::IContractEventInfo::ET_AUDIENCE_REMOVED)}));

	// A contract between organizations has no list
	const QByteArray betweenId = fixture.Add("ProLife");
	request.contractId = betweenId;
	QVERIFY(!fixture.manager->AddContractAudience(actor, request, change, error));
	QCOMPARE(error, QStringLiteral("The contract has no list of users"));
}


void COrganizationLookupTest::testContracts_RemovedDraftTakesItsUserList()
{
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	CContractFixture fixture;
	fixture.audience->eligibleUserIds = {"external"};
	QString error;
	const QByteArray keptId = fixture.CreateAudienceContract(actor, true, error);
	const QByteArray contractId = fixture.CreateAudienceContract(actor, true, error);
	const QByteArray changedId = fixture.CreateAudienceContract(actor, true, error);
	QVERIFY2(!keptId.isEmpty() && !contractId.isEmpty() && !changedId.isEmpty(), qPrintable(error));

	imtauth::ContractAudienceAddRequest request;
	request.userIds = {"external"};
	imtauth::ContractAudienceChange change;
	for (const QByteArray& id : {keptId, contractId, changedId}){
		request.contractId = id;
		QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	}

	CMembershipFixture memberships;
	icomp::TSimSharedComponentPtr<CTestCollectionComp> users, groups;
	users->InitComponent();
	groups->InitComponent();
	imtauth::CIdentifiableUserInfo user;
	QCOMPARE(users->AddObject("User", user, "external"), QByteArray("external"));

	icomp::TSimComponentWrap<imtauth::CContractDelegatedAccessComp> access;
	access.SetRef("ContractProvider", fixture.manager);
	access.SetRef("MembershipManager", memberships.manager);
	access.SetRef("UserCollection", users);
	access.SetRef("GroupCollection", groups);
	access.SetRef("TenantManager", fixture.tenantManager);
	access.SetRef("ContractAudience", fixture.audience);
	access.InitComponent();

	// A list that cannot be removed keeps its draft: the removal is repeated
	fixture.audience->isReadable = false;
	QVERIFY(!fixture.manager->RemoveContract(actor, contractId, error));
	QCOMPARE(error, QStringLiteral("The draft could not be removed"));
	QVERIFY(fixture.manager->GetContract(contractId).IsValid());
	fixture.audience->isReadable = true;

	QVERIFY2(fixture.manager->RemoveContract(actor, contractId, error), qPrintable(error));
	QVERIFY(!fixture.manager->GetContract(contractId).IsValid());

	// The list goes also with a draft that no longer has the users as a party
	imtauth::CContractInfo changedDraft;
	changedDraft.SetContractId(changedId);
	changedDraft.SetName(QStringLiteral("Terms of use"));
	QVERIFY2(fixture.manager->UpdateContract(actor, changedDraft, fixture.manager->GetContract(changedId)->GetRevision(), error), qPrintable(error));
	QVERIFY(imtauth::FindAudienceParty(*fixture.manager->GetContract(changedId)) < 0);
	QVERIFY2(fixture.manager->RemoveContract(actor, changedId, error), qPrintable(error));
	QCOMPARE(fixture.audience->audiences.keys(), QByteArrayList({keptId}));

	// The permissions of the users of the list are read without a failure
	bool isRead = false;
	QVERIFY(access.GetDelegatedPermissions("external", tenantId, "ProLife", &isRead).isEmpty());
	QVERIFY(isRead);
	isRead = false;
	QVERIFY(access.GetDelegatingTenantIds("external", "ProLife", &isRead).isEmpty());
	QVERIFY(isRead);
}


void COrganizationLookupTest::testContracts_UserListIsOfferedTheTerms()
{
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	CContractFixture fixture;
	fixture.audience->eligibleUserIds = {"u1", "u2", "u3", "u4", "u5", "u6"};
	fixture.audience->createdUserIds = {"u5", "u6"};
	QString error;
	const QByteArray contractId = fixture.CreateAudienceContract(actor, true, error);
	QVERIFY2(!contractId.isEmpty(), qPrintable(error));

	imtauth::ContractAudienceAddRequest request;
	request.contractId = contractId;
	request.userIds = {"u1", "u2"};
	imtauth::ContractAudienceChange change;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	// One needs no acceptance by its entry
	request.userIds = {"u3"};
	request.acceptanceRequired = 0;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	fixture.manager->TakeEvents();

	// The conclusion offers the terms to the users who must accept them, not to the organization
	QVERIFY2(fixture.Conclude(actor, contractId, error), qPrintable(error));
	QList<QVariantMap> events = fixture.manager->TakeEvents();
	QCOMPARE(OfferedUserIds(events), QStringList({QStringLiteral("u1"), QStringLiteral("u2")}));

	// The users added later are offered the terms at once; an entry without the acceptance is not
	request.userIds = {"u4"};
	request.acceptanceRequired = -1;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	QCOMPARE(OfferedUserIds(fixture.manager->TakeEvents()), QStringList({QStringLiteral("u4")}));
	request.userIds = {"u2", "u3"};
	request.acceptanceRequired = 0;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	QVERIFY(fixture.manager->TakeEvents().isEmpty());

	// All created users at once: the list is read again a page at a time, the answered ones left out
	fixture.audience->answeredKeys = {contractId + ".u1"};
	request.userIds.clear();
	request.source = imtauth::ContractAudienceEntry::S_CREATED_USERS;
	request.acceptanceRequired = -1;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	QCOMPARE(change.addedCount, 2);
	QCOMPARE(OfferedUserIds(fixture.manager->TakeEvents()), QStringList({
				QStringLiteral("u2"), QStringLiteral("u4"), QStringLiteral("u5"), QStringLiteral("u6")}));

	// A reminder reaches the users of the list who did not answer
	fixture.audience->answeredKeys.insert(contractId + ".u2");
	QVERIFY2(fixture.manager->RemindContractMembers(actor, contractId, error), qPrintable(error));
	QCOMPARE(OfferedUserIds(fixture.manager->TakeEvents()), QStringList({QStringLiteral("u4"), QStringLiteral("u5"), QStringLiteral("u6")}));
}


void COrganizationLookupTest::testContracts_EntryOfTheListNeedsItsOwnAcceptance()
{
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	CContractFixture fixture;
	fixture.audience->eligibleUserIds = {"u1", "u2", "u3"};
	QString error;

	// The contract signs its users by itself; the entries that need the acceptance are still asked
	const QByteArray contractId = fixture.CreateAudienceContract(actor, false, error);
	QVERIFY2(!contractId.isEmpty(), qPrintable(error));
	imtauth::ContractAudienceAddRequest request;
	request.contractId = contractId;
	request.userIds = {"u1"};
	request.acceptanceRequired = 1;
	imtauth::ContractAudienceChange change;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	request.userIds = {"u2"};
	request.acceptanceRequired = -1;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	fixture.manager->TakeEvents();

	QVERIFY2(fixture.Conclude(actor, contractId, error), qPrintable(error));
	QCOMPARE(OfferedUserIds(fixture.manager->TakeEvents()), QStringList({QStringLiteral("u1")}));

	request.userIds = {"u3"};
	request.acceptanceRequired = 1;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	QCOMPARE(OfferedUserIds(fixture.manager->TakeEvents()), QStringList({QStringLiteral("u3")}));
	request.userIds = {"u2"};
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	QVERIFY(fixture.manager->TakeEvents().isEmpty());
}


void COrganizationLookupTest::testContracts_UserOfTheListAnswersFromAnywhere()
{
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	CContractFixture fixture;
	fixture.audience->eligibleUserIds = {"external"};
	QString error;
	const QByteArray contractId = fixture.CreateAudienceContract(actor, false, error);
	QVERIFY2(!contractId.isEmpty(), qPrintable(error));
	imtauth::ContractAudienceAddRequest request;
	request.contractId = contractId;
	request.userIds = {"external"};
	imtauth::ContractAudienceChange change;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));

	// An external user works in no organization: the list binds it only from the conclusion
	const imtauth::ContractActor external = {QByteArray(), "external", QStringLiteral("External"), "ProLife"};
	QVERIFY(!fixture.manager->AnswerContract(external, contractId, fixture.manager->GetContract(contractId)->GetRevision(), true, QString(), error));
	QCOMPARE(error, QStringLiteral("A user answers an internal contract of its organization"));

	QVERIFY2(fixture.Conclude(actor, contractId, error), qPrintable(error));
	const int revision = fixture.manager->GetContract(contractId)->GetRevision();

	// The contract signs its users by itself: one of them may still refuse it, with a reason
	QVERIFY(!fixture.manager->AnswerContract(external, contractId, revision, false, QString(), error));
	QCOMPARE(error, QStringLiteral("A refusal gives its reason"));
	QVERIFY2(fixture.manager->AnswerContract(external, contractId, revision, false, QStringLiteral("No"), error), qPrintable(error));
	QVERIFY(!fixture.manager->GetMemberAcceptance(contractId, "external")->IsAccepted());
	QVERIFY2(fixture.manager->AnswerContract(external, contractId, revision, true, QString(), error), qPrintable(error));
	QVERIFY(fixture.manager->GetMemberAcceptance(contractId, "external")->IsAccepted());

	// A user out of the list answers nothing of another organization
	QVERIFY(!fixture.manager->AnswerContract({"other", "stranger", {}, "ProLife"}, contractId, revision, true, QString(), error));
	QCOMPARE(error, QStringLiteral("A user answers an internal contract of its organization"));
	QVERIFY(!fixture.manager->GetMemberAcceptance(contractId, "stranger").IsValid());
}


void COrganizationLookupTest::testContracts_UserAddedAgainAnswersAgain()
{
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	CContractFixture fixture;
	fixture.audience->eligibleUserIds = {"external", "other"};
	QString error;
	const QByteArray contractId = fixture.CreateAudienceContract(actor, true, error);
	QVERIFY2(!contractId.isEmpty(), qPrintable(error));
	imtauth::ContractAudienceAddRequest request;
	request.contractId = contractId;
	request.userIds = {"external", "other"};
	imtauth::ContractAudienceChange change;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	QVERIFY2(fixture.Conclude(actor, contractId, error), qPrintable(error));
	const int revision = fixture.manager->GetContract(contractId)->GetRevision();
	const imtauth::ContractActor external = {QByteArray(), "external", QStringLiteral("External"), "ProLife"};
	const imtauth::ContractActor other = {QByteArray(), "other", QStringLiteral("Other"), "ProLife"};
	QVERIFY2(fixture.manager->AnswerContract(external, contractId, revision, true, QString(), error), qPrintable(error));
	QVERIFY2(fixture.manager->AnswerContract(other, contractId, revision, true, QString(), error), qPrintable(error));

	// Taken out of the list, the user loses its answer; the journal keeps it, the user who stays keeps its own
	QVERIFY2(fixture.manager->RemoveContractAudience(actor, contractId, {"external"}, change, error), qPrintable(error));
	bool isRead = false;
	QVERIFY(!fixture.manager->GetMemberAcceptance(contractId, "external", &isRead).IsValid());
	QVERIFY(isRead);
	QVERIFY(fixture.manager->GetMemberAcceptance(contractId, "other")->IsAccepted());
	int acceptedCount = 0;
	for (const QByteArray& eventId : fixture.events->GetElementIds()){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const imtauth::IContractEventInfo* eventPtr = fixture.events->GetObjectData(eventId, dataPtr)
					? dynamic_cast<const imtauth::IContractEventInfo*>(dataPtr.GetPtr())
					: nullptr;
		if (eventPtr != nullptr && eventPtr->GetContractId() == contractId && eventPtr->GetEventType() == imtauth::IContractEventInfo::ET_TERMS_ACCEPTED){
			++acceptedCount;
		}
	}
	QCOMPARE(acceptedCount, 2);

	// Added again, the user is asked again
	fixture.manager->TakeEvents();
	request.userIds = {"external"};
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	QCOMPARE(OfferedUserIds(fixture.manager->TakeEvents()), QStringList({QStringLiteral("external")}));
	QVERIFY(!fixture.manager->GetMemberAcceptance(contractId, "external").IsValid());
}


void COrganizationLookupTest::testContracts_RemovingFromTheListKeepsTheAnswersOfOthers()
{
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	CContractFixture fixture;
	fixture.audience->eligibleUserIds = {"external", "other"};
	QString error;
	const QByteArray contractId = fixture.CreateAudienceContract(actor, true, error);
	QVERIFY2(!contractId.isEmpty(), qPrintable(error));
	imtauth::ContractAudienceAddRequest request;
	request.contractId = contractId;
	request.userIds = {"external", "other"};
	imtauth::ContractAudienceChange change;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	QVERIFY2(fixture.Conclude(actor, contractId, error), qPrintable(error));

	// The stranger answered without being on the list, e.g. as a member of a group of the contract who left it since
	const int revision = fixture.manager->GetContract(contractId)->GetRevision();
	const imtauth::ContractActor external = {QByteArray(), "external", QStringLiteral("External"), "ProLife"};
	QVERIFY2(fixture.manager->AnswerContract(external, contractId, revision, true, QString(), error), qPrintable(error));
	AddAnswer(fixture, contractId, "stranger");

	// Only the user taken out loses the answer, not the one asked for who was never listed
	QVERIFY2(fixture.manager->RemoveContractAudience(actor, contractId, {"external", "stranger", "external"}, change, error), qPrintable(error));
	QCOMPARE(change.removedCount, 1);
	QCOMPARE(change.userIds, QByteArrayList({"external"}));
	QVERIFY(!fixture.manager->GetMemberAcceptance(contractId, "external").IsValid());
	QVERIFY(fixture.manager->GetMemberAcceptance(contractId, "stranger").IsValid());

	// Nobody listed among them: nothing is forgotten
	QVERIFY2(fixture.manager->RemoveContractAudience(actor, contractId, {"stranger"}, change, error), qPrintable(error));
	QCOMPARE(change.removedCount, 0);
	QVERIFY(fixture.manager->GetMemberAcceptance(contractId, "stranger").IsValid());
}


void COrganizationLookupTest::testContracts_UsersRemovedBeforeAFailureAreJournaled()
{
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	CContractFixture fixture;
	constexpr int s_portionSize = imtauth::IContractAudience::s_maxListedUsers;
	QByteArrayList userIds;
	for (int i = 0; i < s_portionSize + 2; ++i){
		userIds.append(QByteArray("u") + QByteArray::number(i).rightJustified(4, '0'));
	}

	fixture.audience->eligibleUserIds = QSet<QByteArray>(userIds.constBegin(), userIds.constEnd());
	QString error;
	const QByteArray contractId = fixture.CreateAudienceContract(actor, true, error);
	QVERIFY2(!contractId.isEmpty(), qPrintable(error));
	imtauth::ContractAudienceAddRequest request;
	request.contractId = contractId;
	request.userIds = userIds;
	imtauth::ContractAudienceChange change;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	fixture.manager->TakeEvents();

	// Nobody is taken out: nothing is told
	fixture.audience->removableCount = 0;
	QVERIFY(!fixture.manager->RemoveContractAudience(actor, contractId, userIds, change, error));
	QCOMPARE(error, QStringLiteral("The users could not be taken out of the contract"));
	QCOMPARE(change.removedCount, 0);
	QVERIFY(fixture.manager->TakeEvents().isEmpty());
	QCOMPARE(AudienceJournalTypes(*fixture.events, contractId), QList<int>({int(imtauth::IContractEventInfo::ET_AUDIENCE_ADDED)}));

	// The first portion is taken out, the second fails: the command fails, the users taken out are journaled and told
	fixture.audience->removableCount = 1;
	error.clear();
	QVERIFY(!fixture.manager->RemoveContractAudience(actor, contractId, userIds, change, error));
	QCOMPARE(error, QStringLiteral("The users could not be taken out of the contract"));
	QCOMPARE(change.removedCount, s_portionSize);
	QCOMPARE(fixture.audience->audiences.value(contractId).keys(), userIds.mid(s_portionSize));

	QStringList removedIds;
	int changedCount = 0;
	for (const QVariantMap& event : fixture.manager->TakeEvents()){
		const QString type = event.value(imtauth::TenantEvent::s_type).toString();
		if (type == imtauth::TenantEvent::s_contractAudienceRemoved){
			removedIds += event.value(imtauth::TenantEvent::s_userIds).toStringList();
		}
		else if (type == imtauth::TenantEvent::s_contractAudienceChanged){
			++changedCount;
		}
	}

	QCOMPARE(removedIds.size(), s_portionSize);
	QVERIFY(removedIds.contains(QString::fromUtf8(userIds.first())));
	QVERIFY(!removedIds.contains(QString::fromUtf8(userIds.last())));
	QCOMPARE(changedCount, 1);

	QStringList journaledCounts;
	for (const QByteArray& eventId : fixture.events->GetElementIds()){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const imtauth::IContractEventInfo* eventPtr = fixture.events->GetObjectData(eventId, dataPtr)
					? dynamic_cast<const imtauth::IContractEventInfo*>(dataPtr.GetPtr())
					: nullptr;
		if (eventPtr != nullptr && eventPtr->GetContractId() == contractId && eventPtr->GetEventType() == imtauth::IContractEventInfo::ET_AUDIENCE_REMOVED){
			journaledCounts.append(eventPtr->GetComment());
		}
	}

	QCOMPARE(journaledCounts, QStringList({QString::number(s_portionSize)}));
}


void COrganizationLookupTest::testContracts_AUserOfTheListWhoAcceptsIsConnected()
{
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	CContractFixture fixture;
	fixture.audience->eligibleUserIds = {"external", "member"};
	QString error;
	const QByteArray contractId = fixture.CreateAudienceContract(actor, true, error);
	QVERIFY2(!contractId.isEmpty(), qPrintable(error));
	imtauth::ContractAudienceAddRequest request;
	request.contractId = contractId;
	request.userIds = {"external", "member"};
	imtauth::ContractAudienceChange change;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	QVERIFY2(fixture.Conclude(actor, contractId, error), qPrintable(error));
	const int revision = fixture.manager->GetContract(contractId)->GetRevision();

	// A refusal connects nobody
	const imtauth::ContractActor external = {QByteArray(), "external", QStringLiteral("External"), "ProLife"};
	QVERIFY2(fixture.manager->AnswerContract(external, contractId, revision, false, QStringLiteral("Not yet"), error), qPrintable(error));
	QVERIFY(fixture.connections->connections.isEmpty());

	// The user who accepts from outside is connected to the organization of the contract, by the contract
	QVERIFY2(fixture.manager->AnswerContract(external, contractId, revision, true, QString(), error), qPrintable(error));
	const QString connection = QString::fromLatin1(tenantId) + QStringLiteral(" external ") + QString::number(imtauth::UserConnection::C_CONTRACT) + QStringLiteral(" external");
	QCOMPARE(fixture.connections->connections, QStringList({connection}));

	// A member of the organization answers from inside: it is connected already by its membership
	const imtauth::ContractActor member = {tenantId, "member", QStringLiteral("Member"), "ProLife"};
	QVERIFY2(fixture.manager->AnswerContract(member, contractId, revision, true, QString(), error), qPrintable(error));
	QCOMPARE(fixture.connections->connections.size(), 1);

	// A connection that fails does not undo the answer
	fixture.connections->isWritable = false;
	QVERIFY2(fixture.manager->AnswerContract(external, contractId, revision, false, QStringLiteral("No"), error), qPrintable(error));
	QVERIFY2(fixture.manager->AnswerContract(external, contractId, revision, true, QString(), error), qPrintable(error));
	QVERIFY(fixture.manager->GetMemberAcceptance(contractId, "external")->IsAccepted());
}


void COrganizationLookupTest::testPartners_SetUpWithTheContractInForce()
{
	CPartnerFixture fixture;

	const CPartnerFixture::Answer answer = fixture.Create(
				fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"}),
				fixture.administratorId);
	QCOMPARE(answer.errorMessage, QString());

	const imtauth::ITenantInfoUniquePtr tenantPtr = fixture.contracts.tenantManager->GetTenant(answer.tenantId);
	QVERIFY(tenantPtr.IsValid());
	QVERIFY(tenantPtr->IsActive());
	QCOMPARE(tenantPtr->GetTenantName(), QStringLiteral("Supplier"));
	QCOMPARE(tenantPtr->GetOwnerId(), fixture.partnerOwnerId);
	QCOMPARE(tenantPtr->GetCreatorId(), fixture.partnerOwnerId);
	QCOMPARE(tenantPtr->GetCreatorTenantId(), CPartnerFixture::s_tenantId);
	QVERIFY(tenantPtr->GetParentTenantId().isEmpty());
	QCOMPARE(tenantPtr->GetTenantPermissions(), QByteArrayList({"/Devices/View"}));
	QVERIFY(fixture.contracts.memberships.Manager().IsMember(fixture.partnerOwnerId, answer.tenantId));
	QVERIFY(!fixture.contracts.memberships.Manager().IsMember(fixture.administratorId, answer.tenantId));
	QVERIFY(fixture.connectionManager->AreConnected(CPartnerFixture::s_tenantId, answer.tenantId));

	const imtauth::IContractInfoUniquePtr contractPtr = fixture.contracts.manager->GetContract(answer.contractId);
	QVERIFY(contractPtr.IsValid());
	QVERIFY(imtauth::IsContractInForce(*contractPtr, QDateTime::currentDateTimeUtc()));
	QVERIFY(!contractPtr->GetValidUntil().isValid());
	QCOMPARE(contractPtr->GetTermDays(), 0);
	QCOMPARE(contractPtr->GetInitiatorTenantId(), CPartnerFixture::s_tenantId);
	QCOMPARE(contractPtr->GetProductId(), CPartnerFixture::s_productId);

	// The contract says who signed for the partner
	const imtauth::IContractInfo::Parties parties = contractPtr->GetParties();
	const int partnerIndex = imtauth::FindContractParty(parties, answer.tenantId);
	QVERIFY(partnerIndex >= 0);
	QCOMPARE(parties[partnerIndex].signatures.size(), 1);
	QCOMPARE(parties[partnerIndex].signatures.first().userId, fixture.administratorId);
	QVERIFY(!parties[partnerIndex].signatures.first().position.isEmpty());
}


void COrganizationLookupTest::testPartners_ARepeatedRequestMakesNothingNew()
{
	CPartnerFixture fixture;
	const QByteArray tenantId = NewId();
	const sdl::V1_0::imtauth::CCreatePartnerTenantInput input = fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"}, tenantId);

	const CPartnerFixture::Answer first = fixture.Create(input, fixture.administratorId);
	QCOMPARE(first.errorMessage, QString());
	QCOMPARE(first.tenantId, tenantId);
	const int tenantCount = fixture.CountTenants();

	const CPartnerFixture::Answer second = fixture.Create(input, fixture.administratorId);
	QCOMPARE(second.errorMessage, QString());
	QCOMPARE(second.tenantId, tenantId);
	QCOMPARE(second.contractId, first.contractId);
	QCOMPARE(fixture.CountTenants(), tenantCount);
	QCOMPARE(fixture.contracts.contracts->GetElementsCount(), 1);

	// The partner left the contract: it is not signed for it again
	imtauth::ContractActor partnerActor;
	partnerActor.tenantId = tenantId;
	partnerActor.userId = fixture.partnerOwnerId;
	partnerActor.productId = CPartnerFixture::s_productId;
	QString error;
	QVERIFY2(fixture.contracts.manager->GiveNotice(partnerActor, first.contractId, QStringLiteral("Breach"), true, error), qPrintable(error));
	const CPartnerFixture::Answer third = fixture.Create(input, fixture.administratorId);
	QVERIFY(!third.errorMessage.isEmpty());
	QVERIFY(third.contractId.isEmpty());
	QCOMPARE(fixture.contracts.contracts->GetElementsCount(), 1);

	// The ID of an organization nobody set up from here
	const CPartnerFixture::Answer foreign = fixture.Create(
				fixture.MakeInput(QStringLiteral("Other"), {"/Devices/View"}, CPartnerFixture::s_tenantId),
				fixture.administratorId);
	QCOMPARE(foreign.errorMessage, QStringLiteral("An organization with this ID already exists"));
}


void COrganizationLookupTest::testPartners_OneIdentityAndOneSignedInsert()
{
	CPartnerFixture fixture;
	const QByteArray id = "abcdef01-abcd-4321-8765-1234abcdef01";
	const QByteArray alternate = "{" + id.toUpper() + "}";

	// Inserts work, but updating a stored draft or an offer with only one signature would fail.
	fixture.contracts.contracts->SetStoreFailing(true);
	const CPartnerFixture::Answer created = fixture.Create(
				fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"}, alternate), fixture.administratorId);
	QCOMPARE(created.errorMessage, QString());
	QCOMPARE(created.tenantId, id);
	QCOMPARE(created.contractId, imtauth::GetPartnerSetupContractId(id));
	const imtauth::IContractInfoUniquePtr contractPtr = fixture.contracts.manager->GetContract(created.contractId);
	QVERIFY(contractPtr.IsValid());
	QVERIFY(imtauth::IsContractInForce(*contractPtr, QDateTime::currentDateTimeUtc()));
	for (const imtauth::IContractInfo::Party& party : contractPtr->GetParties()){
		QCOMPARE(party.signatures.size(), 1);
	}

	const CPartnerFixture::Answer repeated = fixture.Create(
				fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"}, id), fixture.administratorId);
	QCOMPARE(repeated.errorMessage, QString());
	QCOMPARE(repeated.contractId, created.contractId);
	QCOMPARE(fixture.contracts.contracts->GetElementsCount(), 1);
	QCOMPARE(fixture.auditLog->eventIds.size(), 1);
	QCOMPARE(fixture.Get(alternate, fixture.administratorId).errorMessage.value_or(QString()), QString());
	QCOMPARE(fixture.SetPermissions(alternate, {}, fixture.administratorId), QString());
	QVERIFY(fixture.contracts.tenantManager->GetTenantPermissions(id).isEmpty());
}


void COrganizationLookupTest::testPartners_DeletedCreatorIdCannotBeReused()
{
	CPartnerFixture fixture;
	const QByteArray oldId = fixture.AddInterrupted(QStringLiteral("Former creator"));
	QVERIFY(!oldId.isEmpty());
	const QByteArray existing = fixture.contracts.tenantManager->CreatePartnerTenant(
				NewId(), QStringLiteral("Existing partner"), QString(), fixture.partnerOwnerId, oldId, {"/Devices/View"});
	QVERIFY(!existing.isEmpty());
	QVERIFY(fixture.contracts.tenantManager->RemoveTenant(oldId));
	QVERIFY(fixture.contracts.tenantManager->IsRemovedTenantId(oldId));
	QVERIFY(!fixture.contracts.tenantManager->IsRemovedTenantId(existing));
	QVERIFY(!fixture.contracts.tenantManager->IsRemovedTenantId(NewId()));

	// Whoever repeats the ID learns that it needs another one, even if the name is the one of the replacement
	const CPartnerFixture::Answer replacement = fixture.Create(
				fixture.MakeInput(QStringLiteral("Replacement"), {"/Devices/View"}, NewId()), fixture.administratorId);
	QCOMPARE(replacement.errorMessage, QString());
	const int count = fixture.CountTenants();

	const CPartnerFixture::Answer reused = fixture.Create(
				fixture.MakeInput(QStringLiteral("Replacement"), {"/Devices/View"}, oldId.toUpper()), fixture.administratorId);
	QCOMPARE(reused.errorMessage, QStringLiteral("The organization with this ID was removed. Use a new tenant ID."));
	QVERIFY(reused.tenantId.isEmpty());
	QCOMPARE(fixture.CountTenants(), count);
	QVERIFY(!fixture.contracts.tenantManager->GetTenant(oldId).IsValid());
}


void COrganizationLookupTest::testPartners_ARegularAgreementIsNotTheSetupContract()
{
	CPartnerFixture fixture;
	const QByteArray id = fixture.AddInterrupted(QStringLiteral("Supplier"));
	const QByteArray offerId = fixture.SendOffer(id);
	QVERIFY(!offerId.isEmpty());
	const imtauth::IContractInfoUniquePtr offerPtr = fixture.contracts.manager->GetContract(offerId);
	QVERIFY(offerPtr.IsValid());
	QString error;
	QVERIFY2(fixture.contracts.manager->SignContract(
				fixture.GetActor(fixture.administratorId, CPartnerFixture::s_tenantId), offerId, offerPtr->GetRevision(), {}, error), qPrintable(error));
	QVERIFY2(fixture.contracts.manager->SignContract(
				fixture.GetActor(fixture.partnerOwnerId, id), offerId, offerPtr->GetRevision(), {}, error), qPrintable(error));

	const CPartnerFixture::Answer repeated = fixture.Create(
				fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"}, id), fixture.administratorId);
	QVERIFY(!repeated.errorMessage.isEmpty());
	QVERIFY(repeated.contractId.isEmpty());
	QCOMPARE(fixture.contracts.contracts->GetElementsCount(), 1);
	QVERIFY(fixture.auditLog->eventIds.isEmpty());
}


void COrganizationLookupTest::testPartners_ALaterContractReplacesTheSetupContractThatIsOver()
{
	CPartnerFixture fixture;
	const CPartnerFixture::Answer other = fixture.Create(
				fixture.MakeInput(QStringLiteral("Other supplier"), {"/Devices/View"}), fixture.administratorId);
	QCOMPARE(other.errorMessage, QString());

	const QByteArray id = NewId();
	const sdl::V1_0::imtauth::CCreatePartnerTenantInput input = fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"}, id);
	const CPartnerFixture::Answer first = fixture.Create(input, fixture.administratorId);
	QCOMPARE(first.errorMessage, QString());

	// The setup contract counts as long as it is in force
	const QByteArray laterId = fixture.SendOffer(id);
	QVERIFY(!laterId.isEmpty());
	fixture.SignOffer(laterId, {id});
	QCOMPARE(fixture.Create(input, fixture.administratorId).contractId, first.contractId);

	// The contract with a third organization would let that one in as well
	const QByteArray sharedId = fixture.SendOffer(id, other.tenantId);
	QVERIFY(!sharedId.isEmpty());
	fixture.SignOffer(sharedId, {id, other.tenantId});

	QString error;
	const imtauth::ContractActor partnerActor = fixture.GetActor(fixture.partnerOwnerId, id);
	QVERIFY2(fixture.contracts.manager->GiveNotice(partnerActor, first.contractId, QStringLiteral("Replaced"), true, error), qPrintable(error));
	const CPartnerFixture::Answer repeated = fixture.Create(input, fixture.administratorId);
	QCOMPARE(repeated.errorMessage, QString());
	QCOMPARE(repeated.tenantId, id);
	QCOMPARE(repeated.contractId, laterId);

	// Another role is another agreement
	sdl::V1_0::imtauth::CCreatePartnerTenantInput otherRole = input;
	otherRole.partnerRoleId = QByteArrayLiteral("anotherRole");
	QVERIFY(fixture.Create(otherRole, fixture.administratorId).contractId.isEmpty());

	// The partner left that one too, and an offer it has not signed does not count
	QVERIFY2(fixture.contracts.manager->GiveNotice(partnerActor, laterId, QStringLiteral("Breach"), true, error), qPrintable(error));
	QVERIFY(!fixture.SendOffer(id).isEmpty());
	const CPartnerFixture::Answer refused = fixture.Create(input, fixture.administratorId);
	QCOMPARE(refused.errorMessage, QStringLiteral("The organization is set up already, but has no such contract in force. Offer it a contract."));
	QVERIFY(refused.contractId.isEmpty());
}


void COrganizationLookupTest::testPartners_PartialScopeChangeIsLoggedOnce()
{
	CPartnerFixture fixture;
	const QByteArrayList original = {"/Devices/View", "/Devices/Edit"};
	const QByteArrayList narrowed = {"/Devices/View"};
	const CPartnerFixture::Answer parent = fixture.Create(
				fixture.MakeInput(QStringLiteral("Supplier"), original), fixture.administratorId);
	QCOMPARE(parent.errorMessage, QString());
	const QByteArray childId = fixture.contracts.tenantManager->CreateTenant(
				QStringLiteral("Child"), QString(), fixture.partnerOwnerId, fixture.partnerOwnerId, parent.tenantId);
	QVERIFY(!childId.isEmpty());
	QVERIFY(fixture.contracts.tenantManager->SetTenantPermissions(childId, original));
	fixture.auditLog->eventIds.clear();

	fixture.contracts.tenantCollection->SetStoreFailing(true);
	QVERIFY(!fixture.SetPermissions(parent.tenantId, narrowed, fixture.administratorId).isEmpty());
	QVERIFY(fixture.auditLog->eventIds.isEmpty());
	QCOMPARE(fixture.contracts.tenantManager->GetTenantPermissions(parent.tenantId), original);
	fixture.contracts.tenantCollection->SetStoreFailing(false);

	fixture.contracts.tenantCollection->SetLoadFailingIds({childId});
	QVERIFY(!fixture.SetPermissions(parent.tenantId, narrowed, fixture.administratorId).isEmpty());
	QCOMPARE(fixture.contracts.tenantManager->GetTenantPermissions(parent.tenantId), narrowed);
	const QByteArrayList expected = {
				imtauth::ApplicationAuditEvents::s_partnerPermissionsChanged,
				imtauth::ApplicationAuditEvents::s_partnerPermissionsChanged};
	QCOMPARE(fixture.auditLog->eventIds, expected);

	fixture.contracts.tenantCollection->SetLoadFailingIds({});
	QCOMPARE(fixture.contracts.tenantManager->GetTenantPermissions(childId), original);
	QCOMPARE(fixture.SetPermissions(parent.tenantId, narrowed, fixture.administratorId), QString());
	QCOMPARE(fixture.contracts.tenantManager->GetTenantPermissions(childId), narrowed);
	QCOMPARE(fixture.auditLog->eventIds, expected);
}


void COrganizationLookupTest::testPartners_ARepeatCompletesAnInterruptedSetup()
{
	CPartnerFixture fixture;
	const QByteArray tenantId = fixture.AddInterrupted(QStringLiteral("Supplier"));
	QVERIFY(!tenantId.isEmpty());
	QVERIFY(!fixture.contracts.memberships.Manager().IsMember(fixture.partnerOwnerId, tenantId));

	// The owner is the stored one, whoever the repeat names
	sdl::V1_0::imtauth::CCreatePartnerTenantInput input = fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"}, tenantId);
	input.ownerId = fixture.administratorId;
	const CPartnerFixture::Answer completed = fixture.Create(input, fixture.administratorId);
	QCOMPARE(completed.errorMessage, QString());
	QCOMPARE(completed.tenantId, tenantId);
	QVERIFY(!completed.contractId.isEmpty());
	QVERIFY(fixture.contracts.memberships.Manager().IsMember(fixture.partnerOwnerId, tenantId));
	QVERIFY(!fixture.contracts.memberships.Manager().IsMember(fixture.administratorId, tenantId));
	QVERIFY(fixture.connectionManager->AreConnected(CPartnerFixture::s_tenantId, tenantId));
	QCOMPARE(fixture.auditLog->eventIds, QByteArrayList({imtauth::ApplicationAuditEvents::s_partnerOrganizationCreated}));

	// The setup is complete now
	QCOMPARE(fixture.Create(input, fixture.administratorId).contractId, completed.contractId);
	QCOMPARE(fixture.auditLog->eventIds.size(), 1);

	// Interrupted after the owner became a member, or after the offer was withdrawn
	const QByteArray withMemberId = fixture.AddInterrupted(QStringLiteral("Second supplier"));
	QVERIFY(!fixture.contracts.memberships.Manager().AddMembership(fixture.partnerOwnerId, withMemberId).isEmpty());
	const QByteArray offerId = fixture.SendOffer(withMemberId);
	QString error;
	QVERIFY2(fixture.contracts.manager->CancelContract(
				fixture.GetActor(fixture.administratorId, CPartnerFixture::s_tenantId),
				offerId,
				QStringLiteral("Not signed"),
				error), qPrintable(error));

	const CPartnerFixture::Answer second = fixture.Create(
				fixture.MakeInput(QStringLiteral("Second supplier"), {"/Devices/View"}, withMemberId),
				fixture.administratorId);
	QCOMPARE(second.errorMessage, QString());
	QVERIFY(!second.contractId.isEmpty());
	QVERIFY(second.contractId != offerId);
	QCOMPARE(fixture.auditLog->eventIds.size(), 2);
}


/**
	The repeat comes when the organization is stored and its contract is not. It is stopped at the lock of the command, so it
	reads the storages of the test only after the first request.
*/
void COrganizationLookupTest::testPartners_ARepeatDuringTheFirstRequestWaitsForIt()
{
	CPartnerFixture fixture;
	const sdl::V1_0::imtauth::CCreatePartnerTenantInput input = fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"}, NewId());

	// Each worker has its own controller, but the managers are shared.
	icomp::TSimSharedComponentPtr<CTestTenantManagerControllerComp> otherWorker;
	fixture.ConfigureController(otherWorker);
	CPartnerFixture::Answer repeated;
	bool isRepeatWaiting = false;
	QScopedPointer<QThread> threadPtr;
	fixture.connectionManager->onConnecting = [&](){
		threadPtr.reset(QThread::create([&](){
			repeated = fixture.Create(input, fixture.administratorId, CPartnerFixture::s_tenantId, &otherWorker.GetImpl());
		}));
		threadPtr->start();
		isRepeatWaiting = !threadPtr->wait(500);
	};

	const CPartnerFixture::Answer first = fixture.Create(input, fixture.administratorId);
	QVERIFY(!threadPtr.isNull());
	QVERIFY(threadPtr->wait(10000));

	QVERIFY(isRepeatWaiting);
	QCOMPARE(first.errorMessage, QString());
	QCOMPARE(repeated.errorMessage, QString());
	QCOMPARE(repeated.tenantId, first.tenantId);
	QCOMPARE(repeated.contractId, first.contractId);
	QCOMPARE(fixture.contracts.contracts->GetElementsCount(), 1);
	QCOMPARE(fixture.auditLog->eventIds.size(), 1);
}


void COrganizationLookupTest::testPartners_AnOfferThePartnerRefusedIsNotSignedForIt()
{
	CPartnerFixture fixture;
	const QByteArray tenantId = fixture.AddInterrupted(QStringLiteral("Supplier"));
	const sdl::V1_0::imtauth::CCreatePartnerTenantInput input = fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"}, tenantId);
	const QString refusal = QStringLiteral("The organization is set up already, but has no such contract in force. Offer it a contract.");

	// Sent and waiting for the partner
	const QByteArray offerId = fixture.SendOffer(tenantId);
	QVERIFY(!offerId.isEmpty());
	QCOMPARE(fixture.Create(input, fixture.administratorId).errorMessage, refusal);

	QString error;
	QVERIFY2(fixture.contracts.manager->DeclineContract(
				fixture.GetActor(fixture.partnerOwnerId, tenantId),
				offerId,
				QStringLiteral("Not interested"),
				error), qPrintable(error));
	QCOMPARE(fixture.Create(input, fixture.administratorId).errorMessage, refusal);

	QVERIFY2(fixture.contracts.manager->CancelContract(
				fixture.GetActor(fixture.administratorId, CPartnerFixture::s_tenantId),
				offerId,
				QStringLiteral("Declined"),
				error), qPrintable(error));
	QCOMPARE(fixture.Create(input, fixture.administratorId).errorMessage, refusal);
	QCOMPARE(fixture.contracts.contracts->GetElementsCount(), 1);
}


void COrganizationLookupTest::testPartners_AnUncertainContractReadPreventsRollback()
{
	CPartnerFixture fixture;
	const QByteArray id = NewId();
	auto input = fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"}, id);
	input.partnerRoleId = QByteArrayLiteral("unknownRole");
	fixture.contracts.contracts->SetSelectionFailing(true);
	const CPartnerFixture::Answer failed = fixture.Create(input, fixture.administratorId);
	QVERIFY(!failed.errorMessage.isEmpty());
	QCOMPARE(failed.tenantId, id);
	QVERIFY(fixture.contracts.tenantManager->GetTenant(id).IsValid());
	QVERIFY(fixture.auditLog->eventIds.isEmpty());

	fixture.contracts.contracts->SetSelectionFailing(false);
	input.partnerRoleId = QByteArrayLiteral("partnerRole");
	const CPartnerFixture::Answer completed = fixture.Create(input, fixture.administratorId);
	QCOMPARE(completed.errorMessage, QString());
	QCOMPARE(completed.contractId, imtauth::GetPartnerSetupContractId(id));
	QCOMPARE(fixture.auditLog->eventIds.size(), 1);
}


void COrganizationLookupTest::testPartners_AFailedRollbackSaysHowToGoOn()
{
	CPartnerFixture fixture;
	fixture.contracts.tenantCollection->SetRemovalFailing(true);

	sdl::V1_0::imtauth::CCreatePartnerTenantInput input = fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"});
	input.partnerRoleId = QByteArrayLiteral("unknownRole");
	const CPartnerFixture::Answer failed = fixture.Create(input, fixture.administratorId);
	QVERIFY(!failed.tenantId.isEmpty());
	QVERIFY(failed.contractId.isEmpty());
	QVERIFY(failed.errorMessage.startsWith(QStringLiteral("The role 'unknownRole' is not available for a party")));
	QVERIFY(failed.errorMessage.contains(QString(failed.tenantId)));

	// The answer names the ID the caller did not choose, and the repeat with it completes the organization
	const CPartnerFixture::Answer repeated = fixture.Create(
				fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"}, failed.tenantId),
				fixture.administratorId);
	QCOMPARE(repeated.errorMessage, QString());
	QCOMPARE(repeated.tenantId, failed.tenantId);
	QVERIFY(!repeated.contractId.isEmpty());
	QVERIFY(fixture.contracts.memberships.Manager().IsMember(fixture.partnerOwnerId, failed.tenantId));
	QCOMPARE(fixture.auditLog->eventIds.size(), 1);
}


void COrganizationLookupTest::testPartners_NothingBeyondTheScopeOfTheCreatorOrganization()
{
	CPartnerFixture fixture;
	const int tenantCount = fixture.CountTenants();

	const CPartnerFixture::Answer refused = fixture.Create(
				fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View", "/Devices/Control"}),
				fixture.administratorId);
	QCOMPARE(refused.errorMessage, QStringLiteral("Permission '/Devices/Control' is not available to the organization that set this one up"));
	QCOMPARE(fixture.CountTenants(), tenantCount);

	const CPartnerFixture::Answer answer = fixture.Create(
				fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"}),
				fixture.administratorId);
	QCOMPARE(answer.errorMessage, QString());

	QVERIFY(!fixture.SetPermissions(answer.tenantId, {"/Devices/View", "/Devices/Control"}, fixture.administratorId).isEmpty());
	QCOMPARE(fixture.contracts.tenantManager->GetTenantPermissions(answer.tenantId), QByteArrayList({"/Devices/View"}));

	QCOMPARE(fixture.SetPermissions(answer.tenantId, {"/Devices/View", "/Devices/Edit"}, fixture.administratorId), QString());
	QCOMPARE(fixture.contracts.tenantManager->GetTenantPermissions(answer.tenantId), QByteArrayList({"/Devices/View", "/Devices/Edit"}));

	const sdl::V1_0::imtauth::CGetPartnerTenantPayload payload = fixture.Get(answer.tenantId, fixture.administratorId);
	QVERIFY(payload.tenant.HasValue());
	QCOMPARE(payload.tenant->tenantPermissions->ToList(), QByteArrayList({"/Devices/View", "/Devices/Edit"}));
	QCOMPARE(payload.tenant->availablePermissions->ToList(), CPartnerFixture::s_scope);
}


void COrganizationLookupTest::testPartners_TheScopeIsChangedFromTheCreatorOrganizationOnly()
{
	CPartnerFixture fixture;
	const CPartnerFixture::Answer answer = fixture.Create(
				fixture.MakeInput(QStringLiteral("Supplier"), {"/OrganizationManagement/Add", "/Devices/View"}),
				fixture.administratorId);
	QCOMPARE(answer.errorMessage, QString());

	// From its own organization, from none and from one it is no member of
	const QByteArrayList permissions = {"/OrganizationManagement/Add", "/Devices/View", "/Devices/Edit"};
	QCOMPARE(fixture.SetPermissions(answer.tenantId, permissions, fixture.partnerOwnerId, answer.tenantId), QStringLiteral("Organization not found"));
	QVERIFY(!fixture.SetPermissions(answer.tenantId, permissions, fixture.partnerOwnerId, QByteArray()).isEmpty());
	QCOMPARE(fixture.Get(answer.tenantId, fixture.partnerOwnerId, answer.tenantId).errorMessage.value_or(QString()), QStringLiteral("Organization not found"));

	// The organization that sets up partners is not a partner of itself
	QCOMPARE(fixture.SetPermissions(CPartnerFixture::s_tenantId, permissions, fixture.administratorId), QStringLiteral("Organization not found"));

	// A user who may not create organizations
	fixture.users[fixture.administratorId].SetLocalPermissions(CPartnerFixture::s_productId, {"/Devices/View"});
	QCOMPARE(fixture.SetPermissions(answer.tenantId, permissions, fixture.administratorId), QStringLiteral("Permission denied: /OrganizationManagement/Add"));

	QCOMPARE(fixture.contracts.tenantManager->GetTenantPermissions(answer.tenantId), QByteArrayList({"/OrganizationManagement/Add", "/Devices/View"}));
}


void COrganizationLookupTest::testPartners_ThePersonNeedsBothRightsToTheContracts()
{
	CPartnerFixture fixture;
	const int tenantCount = fixture.CountTenants();
	const sdl::V1_0::imtauth::CCreatePartnerTenantInput input = fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"});

	fixture.SetMember(fixture.administratorId, CPartnerFixture::s_tenantId, {QByteArrayLiteral("/OrganizationManagement/Contracts/Edit")});
	QVERIFY(!fixture.Create(input, fixture.administratorId).errorMessage.isEmpty());

	fixture.SetMember(fixture.administratorId, CPartnerFixture::s_tenantId, {QByteArrayLiteral("/OrganizationManagement/Contracts/Sign")});
	QVERIFY(!fixture.Create(input, fixture.administratorId).errorMessage.isEmpty());

	QCOMPARE(fixture.CountTenants(), tenantCount);
	QCOMPARE(fixture.contracts.contracts->GetElementsCount(), 0);
}


void COrganizationLookupTest::testPartners_NoOrganizationIsLeftWithoutTheContract()
{
	CPartnerFixture fixture;
	const int tenantCount = fixture.CountTenants();

	sdl::V1_0::imtauth::CCreatePartnerTenantInput input = fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"});
	input.partnerRoleId = QByteArrayLiteral("unknownRole");
	const CPartnerFixture::Answer refused = fixture.Create(input, fixture.administratorId);
	QCOMPARE(refused.errorMessage, QStringLiteral("The role 'unknownRole' is not available for a party"));
	QVERIFY(refused.tenantId.isEmpty());
	QCOMPARE(fixture.CountTenants(), tenantCount);

	// The name is free again
	const CPartnerFixture::Answer answer = fixture.Create(
				fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"}),
				fixture.administratorId);
	QCOMPARE(answer.errorMessage, QString());

	const CPartnerFixture::Answer sameName = fixture.Create(
				fixture.MakeInput(QStringLiteral("Supplier"), {"/Devices/View"}),
				fixture.administratorId);
	QCOMPARE(sameName.errorMessage, QStringLiteral("An organization with this name already exists"));
}


void COrganizationLookupTest::testProposals_AUserProposesToAnOrganizationThatKnowsIt()
{
	CProposalFixture fixture;

	// A connected user and a member propose, from wherever they work
	const QString evaProposal = fixture.Propose("eva", QStringLiteral("  Supply  "));
	QVERIFY2(evaProposal.startsWith(QStringLiteral("proposal")), qPrintable(evaProposal));
	const imtauth::UserContractProposal* storedPtr = fixture.proposals->Find(evaProposal.toUtf8());
	QVERIFY(storedPtr != nullptr);
	QCOMPARE(storedPtr->name, QStringLiteral("Supply"));
	QCOMPARE(storedPtr->terms, QStringLiteral("Terms"));
	QCOMPARE(storedPtr->message, QStringLiteral("Please"));
	QCOMPARE(storedPtr->userId, QByteArrayLiteral("eva"));
	QCOMPARE(storedPtr->tenantId, CProposalFixture::s_tenantId);
	QCOMPARE(storedPtr->productId, QByteArrayLiteral("ProLife"));
	QVERIFY(fixture.Propose("boris", QStringLiteral("Overtime")).startsWith(QStringLiteral("proposal")));

	// One answer for an organization that does not know the user and for one that does not exist
	QCOMPARE(fixture.Propose("kira", QStringLiteral("Supply")), QStringLiteral("The user is not connected to the organization"));
	QCOMPARE(fixture.Propose("eva", QStringLiteral("Supply"), QStringLiteral("Terms"), QString(), "missing"), QStringLiteral("The user is not connected to the organization"));

	// What a proposal needs
	QCOMPARE(fixture.Propose(QByteArray(), QStringLiteral("Supply")), QStringLiteral("Nobody is signed in"));
	QCOMPARE(fixture.Propose("eva", QStringLiteral("Supply"), QStringLiteral("Terms"), QString(), QByteArray()), QStringLiteral("Give the organization"));
	QCOMPARE(fixture.Propose("eva", QStringLiteral("Supply"), QStringLiteral("Terms"), QString(), CProposalFixture::s_tenantId, QByteArray()), QStringLiteral("The product of the contract is required"));
	QCOMPARE(fixture.Propose("eva", QStringLiteral("   ")), QStringLiteral("Give the name of the contract, at most 200 characters"));
	QCOMPARE(fixture.Propose("eva", QString(201, QLatin1Char('n'))), QStringLiteral("Give the name of the contract, at most 200 characters"));
	QVERIFY(fixture.Propose("eva", QString(200, QLatin1Char('n'))).startsWith(QStringLiteral("proposal")));
	QCOMPARE(fixture.Propose("eva", QStringLiteral("Supply"), QString(20001, QLatin1Char('t'))), QStringLiteral("The terms are too long"));
	QCOMPARE(fixture.Propose("eva", QStringLiteral("Supply"), QStringLiteral("Terms"), QString(1001, QLatin1Char('m'))), QStringLiteral("The message is too long"));

	// A user has a few pending at a time; a storage that fails stores nothing
	fixture.proposals->pendingCount = 20;
	QCOMPARE(fixture.Propose("eva", QStringLiteral("Supply")), QStringLiteral("Too many proposals are pending"));
	fixture.proposals->pendingCount = 19;
	fixture.proposals->isWritable = false;
	QCOMPARE(fixture.Propose("eva", QStringLiteral("Supply")), QStringLiteral("The proposal could not be stored"));
	QCOMPARE(fixture.proposals->proposals.size(), 3);

	// The user lists its own ones of the product, a portion at most of 100
	QCOMPARE(fixture.MyProposals("eva", 500), QStringList({QStringLiteral("Supply:Pending"), QString(200, QLatin1Char('n')) + QStringLiteral(":Pending")}));
	QCOMPARE(fixture.proposals->listRequests.last().userId, QByteArrayLiteral("eva"));
	QVERIFY(fixture.proposals->listRequests.last().tenantId.isEmpty());
	QCOMPARE(fixture.proposals->listRequests.last().productId, QByteArrayLiteral("ProLife"));
	QCOMPARE(fixture.proposals->listRequests.last().count, 100);
	QCOMPARE(fixture.MyProposals("eva", -1, true).size(), 2);
	QVERIFY(fixture.proposals->listRequests.last().isPendingOnly);
	QCOMPARE(fixture.proposals->listRequests.last().count, 50);
	QCOMPARE(fixture.MyProposals("kira"), QStringList());
	QCOMPARE(fixture.MyProposals(QByteArray()), QStringList({QStringLiteral("Nobody is signed in")}));

	// The terms come with one proposal, to its user or to who views the contracts of the organization
	QCOMPARE(fixture.Read("eva", evaProposal.toUtf8()), QStringLiteral("Supply:Terms"));
	QCOMPARE(fixture.Read("anna", evaProposal.toUtf8(), CProposalFixture::s_tenantId), QStringLiteral("Supply:Terms"));
	QCOMPARE(fixture.Read("kira", evaProposal.toUtf8()), QStringLiteral("The proposal does not concern you"));
	QCOMPARE(fixture.Read("eva", "missing"), QStringLiteral("The proposal does not concern you"));
	QCOMPARE(fixture.Read("boris", evaProposal.toUtf8(), CProposalFixture::s_tenantId), QStringLiteral("Access denied: insufficient permissions to manage tenant"));
	QCOMPARE(fixture.Read("anna", evaProposal.toUtf8(), "missing"), QStringLiteral("Organization not found"));
}


void COrganizationLookupTest::testProposals_TheOrganizationAcceptsADraftOfAContractWithPeople()
{
	CProposalFixture fixture;
	const QByteArray proposalId = fixture.Propose("eva", QStringLiteral("Supply"), QStringLiteral("Deliver weekly"), QStringLiteral("For my shop")).toUtf8();
	QVERIFY(proposalId.startsWith("proposal"));

	// The organization lists them for who views its contracts, of the product of the request
	QCOMPARE(fixture.OrganizationProposals("anna"), QStringList({QStringLiteral("Supply:Pending")}));
	QCOMPARE(fixture.proposals->listRequests.last().tenantId, CProposalFixture::s_tenantId);
	QCOMPARE(fixture.proposals->listRequests.last().productId, QByteArrayLiteral("ProLife"));
	QVERIFY(fixture.proposals->listRequests.last().isPendingOnly);
	QCOMPARE(fixture.OrganizationProposals("eva"), QStringList({QStringLiteral("Access denied: insufficient permissions to manage tenant")}));
	QCOMPARE(fixture.OrganizationProposals("anna", QByteArray()), QStringList({QStringLiteral("Give the organization")}));

	// Who only views the contracts does not accept; another product does not see the proposal
	QCOMPARE(fixture.Accept("anna", proposalId), QStringLiteral("Access denied: insufficient permissions to manage tenant"));
	QCOMPARE(fixture.Accept("olga", proposalId, "OtherProduct"), QStringLiteral("The proposal does not concern you"));
	QCOMPARE(fixture.Accept("olga", "missing"), QStringLiteral("The proposal does not concern you"));
	QCOMPARE(fixture.contracts.contracts->GetElementsCount(), 0);

	// The acceptance makes a draft of a contract with people of the organization, the user in its list
	const QString accepted = fixture.Accept("olga", proposalId);
	QVERIFY2(accepted.startsWith(QStringLiteral("ok ")), qPrintable(accepted));
	const QByteArray contractId = accepted.mid(3).toUtf8();
	imtauth::IContractInfoUniquePtr contractPtr = fixture.contracts.manager->GetContract(contractId);
	QVERIFY(contractPtr.IsValid());
	QCOMPARE(contractPtr->GetInitiatorTenantId(), CProposalFixture::s_tenantId);
	QCOMPARE(contractPtr->GetProductId(), QByteArrayLiteral("ProLife"));
	QCOMPARE(contractPtr->GetCreatedByUserId(), QByteArrayLiteral("olga"));
	QCOMPARE(contractPtr->GetName(), QStringLiteral("Supply"));
	QCOMPARE(contractPtr->GetTerms(), QStringLiteral("Deliver weekly"));
	// The message is for the organization, not a part of the contract
	QVERIFY(contractPtr->GetDescription().isEmpty());
	QVERIFY(contractPtr->IsPersonalAcceptanceRequired());
	QVERIFY(imtauth::FindAudienceParty(*contractPtr) >= 0);
	QVERIFY(!contractPtr->GetSubmittedAt().isValid());
	QCOMPARE(fixture.contracts.audience->audiences.value(contractId), (QMap<QByteArray, int>{{"eva", 1}}));
	QCOMPARE(int(fixture.contracts.audience->addRequests.last().source), int(imtauth::ContractAudienceEntry::S_USER_REQUEST));

	// The proposal knows its draft; it is accepted once
	const imtauth::UserContractProposal* storedPtr = fixture.proposals->Find(proposalId);
	QCOMPARE(int(storedPtr->status), int(imtauth::UserContractProposal::S_ACCEPTED));
	QCOMPARE(storedPtr->contractId, contractId);
	QCOMPARE(storedPtr->respondedByUserId, QByteArrayLiteral("olga"));
	QCOMPARE(fixture.Accept("olga", proposalId), QStringLiteral("The proposal is not pending"));
	QCOMPARE(fixture.MyProposals("eva"), QStringList({QStringLiteral("Supply:Accepted")}));
	QCOMPARE(fixture.contracts.contracts->GetElementsCount(), 1);

	// The organization signs the draft as any contract: the user answers it
	const imtauth::ContractActor olga = {CProposalFixture::s_tenantId, "olga", QStringLiteral("Olga"), "ProLife"};
	QString error;
	QVERIFY2(fixture.contracts.Conclude(olga, contractId, error), qPrintable(error));
	const imtauth::ContractActor eva = {QByteArray(), "eva", QStringLiteral("Eva"), "ProLife"};
	QVERIFY2(fixture.contracts.manager->AnswerContract(eva, contractId, fixture.contracts.manager->GetContract(contractId)->GetRevision(), true, QString(), error), qPrintable(error));

	// A user the organization does not know any more: the draft goes, the proposal stays pending
	const QByteArray leftId = fixture.Propose("eva", QStringLiteral("Rent")).toUtf8();
	fixture.contracts.audience->eligibleUserIds.remove("eva");
	QCOMPARE(fixture.Accept("olga", leftId), QStringLiteral("The user is not connected to the organization any more"));
	QCOMPARE(fixture.contracts.contracts->GetElementsCount(), 1);
	QCOMPARE(int(fixture.proposals->Find(leftId)->status), int(imtauth::UserContractProposal::S_PENDING));
	fixture.contracts.audience->eligibleUserIds.insert("eva");

	// Answered meanwhile, or not stored: the draft goes
	fixture.proposals->isClosing = false;
	QCOMPARE(fixture.Accept("olga", leftId), QStringLiteral("The proposal is not pending"));
	QCOMPARE(fixture.contracts.contracts->GetElementsCount(), 1);
	fixture.proposals->isClosing = true;
	fixture.proposals->isWritable = false;
	QCOMPARE(fixture.Accept("olga", leftId), QStringLiteral("The proposal could not be changed"));
	QCOMPARE(fixture.contracts.contracts->GetElementsCount(), 1);
	QCOMPARE(int(fixture.proposals->Find(leftId)->status), int(imtauth::UserContractProposal::S_PENDING));
}


void COrganizationLookupTest::testProposals_DeclinedByTheOrganizationOrWithdrawnByTheUser()
{
	CProposalFixture fixture;
	const QByteArray supplyId = fixture.Propose("eva", QStringLiteral("Supply")).toUtf8();
	const QByteArray rentId = fixture.Propose("eva", QStringLiteral("Rent")).toUtf8();

	// The organization declines with its reason
	QCOMPARE(fixture.Decline("anna", supplyId), QStringLiteral("Access denied: insufficient permissions to manage tenant"));
	QCOMPARE(fixture.Decline("olga", supplyId, QString(1001, QLatin1Char('r'))), QStringLiteral("The reason is too long"));
	QCOMPARE(fixture.Decline("olga", supplyId, QStringLiteral("  Not now  ")), QStringLiteral("ok"));
	QCOMPARE(fixture.proposals->Find(supplyId)->reason, QStringLiteral("Not now"));
	QCOMPARE(int(fixture.proposals->Find(supplyId)->status), int(imtauth::UserContractProposal::S_DECLINED));
	QCOMPARE(fixture.Decline("olga", supplyId), QStringLiteral("The proposal is not pending"));
	QCOMPARE(fixture.contracts.contracts->GetElementsCount(), 0);

	// The user takes back its own pending one only
	QCOMPARE(fixture.Withdraw("eva", supplyId), QStringLiteral("The proposal is not pending"));
	QCOMPARE(fixture.Withdraw("kira", rentId), QStringLiteral("The proposal does not concern you"));
	QCOMPARE(fixture.Withdraw("olga", rentId), QStringLiteral("The proposal does not concern you"));
	QCOMPARE(fixture.Withdraw(QByteArray(), rentId), QStringLiteral("Nobody is signed in"));
	fixture.proposals->isClosing = false;
	QCOMPARE(fixture.Withdraw("eva", rentId), QStringLiteral("The proposal is not pending"));
	fixture.proposals->isClosing = true;
	QCOMPARE(fixture.Withdraw("eva", rentId), QStringLiteral("ok"));
	QCOMPARE(fixture.proposals->Find(rentId)->respondedByUserId, QByteArrayLiteral("eva"));
	QCOMPARE(fixture.MyProposals("eva"), QStringList({QStringLiteral("Supply:Declined"), QStringLiteral("Rent:Withdrawn")}));

	// Neither is accepted after its answer
	QCOMPARE(fixture.Accept("olga", rentId), QStringLiteral("The proposal is not pending"));
	QCOMPARE(fixture.Decline("olga", rentId), QStringLiteral("The proposal is not pending"));
	QCOMPARE(fixture.OrganizationProposals("olga"), QStringList());
}


void COrganizationLookupTest::testDelegatedAccess_TheListGivesThePermissionsOfTheContract()
{
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	CContractFixture fixture;
	fixture.AddSnapshot("ProLife");
	fixture.audience->eligibleUserIds = {"external", "signer", "waived"};
	QString error;
	const QByteArray contractId = fixture.CreateAudienceContract(actor, true, error);
	QVERIFY2(!contractId.isEmpty(), qPrintable(error));

	// The organization gives its list a permission of the product
	imtauth::IContractInfo::Allocation allocation;
	allocation.granteeTenantId = imtauth::GetAudiencePartyId(contractId);
	allocation.permissionIds = {"/Product/View"};
	QVERIFY2(fixture.manager->GiveAllocation(actor, contractId, allocation, error), qPrintable(error));

	imtauth::ContractAudienceAddRequest request;
	request.contractId = contractId;
	request.userIds = {"external", "signer"};
	imtauth::ContractAudienceChange change;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	request.userIds = {"waived"};
	request.acceptanceRequired = 0;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));

	CMembershipFixture memberships;
	icomp::TSimSharedComponentPtr<CTestCollectionComp> users, groups;
	users->InitComponent();
	groups->InitComponent();
	imtauth::CIdentifiableUserInfo user;
	for (const QByteArray& userId : {QByteArray("external"), QByteArray("signer"), QByteArray("waived")}){
		QCOMPARE(users->AddObject("User", user, userId), userId);
	}

	icomp::TSimComponentWrap<imtauth::CContractDelegatedAccessComp> access;
	access.SetRef("ContractProvider", fixture.manager);
	access.SetRef("MembershipManager", memberships.manager);
	access.SetRef("UserCollection", users);
	access.SetRef("GroupCollection", groups);
	access.SetRef("TenantManager", fixture.tenantManager);
	access.SetRef("ContractAudience", fixture.audience);
	icomp::TSimSharedComponentPtr<CTestContractGrantProviderComp> grants;
	grants->InitComponent();
	access.SetRef("GrantProvider", grants);
	access.InitComponent();

	// Before the conclusion the list has nothing
	bool isRead = false;
	QVERIFY(access.GetDelegatedPermissions("external", tenantId, "ProLife", &isRead).isEmpty());
	QVERIFY(isRead);

	QVERIFY2(fixture.Conclude(actor, contractId, error), qPrintable(error));
	const int revision = fixture.manager->GetContract(contractId)->GetRevision();
	QVERIFY2(fixture.manager->AnswerContract({QByteArray(), "signer", {}, "ProLife"}, contractId, revision, true, QString(), error), qPrintable(error));
	QVERIFY2(fixture.manager->AnswerContract({QByteArray(), "external", {}, "ProLife"}, contractId, revision, false, QStringLiteral("No"), error), qPrintable(error));

	// The user who accepted, and the one whose entry needs no acceptance, work in the organization without being its members
	QCOMPARE(access.GetDelegatedPermissions("signer", tenantId, "ProLife", &isRead), QByteArrayList({"/Product/View"}));
	QVERIFY(isRead);
	QCOMPARE(access.GetDelegatingTenantIds("signer", "ProLife", &isRead), QByteArrayList({tenantId}));
	QVERIFY(isRead);
	QVERIFY(access.HasDelegatedAccess("signer", tenantId, "ProLife", &isRead));
	QCOMPARE(access.GetDelegatedPermissions("waived", tenantId, "ProLife"), QByteArrayList({"/Product/View"}));

	// A refusal, another product or a user taken out of the list give nothing
	QVERIFY(access.GetDelegatedPermissions("external", tenantId, "ProLife").isEmpty());
	QVERIFY(!access.HasDelegatedAccess("external", tenantId, "ProLife"));
	QVERIFY(access.GetDelegatedPermissions("signer", tenantId, "Puma").isEmpty());
	QVERIFY2(fixture.manager->RemoveContractAudience(actor, contractId, {"signer"}, change, error), qPrintable(error));
	QVERIFY(access.GetDelegatedPermissions("signer", tenantId, "ProLife").isEmpty());
	QVERIFY(access.GetDelegatingTenantIds("signer", "ProLife").isEmpty());

	// The grants the contracts give to the groups of a member of another organization
	const QByteArray homeTenantId = "22222222-2222-4222-8222-222222222222";
	const QByteArray memberId = "33333333-3333-4333-8333-333333333333";
	imtauth::CIdentifiableUserGroupInfo group;
	QCOMPARE(groups->AddObject("UserGroup", group, "group"), QByteArray("group"));
	imtauth::CIdentifiableUserInfo member;
	member.AddToGroup("group");
	QCOMPARE(users->AddObject("User", member, memberId), memberId);
	QVERIFY(!memberships.Add(memberId, homeTenantId).isEmpty());
	grants->stored = {{tenantId, homeTenantId, {"/Product/View", "/NotOfTheGrantor/Edit"}}};
	QCOMPARE(access.GetDelegatedPermissions(memberId, tenantId, "ProLife", &isRead), QByteArrayList({"/Product/View"}));
	QVERIFY(isRead);

	// Grants that cannot be read give nothing, and the failure is reported
	grants->isReadable = false;
	QVERIFY(access.GetDelegatedPermissions(memberId, tenantId, "ProLife", &isRead).isEmpty());
	QVERIFY(!isRead);
	QVERIFY(!access.HasDelegatedAccess(memberId, tenantId, "ProLife", &isRead));
	QVERIFY(!isRead);
	grants->isReadable = true;

	// The organization gives no more than it holds now
	imtbase::IObjectCollection::DataPtr tenantDataPtr;
	QVERIFY(fixture.tenantCollection->GetObjectData(tenantId, tenantDataPtr));
	imtauth::ITenantInfo* tenantPtr = dynamic_cast<imtauth::ITenantInfo*>(tenantDataPtr.GetPtr());
	QVERIFY(tenantPtr != nullptr);
	tenantPtr->SetTenantPermissions({"/OtherProduct/Edit"});
	QVERIFY(fixture.tenantCollection->SetObjectData(tenantId, *tenantPtr));
	QVERIFY(access.GetDelegatedPermissions("waived", tenantId, "ProLife").isEmpty());

	// A list that cannot be read is reported
	fixture.audience->isReadable = false;
	access.GetDelegatedPermissions("waived", tenantId, "ProLife", &isRead);
	QVERIFY(!isRead);
}


void COrganizationLookupTest::testNotifications_TheListReceivesTheOffers()
{
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	CContractFixture fixture;
	fixture.audience->eligibleUserIds = {"u1", "u2", "u3", "u4"};
	CMembershipFixture memberships;
	icomp::TSimSharedComponentPtr<CTestNotificationSenderComp> sender;
	sender->InitComponent();

	icomp::TSimComponentWrap<imtauthgql::CContractNotificationPublisherComp> publisher;
	publisher.SetRef("ContractManager", fixture.manager);
	publisher.SetRef("TenantManager", fixture.tenantManager);
	publisher.SetRef("MembershipManager", memberships.manager);
	publisher.SetRef("NotificationSender", sender);
	publisher.SetRef("ContractAudience", fixture.audience);
	publisher.InitComponent();

	// A contract that needs the acceptance offers its terms to its list
	QString error;
	const QByteArray requiredId = fixture.CreateAudienceContract(actor, true, error);
	QVERIFY2(!requiredId.isEmpty(), qPrintable(error));
	imtauth::ContractAudienceAddRequest request;
	request.contractId = requiredId;
	request.userIds = {"u1", "u2"};
	imtauth::ContractAudienceChange change;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	QVERIFY2(fixture.Conclude(actor, requiredId, error), qPrintable(error));
	QCOMPARE(Sorted(sender->TakeRecipients(imtauthgql::TenantNotification::s_contractTermsOffered)), QByteArrayList({"u1", "u2"}));
	// The user answers it as its own contract, not in the editor of the organization, and sees it in every space:
	// a user of the list need not work in the organization
	QCOMPARE(sender->subjectTypes.value(imtauthgql::TenantNotification::s_contractTermsOffered), QByteArray("UserContract"));
	QCOMPARE(sender->tenantIds.value(imtauthgql::TenantNotification::s_contractTermsOffered), QByteArray());

	// An answer takes the offer back from its user, wherever it was
	const int revision = fixture.manager->GetContract(requiredId)->GetRevision();
	QVERIFY2(fixture.manager->AnswerContract({QByteArray(), "u1", {}, "ProLife"}, requiredId, revision, true, QString(), error), qPrintable(error));
	QVERIFY(sender->withdrawn.contains(qMakePair(QByteArray("|contract-terms:") + requiredId, QByteArrayList({"u1"}))));
	QVERIFY(sender->withdrawn.contains(qMakePair(tenantId + QByteArray("|contract-terms:") + requiredId, QByteArrayList({"u1"}))));
	fixture.audience->answeredKeys.insert(requiredId + ".u1");

	// A contract that signs its users by itself offers its terms only to the entries that need the acceptance
	const QByteArray automaticId = fixture.CreateAudienceContract(actor, false, error);
	QVERIFY2(!automaticId.isEmpty(), qPrintable(error));
	QVERIFY2(fixture.Conclude(actor, automaticId, error), qPrintable(error));
	request.contractId = automaticId;
	request.userIds = {"u3"};
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	request.userIds = {"u4"};
	request.acceptanceRequired = 1;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	QCOMPARE(sender->TakeRecipients(imtauthgql::TenantNotification::s_contractTermsOffered), QByteArrayList({"u4"}));
	// An entry that needs no acceptance is told in its personal inbox that the contract binds it
	QCOMPARE(sender->TakeRecipients(imtauthgql::TenantNotification::s_contractAudienceIncluded), QByteArrayList({"u3"}));
	QCOMPARE(sender->subjectTypes.value(imtauthgql::TenantNotification::s_contractAudienceIncluded), QByteArray("UserContract"));
	QCOMPARE(sender->tenantIds.value(imtauthgql::TenantNotification::s_contractAudienceIncluded), QByteArray());
	QCOMPARE(sender->groupKeys.value(imtauthgql::TenantNotification::s_contractAudienceIncluded), QByteArray("included:") + automaticId);
	QVERIFY(sender->withdrawn.contains(qMakePair(QByteArray("|included:") + automaticId, QByteArrayList({"u3"}))));

	// A user taken out of the list loses its offer when the offers are checked again; the others keep theirs
	request.contractId = requiredId;
	QVERIFY2(fixture.manager->RemoveContractAudience(actor, requiredId, {"u2"}, change, error), qPrintable(error));
	// The list keeps its offers in the personal inboxes; the inbox of the organization keeps none of them
	QTRY_VERIFY_WITH_TIMEOUT(sender->retainedByKey.contains(QByteArray("|contract-terms:") + automaticId), 5000);
	QVERIFY(sender->retainedByKey.contains(QByteArray("|contract-terms:") + requiredId));
	QVERIFY(sender->retainedByKey.value(QByteArray("|contract-terms:") + requiredId).isEmpty());
	QCOMPARE(sender->retainedByKey.value(QByteArray("|contract-terms:") + automaticId), QByteArrayList({"u4"}));
	QVERIFY(sender->retainedByKey.contains(tenantId + QByteArray("|contract-terms:") + automaticId));
	QVERIFY(sender->retainedByKey.value(tenantId + QByteArray("|contract-terms:") + automaticId).isEmpty());
}


void COrganizationLookupTest::testNotifications_TheListLearnsTheNoticeAndItsRevocation()
{
	namespace tn = imtauthgql::TenantNotification;

	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	CContractFixture fixture;
	fixture.audience->eligibleUserIds = {"u1", "u2"};
	CMembershipFixture memberships;
	icomp::TSimSharedComponentPtr<CTestNotificationSenderComp> sender;
	sender->InitComponent();

	icomp::TSimComponentWrap<imtauthgql::CContractNotificationPublisherComp> publisher;
	publisher.SetRef("ContractManager", fixture.manager);
	publisher.SetRef("TenantManager", fixture.tenantManager);
	publisher.SetRef("MembershipManager", memberships.manager);
	publisher.SetRef("NotificationSender", sender);
	publisher.SetRef("ContractAudience", fixture.audience);
	publisher.InitComponent();

	QString error;
	const QByteArray contractId = fixture.CreateAudienceContract(actor, false, error);
	QVERIFY2(!contractId.isEmpty(), qPrintable(error));
	// A notice leaves time to revoke it
	imtauth::IContractInfoUniquePtr draftPtr = fixture.manager->GetContract(contractId);
	QVERIFY(draftPtr.IsValid());
	draftPtr->SetTerminationNoticeDays(30);
	QVERIFY2(fixture.manager->UpdateContract(actor, *draftPtr, draftPtr->GetRevision(), error), qPrintable(error));
	imtauth::ContractAudienceAddRequest request;
	request.contractId = contractId;
	request.userIds = {"u1", "u2"};
	request.acceptanceRequired = 0;
	imtauth::ContractAudienceChange change;
	QVERIFY2(fixture.manager->AddContractAudience(actor, request, change, error), qPrintable(error));
	QVERIFY2(fixture.Conclude(actor, contractId, error), qPrintable(error));
	// The users it binds without an answer learn at its conclusion that they are in it
	QCOMPARE(Sorted(sender->TakeRecipients(tn::s_contractAudienceIncluded)), QByteArrayList({"u1", "u2"}));
	QVERIFY(sender->TakeRecipients(tn::s_contractTermsOffered).isEmpty());
	// A reminder asks only who must answer: the users bound without an answer are not told again
	QVERIFY2(fixture.manager->RemindContractMembers(actor, contractId, error), qPrintable(error));
	QVERIFY(sender->TakeRecipients(tn::s_contractAudienceIncluded).isEmpty());

	// The users of the list learn when the contract ends, in their personal inbox, under the key of the notice
	QVERIFY2(fixture.manager->GiveNotice(actor, contractId, QStringLiteral("Reason"), false, error), qPrintable(error));
	QCOMPARE(Sorted(sender->TakeRecipients(tn::s_userContractNoticeGiven)), QByteArrayList({"u1", "u2"}));
	QCOMPARE(sender->tenantIds.value(tn::s_userContractNoticeGiven), QByteArray());
	QCOMPARE(sender->groupKeys.value(tn::s_userContractNoticeGiven), imtauthgql::ContractNotificationPlan::GetNoticeGroupKey(contractId, tenantId));
	QVERIFY(sender->TakeRecipients(tn::s_contractTermsOffered).isEmpty());

	// The revocation takes the notice back from them and tells them the contract goes on
	sender->withdrawn.clear();
	QVERIFY2(fixture.manager->RevokeNotice(actor, contractId, error), qPrintable(error));
	QCOMPARE(Sorted(sender->TakeRecipients(tn::s_contractNoticeRevoked)), QByteArrayList({"u1", "u2"}));
	QCOMPARE(sender->tenantIds.value(tn::s_contractNoticeRevoked), QByteArray());
	QCOMPARE(sender->subjectTypes.value(tn::s_contractNoticeRevoked), QByteArray("UserContract"));
	QByteArrayList withdrawnUsers;
	for (const QPair<QByteArray, QByteArrayList>& withdrawal : std::as_const(sender->withdrawn)){
		if (withdrawal.first == QByteArray("|") + imtauthgql::ContractNotificationPlan::GetNoticeGroupKey(contractId, tenantId)){
			withdrawnUsers += withdrawal.second;
		}
	}
	QCOMPARE(Sorted(withdrawnUsers), QByteArrayList({"u1", "u2"}));
}


void COrganizationLookupTest::testContracts_UserContractsComeWithTheGroupsOfTheUser()
{
	imtauth::UserContractListRequest request;
	request.userId = "user";
	imtauth::UserContractPage page;
	CContractFixture fixture;
	imtauth::CIdentifiableUserGroupInfo leaf, root;
	QVERIFY(leaf.AddParentGroup("root"));
	QCOMPARE(fixture.groups->AddObject("UserGroup", leaf, "leaf"), QByteArray("leaf"));
	QCOMPARE(fixture.groups->AddObject("UserGroup", root, "root"), QByteArray("root"));
	QCOMPARE(fixture.groups->AddObject("UserGroup", root, "other"), QByteArray("other"));
	imtauth::CIdentifiableUserInfo user;
	user.AddToGroup("leaf");
	QCOMPARE(fixture.users->AddObject("User", user, "user"), QByteArray("user"));
	imtauth::CIdentifiableUserInfo loner;
	QCOMPARE(fixture.users->AddObject("User", loner, "loner"), QByteArray("loner"));

	imtauth::UserContract contract;
	contract.contractId = "c1";
	fixture.userContracts->result.contracts = {contract};
	fixture.userContracts->result.totalCount = 7;
	fixture.userContracts->result.unansweredCount = 2;

	// The groups are the ones of the user with their parents, whatever the request gives; the rest goes as it is
	request.groupIds = {"other"};
	request.productId = "ProLife";
	request.contractId = "c1";
	request.text = QStringLiteral("Terms");
	request.answer = int(imtauth::ContractAudienceEntry::A_DECLINED);
	request.offset = 3;
	request.count = 4;
	QVERIFY(fixture.manager->ListUserContracts(request, page));
	QCOMPARE(page.contracts.size(), 1);
	QCOMPARE(page.contracts.constFirst().contractId, QByteArray("c1"));
	QCOMPARE(page.totalCount, 7);
	QCOMPARE(page.unansweredCount, 2);
	QCOMPARE(fixture.userContracts->requests.size(), 1);
	const imtauth::UserContractListRequest& sent = fixture.userContracts->requests.constFirst();
	QCOMPARE(sent.userId, QByteArray("user"));
	QCOMPARE(sent.groupIds, QByteArrayList({"leaf", "root"}));
	QCOMPARE(sent.productId, QByteArray("ProLife"));
	QCOMPARE(sent.contractId, QByteArray("c1"));
	QCOMPARE(sent.text, QStringLiteral("Terms"));
	QCOMPARE(sent.answer, int(imtauth::ContractAudienceEntry::A_DECLINED));
	QCOMPARE(sent.offset, 3);
	QCOMPARE(sent.count, 4);

	// A user without groups still has the contracts of its lists
	request.userId = "loner";
	QVERIFY(fixture.manager->ListUserContracts(request, page));
	QVERIFY(fixture.userContracts->requests.constLast().groupIds.isEmpty());

	// An unknown user, nobody, a provider that fails
	request.userId = "unknown";
	QVERIFY(!fixture.manager->ListUserContracts(request, page));
	QVERIFY(page.contracts.isEmpty());
	request.userId.clear();
	QVERIFY(!fixture.manager->ListUserContracts(request, page));
	QCOMPARE(fixture.userContracts->requests.size(), 2);
	request.userId = "user";
	fixture.userContracts->isReadable = false;
	QVERIFY(!fixture.manager->ListUserContracts(request, page));
}


// Documents of the personal spaces

namespace
{


/// The share of a document of the personal space of the user, given under the contract with people
imtauth::CIdentifiableDocumentShareInfo PersonalShareOf(
			const QByteArray& entityId,
			const QByteArray& userId,
			const QByteArray& tenantId,
			const QByteArray& contractId = QByteArray())
{
	imtauth::CIdentifiableDocumentShareInfo retVal = ShareOf(entityId, userId, tenantId, contractId);
	retVal.SetOwnerTenantName(QStringLiteral("User ") + QString::fromUtf8(userId));

	return retVal;
}


} // namespace


void COrganizationLookupTest::testPersonalShare_GivesTheDocumentToTheOrganizationBindingTheUser()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray contractId = NewId();
	const QByteArray userId = NewId();
	fixture.Relationships().SetAudienceContract(tenantId, contractId);
	fixture.Relationships().SetBoundUser(contractId, userId, true);

	// The organization binding the user is the one to give documents to, under its contract with people
	bool isRead = false;
	const imtauth::RelatedTenantInfos targets = fixture.Manager().GetShareTargets(userId, &isRead, imtbase::TT_USER);
	QVERIFY(isRead);
	QCOMPARE(targets.size(), 1);
	QCOMPARE(targets.first().tenantId, tenantId);
	QCOMPARE(targets.first().sharingContractIds, QByteArrayList({contractId}));

	// Without a contract the share takes the first one binding the user; the name of the user comes with the request
	const QByteArray entityId = NewId();
	QString errorMessage;
	const QByteArray shareId = fixture.Manager().ShareDocument(PersonalShareOf(entityId, userId, tenantId), &errorMessage, imtbase::TT_USER);
	QVERIFY2(!shareId.isEmpty(), qPrintable(errorMessage));

	const imtauth::IDocumentShareInfoUniquePtr storedPtr = fixture.Stored(shareId);
	QCOMPARE(storedPtr->GetContractId(), contractId);
	QCOMPARE(storedPtr->GetStatus(), imtauth::IDocumentShareInfo::DSS_ACTIVE);
	QCOMPARE(storedPtr->GetOwnerTenantName(), QStringLiteral("User ") + QString::fromUtf8(userId));

	// One key for the documents of all the users of the contract
	QCOMPARE(fixture.Manager().GetEffectiveShareKeys(tenantId), QByteArrayList({imtauth::MakeUserShareKey(contractId)}));
	QVERIFY(fixture.Manager().IsShareEffective(*storedPtr, tenantId));
	QVERIFY(fixture.Manager().IsShareEffective(*storedPtr, userId, imtbase::TT_USER));

	// The organization sees whose document it got
	imtauth::CTenantFilterParam memberFilter;
	memberFilter.SetTenantId(tenantId);
	const imtauth::DocumentSharingInfo sharingInfo = fixture.Manager().GetDocumentSharingInfo(entityId, memberFilter);
	QCOMPARE(sharingInfo.accessLevel, imtauth::IDocumentShareInfo::DAL_VIEW);
	QCOMPARE(sharingInfo.contractIds, QByteArrayList({contractId}));
	QCOMPARE(sharingInfo.ownerTenantId, userId);

	// The user sees the contract it gave the document under, without reading the relationships of an organization
	const int readCount = fixture.Relationships().GetReadCount();
	imtauth::CTenantFilterParam userFilter;
	userFilter.SetTenantId(userId);
	userFilter.SetTenantType(imtbase::TT_USER);
	const imtauth::DocumentSharingInfo ownInfo = fixture.Manager().GetDocumentSharingInfo(entityId, userFilter);
	QCOMPARE(ownInfo.contractIds, QByteArrayList({contractId}));
	QCOMPARE(ownInfo.accessLevel, imtauth::IDocumentShareInfo::DAL_NONE);
	QCOMPARE(fixture.Relationships().GetReadCount(), readCount);

	// The contract ends: the document gives nothing, the share stays
	fixture.Relationships().SetAudienceContract(tenantId, contractId, false);
	{
		istd::CChangeNotifier notifier(&fixture.Manager());
	}

	QVERIFY(!fixture.Manager().IsShareEffective(*storedPtr, tenantId));
	QVERIFY(!fixture.Manager().IsShareEffective(*storedPtr, userId, imtbase::TT_USER));
	QCOMPARE(fixture.StoredShareIds(), QByteArrayList({shareId}));
}


void COrganizationLookupTest::testPersonalShare_RefusesAUserTheContractDoesNotBind()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray contractId = NewId();
	const QByteArray boundUserId = NewId();
	const QByteArray otherUserId = NewId();
	fixture.Relationships().SetAudienceContract(tenantId, contractId);
	fixture.Relationships().SetBoundUser(contractId, boundUserId, true);

	QString errorMessage;
	QVERIFY(!fixture.Manager().CanShare(otherUserId, tenantId, contractId, &errorMessage, imtbase::TT_USER));
	QVERIFY(!errorMessage.isEmpty());

	errorMessage.clear();
	QVERIFY(fixture.Manager().ShareDocument(PersonalShareOf(NewId(), otherUserId, tenantId, contractId), &errorMessage, imtbase::TT_USER).isEmpty());
	QVERIFY(!errorMessage.isEmpty());

	// A user is no organization: as one it has no contracts
	errorMessage.clear();
	QVERIFY(!fixture.Manager().CanShare(boundUserId, tenantId, contractId, &errorMessage));
	QVERIFY(!errorMessage.isEmpty());

	// Another contract of the organization does not take the documents of the users of this one
	errorMessage.clear();
	QVERIFY(!fixture.Manager().CanShare(boundUserId, tenantId, NewId(), &errorMessage, imtbase::TT_USER));
	QVERIFY(fixture.Manager().CanShare(boundUserId, tenantId, contractId, &errorMessage, imtbase::TT_USER));
	QVERIFY(fixture.StoredShareIds().isEmpty());
}


void COrganizationLookupTest::testPersonalShare_SuspendedAndResumedWhenThePeopleChange()
{
	// The contracts are read again by every request: only a change of the people makes the owners be checked
	CShareFixture fixture(0);

	const QByteArray tenantId = NewId();
	const QByteArray contractId = NewId();
	const QByteArray userId = NewId();
	const QByteArray otherUserId = NewId();
	fixture.Relationships().SetAudienceContract(tenantId, contractId);
	fixture.Relationships().SetBoundUser(contractId, userId, true);
	fixture.Relationships().SetBoundUser(contractId, otherUserId, true);

	QString errorMessage;
	const QByteArray shareId = fixture.Manager().ShareDocument(PersonalShareOf(NewId(), userId, tenantId, contractId), &errorMessage, imtbase::TT_USER);
	const QByteArray otherShareId = fixture.Manager().ShareDocument(PersonalShareOf(NewId(), otherUserId, tenantId, contractId), &errorMessage, imtbase::TT_USER);
	QVERIFY2(!shareId.isEmpty() && !otherShareId.isEmpty(), qPrintable(errorMessage));

	// The first reading goes through the documents once, with one question for both owners
	const int initialReadCount = fixture.Relationships().GetBoundAudienceReadCount();
	QCOMPARE(fixture.Manager().GetEffectiveShareKeys(tenantId), QByteArrayList({imtauth::MakeUserShareKey(contractId)}));
	QCOMPARE(fixture.Relationships().GetBoundAudienceReadCount(), initialReadCount + 1);
	fixture.Manager().GetEffectiveShareKeys(tenantId);
	QCOMPARE(fixture.Relationships().GetBoundAudienceReadCount(), initialReadCount + 1);

	// The user leaves the list: its document is suspended, the one of the other user stays
	fixture.Relationships().SetBoundUser(contractId, userId, false);
	fixture.Manager().GetEffectiveShareKeys(tenantId);
	QCOMPARE(fixture.Relationships().GetBoundAudienceReadCount(), initialReadCount + 2);
	QCOMPARE(fixture.Stored(shareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_SUSPENDED);
	QCOMPARE(fixture.Stored(otherShareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_ACTIVE);
	QVERIFY(!fixture.Manager().IsShareEffective(*fixture.Stored(shareId), tenantId));
	QVERIFY(!fixture.Manager().IsShareEffective(*fixture.Stored(shareId), userId, imtbase::TT_USER));

	// The user is bound again: the document comes back
	fixture.Relationships().SetBoundUser(contractId, userId, true);
	fixture.Manager().GetEffectiveShareKeys(tenantId);
	QCOMPARE(fixture.Stored(shareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_ACTIVE);
	QVERIFY(fixture.Manager().IsShareEffective(*fixture.Stored(shareId), tenantId));

	// A declined document stays declined, whatever the people do
	QVERIFY(fixture.Manager().SetShareStatus({otherShareId}, imtauth::IDocumentShareInfo::DSS_DECLINED));
	fixture.Relationships().SetBoundUser(contractId, otherUserId, false);
	fixture.Manager().GetEffectiveShareKeys(tenantId);
	QCOMPARE(fixture.Stored(otherShareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_DECLINED);
}


void COrganizationLookupTest::testPersonalShare_FailedCheckOfThePeopleIsTriedAgain()
{
	CShareFixture fixture(0);

	const QByteArray tenantId = NewId();
	const QByteArray contractId = NewId();
	const QByteArray userId = NewId();
	fixture.Relationships().SetAudienceContract(tenantId, contractId);
	fixture.Relationships().SetBoundUser(contractId, userId, true);

	QString errorMessage;
	const QByteArray shareId = fixture.Manager().ShareDocument(PersonalShareOf(NewId(), userId, tenantId, contractId), &errorMessage, imtbase::TT_USER);
	QVERIFY2(!shareId.isEmpty(), qPrintable(errorMessage));
	fixture.Manager().GetEffectiveShareKeys(tenantId);

	// The shares cannot be read when the people change: nothing changes, and the next reading goes through them
	fixture.Relationships().SetBoundUser(contractId, userId, false);
	fixture.Collection().SetLoadFailingIds({shareId});
	fixture.Manager().GetEffectiveShareKeys(tenantId);
	fixture.Collection().SetLoadFailingIds({});
	QCOMPARE(fixture.Stored(shareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_ACTIVE);

	fixture.Manager().GetEffectiveShareKeys(tenantId);
	QCOMPARE(fixture.Stored(shareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_SUSPENDED);
}


void COrganizationLookupTest::testPersonalShare_AcceptedAsSuspendedWhileTheUserIsNotBound()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray contractId = NewId();
	const QByteArray userId = NewId();
	fixture.Relationships().SetAudienceContract(tenantId, contractId);
	fixture.Relationships().SetBoundUser(contractId, userId, true);

	QString errorMessage;
	const QByteArray shareId = fixture.Manager().ShareDocument(PersonalShareOf(NewId(), userId, tenantId, contractId), &errorMessage, imtbase::TT_USER);
	QVERIFY2(!shareId.isEmpty(), qPrintable(errorMessage));
	QVERIFY(fixture.Manager().SetShareStatus({shareId}, imtauth::IDocumentShareInfo::DSS_DECLINED));

	// The organization accepts the declined document of a user that left the list meanwhile
	fixture.Relationships().SetBoundUser(contractId, userId, false);
	QVERIFY(fixture.Manager().SetShareStatus({shareId}, imtauth::IDocumentShareInfo::DSS_ACTIVE));
	QCOMPARE(fixture.Stored(shareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_SUSPENDED);

	// Once the user is bound, accepting it activates it
	fixture.Relationships().SetBoundUser(contractId, userId, true);
	QVERIFY(fixture.Manager().SetShareStatus({shareId}, imtauth::IDocumentShareInfo::DSS_ACTIVE));
	QCOMPARE(fixture.Stored(shareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_ACTIVE);

	// The people cannot be read: the document is not accepted blindly
	QVERIFY(fixture.Manager().SetShareStatus({shareId}, imtauth::IDocumentShareInfo::DSS_DECLINED));
	fixture.Relationships().SetReadable(false);
	QVERIFY(!fixture.Manager().SetShareStatus({shareId}, imtauth::IDocumentShareInfo::DSS_ACTIVE));
	QCOMPARE(fixture.Stored(shareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_DECLINED);
}


void COrganizationLookupTest::testPersonalShare_GivingItAgainEndsTheSuspension()
{
	CShareFixture fixture(0);

	const QByteArray tenantId = NewId();
	const QByteArray contractId = NewId();
	const QByteArray userId = NewId();
	const QByteArray entityId = NewId();
	fixture.Relationships().SetAudienceContract(tenantId, contractId);
	fixture.Relationships().SetBoundUser(contractId, userId, true);

	QString errorMessage;
	const QByteArray shareId = fixture.Manager().ShareDocument(PersonalShareOf(entityId, userId, tenantId, contractId), &errorMessage, imtbase::TT_USER);
	QVERIFY2(!shareId.isEmpty(), qPrintable(errorMessage));

	fixture.Relationships().SetBoundUser(contractId, userId, false);
	fixture.Manager().GetEffectiveShareKeys(tenantId);
	QCOMPARE(fixture.Stored(shareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_SUSPENDED);

	// Not bound, the user cannot give it again
	QVERIFY(fixture.Manager().ShareDocument(PersonalShareOf(entityId, userId, tenantId, contractId), &errorMessage, imtbase::TT_USER).isEmpty());

	// Bound again, giving it again resumes it at once, before the organization reads its contracts
	fixture.Relationships().SetBoundUser(contractId, userId, true);
	imtauth::CIdentifiableDocumentShareInfo share = PersonalShareOf(entityId, userId, tenantId, contractId);
	share.SetAccessLevel(imtauth::IDocumentShareInfo::DAL_EDIT);
	QCOMPARE(fixture.Manager().ShareDocument(share, &errorMessage, imtbase::TT_USER), shareId);
	QCOMPARE(fixture.Stored(shareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_ACTIVE);
	QCOMPARE(fixture.Stored(shareId)->GetAccessLevel(), imtauth::IDocumentShareInfo::DAL_EDIT);
}


void COrganizationLookupTest::testPersonalShare_TheOrganizationKnowsTheTitlesOfItsContractsWithPeople()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray contractId = NewId();
	const QByteArray endedContractId = NewId();
	fixture.Relationships().SetAudienceContract(tenantId, contractId);
	fixture.Relationships().SetAudienceContract(tenantId, endedContractId, false);
	fixture.Relationships().SetAudienceContract(NewId(), NewId());

	// The contracts in force of the organization only: the documents of their users come under them
	bool isRead = false;
	const QList<imtauth::ContractTitle> titles = fixture.Manager().GetAudienceContractTitles(tenantId, &isRead);
	QVERIFY(isRead);
	QCOMPARE(titles.size(), 1);
	QCOMPARE(titles.first().contractId, contractId);
	QCOMPARE(titles.first().name, QStringLiteral("People ") + QString::fromUtf8(contractId));

	// Contracts that could not be read are told so
	fixture.Relationships().SetReadable(false);
	QVERIFY(fixture.Manager().GetAudienceContractTitles(tenantId, &isRead).isEmpty());
	QVERIFY(!isRead);
	QVERIFY(fixture.Manager().GetAudienceContractTitles(QByteArray(), &isRead).isEmpty());
	QVERIFY(!isRead);
}


void COrganizationLookupTest::testPersonalShare_TheListOfSharesFollowsThePeopleAtOnce()
{
	// The contracts are reused for a while by the checks of the access, not by the list of the shares
	CShareFixture fixture(600);

	const QByteArray tenantId = NewId();
	const QByteArray contractId = NewId();
	const QByteArray userId = NewId();
	fixture.Relationships().SetAudienceContract(tenantId, contractId);
	fixture.Relationships().SetBoundUser(contractId, userId, true);

	QString errorMessage;
	const QByteArray shareId = fixture.Manager().ShareDocument(PersonalShareOf(NewId(), userId, tenantId, contractId), &errorMessage, imtbase::TT_USER);
	QVERIFY2(!shareId.isEmpty(), qPrintable(errorMessage));
	fixture.Manager().GetEffectiveShareKeys(tenantId);

	// The user leaves the list: the access reuses what it read, the list of the shares reads the contracts again
	fixture.Relationships().SetBoundUser(contractId, userId, false);
	fixture.Manager().GetEffectiveShareKeys(tenantId);
	QCOMPARE(fixture.Stored(shareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_ACTIVE);
	fixture.Manager().RemoveUnrelatedShares(tenantId);
	QCOMPARE(fixture.Stored(shareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_SUSPENDED);

	// The user is bound again: the next list shows the document again
	fixture.Relationships().SetBoundUser(contractId, userId, true);
	fixture.Manager().RemoveUnrelatedShares(tenantId);
	QCOMPARE(fixture.Stored(shareId)->GetStatus(), imtauth::IDocumentShareInfo::DSS_ACTIVE);
}


void COrganizationLookupTest::testPersonalShare_FollowsTheDistributionOfTheContract()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray contractId = NewId();
	const QByteArray userId = NewId();
	const QByteArray groupId = NewId();
	const QByteArray entityId = NewId();
	fixture.Relationships().SetAudienceContract(tenantId, contractId);
	fixture.Relationships().SetBoundUser(contractId, userId, true);
	fixture.Relationships().SetDistribution(tenantId, contractId, imtauth::IDocumentShareInfo::DDM_GROUPS, {groupId});

	QString errorMessage;
	QVERIFY2(!fixture.Manager().ShareDocument(PersonalShareOf(entityId, userId, tenantId, contractId), &errorMessage, imtbase::TT_USER).isEmpty(), qPrintable(errorMessage));

	imtauth::CTenantFilterParam memberFilter;
	memberFilter.SetTenantId(tenantId);
	memberFilter.SetUserGroupIds({groupId}, true);

	imtauth::CTenantFilterParam otherMemberFilter;
	otherMemberFilter.SetTenantId(tenantId);
	otherMemberFilter.SetUserGroupIds({NewId()}, true);

	// The decision for the contract covers the documents of all its users
	QCOMPARE(fixture.Manager().GetDefaultDistributedShareKeys(memberFilter), QByteArrayList({imtauth::MakeUserShareKey(contractId)}));
	QVERIFY(fixture.Manager().GetDefaultDistributedShareKeys(otherMemberFilter).isEmpty());
	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, memberFilter), imtauth::IDocumentShareInfo::DAL_VIEW);
	QCOMPARE(fixture.Manager().GetEffectiveAccessLevel(entityId, otherMemberFilter), imtauth::IDocumentShareInfo::DAL_NONE);
}

void COrganizationLookupTest::testGrantCache_KeptByAnswersAndRecordsDroppedByAContract()
{
	CContractFixture fixture;
	const QByteArray ownerId = "11111111-1111-4111-8111-111111111111";
	const QByteArray contractId = fixture.Add("Puma");
	fixture.SignUnderFramework(contractId, QByteArray());
	imtbase::IObjectCollection::DataPtr dataPtr;
	QVERIFY(fixture.contracts->GetObjectData(contractId, dataPtr));
	imtauth::IContractInfo* contractPtr = dynamic_cast<imtauth::IContractInfo*>(dataPtr.GetPtr());
	QVERIFY(contractPtr != nullptr);
	imtauth::IContractInfo::Allocation allocation;
	allocation.allocationId = "a1";
	allocation.grantorTenantId = ownerId;
	allocation.granteeTenantId = "partner";
	allocation.permissionIds = {"/Product/View"};
	contractPtr->SetAllocations({allocation});
	QVERIFY(fixture.contracts->SetObjectData(contractId, *contractPtr));

	auto givingCount = [&fixture, &ownerId](){
		bool isRead = false;
		const imtauth::ContractInfoList contracts = fixture.manager->GetContractsGivingTo({"partner"}, ownerId, "Puma", &isRead);

		return isRead ? int(contracts.size()) : -1;
	};
	QCOMPARE(givingCount(), 1);
	fixture.contracts->ResetLoadCount();
	QCOMPARE(givingCount(), 1);
	QCOMPARE(fixture.contracts->GetSelectionCount(), 0);

	// A record of a party, like an answer of a user, changes nothing the contracts give: the checks keep the cache
	const imtauth::ContractActor actor = {ownerId, "user", QStringLiteral("User"), "Puma"};
	imtauth::ContractPrivateInfoUpdate update;
	update.notes = QStringLiteral("Our notes");
	QString error;
	QVERIFY2(fixture.manager->SetPrivateInfo(actor, contractId, update, error), qPrintable(error));
	QCOMPARE(givingCount(), 1);
	QCOMPARE(fixture.contracts->GetSelectionCount(), 0);

	// A changed contract is read again: the permissions it took back are not given any more
	QVERIFY2(fixture.manager->WithdrawAllocation(actor, contractId, "a1", error), qPrintable(error));
	fixture.contracts->ResetLoadCount();
	QCOMPARE(givingCount(), 0);
	QVERIFY(fixture.contracts->GetSelectionCount() > 0);
}


void COrganizationLookupTest::testGroupMembers_ReadInTheDatabaseWithTheNestedGroups()
{
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	CContractFixture fixture;

	// G1 is bound; G2 is below it, G3 apart; a group of another organization below G1 is not of the scope
	imtauth::CIdentifiableUserGroupInfo first, second, third, foreign;
	QVERIFY(second.AddParentGroup("G1"));
	QVERIFY(foreign.AddParentGroup("G1"));
	QCOMPARE(fixture.groups->AddObject("UserGroup", first, "G1"), QByteArray("G1"));
	QCOMPARE(fixture.groups->AddObject("UserGroup", second, "G2"), QByteArray("G2"));
	QCOMPARE(fixture.groups->AddObject("UserGroup", third, "G3"), QByteArray("G3"));
	QCOMPARE(fixture.groups->AddObject("UserGroup", foreign, "foreign"), QByteArray("foreign"));
	for (const QByteArray& groupId : {QByteArray("G1"), QByteArray("G2"), QByteArray("G3")}){
		QVERIFY(fixture.bindings->AddBinding(tenantId, "UserGroups", groupId));
	}

	imtauth::CIdentifiableContractInfo contract;
	const QByteArray contractId = NewId();
	contract.SetContractId(contractId);
	contract.SetProductId("ProLife");
	contract.SetInitiatorTenantId(tenantId);
	contract.SetRevision(1);
	contract.SetPersonalAcceptanceRequired(true);
	imtauth::IContractInfo::Party organization;
	organization.tenantId = tenantId;
	organization.state = imtauth::IContractInfo::PS_SIGNED;
	imtauth::IContractInfo::Party group;
	group.tenantId = "G1";
	group.kind = imtauth::IContractInfo::PK_GROUP;
	group.state = imtauth::IContractInfo::PS_SIGNED;
	contract.SetParties({organization, group});
	contract.SetSubmittedAt(QDateTime::currentDateTimeUtc().addSecs(-60));
	contract.SetSignedAt(QDateTime::currentDateTimeUtc().addSecs(-60));
	QCOMPARE(fixture.contracts->AddObject("Contract", contract, contractId), contractId);

	// The users come from the database in one reading: each with the bound groups it is in, also through a nested group
	imtauth::ContractGroupMemberEntry anna;
	anna.userId = "u2";
	anna.userName = QStringLiteral("Anna");
	anna.groupIds = {"G2"};
	imtauth::ContractGroupMemberEntry olga;
	olga.userId = "u1";
	olga.userName = QStringLiteral("Olga");
	olga.groupIds = {"G3", "G1"};
	fixture.groupMembers->entries = {anna, olga};
	imtauth::ContractMembers members;
	QVERIFY(fixture.manager->GetContractMembers(contractId, members));
	QCOMPARE(members.size(), 2);
	QCOMPARE(members[0].userId, QByteArray("u2"));
	QCOMPARE(members[0].userName, QStringLiteral("Anna"));
	QCOMPARE(members[0].groupIds, QByteArrayList({"G1"}));
	QCOMPARE(members[1].groupIds, QByteArrayList({"G1"}));
	QCOMPARE(fixture.groupMembers->scopes.size(), 1);
	QCOMPARE(fixture.groupMembers->scopes.constLast().contractId, contractId);
	QCOMPARE(fixture.groupMembers->scopes.constLast().tenantId, tenantId);
	QCOMPARE(fixture.groupMembers->scopes.constLast().groupIds, QByteArrayList({"G1", "G2"}));
	QCOMPARE(fixture.users->GetLoadCount(), 0);

	// A page of them as the database cuts it
	anna.answer = imtauth::ContractGroupMemberEntry::A_DECLINED;
	anna.answeredAt = QDateTime::currentDateTimeUtc();
	anna.comment = QStringLiteral("Not mine");
	fixture.groupMembers->listResult.entries = {anna};
	fixture.groupMembers->listResult.totalCount = 1;
	fixture.groupMembers->listResult.memberCount = 2;
	fixture.groupMembers->listResult.acceptedCount = 0;
	fixture.groupMembers->listResult.declinedCount = 1;
	imtauth::ContractMemberListRequest request;
	request.contractId = contractId;
	request.text = QStringLiteral("An");
	request.answer = int(imtauth::CMA_DECLINED);
	request.offset = 5;
	request.count = 10;
	imtauth::ContractMemberPage page;
	QVERIFY(fixture.manager->ListContractMembers(request, page));
	QCOMPARE(page.rows.size(), 1);
	QCOMPARE(page.rows[0].member.groupIds, QByteArrayList({"G1"}));
	QCOMPARE(page.rows[0].answer, int(imtauth::CMA_DECLINED));
	QCOMPARE(page.rows[0].comment, QStringLiteral("Not mine"));
	QCOMPARE(page.totalCount, 1);
	QCOMPARE(page.memberCount, 2);
	QCOMPARE(page.declinedCount, 1);
	const imtauth::ContractGroupMemberListRequest& sent = fixture.groupMembers->requests.constLast();
	QCOMPARE(sent.text, request.text);
	QCOMPARE(sent.answer, request.answer);
	QCOMPARE(sent.offset, 5);
	QCOMPARE(sent.count, 10);

	// Only the users asked about
	QByteArrayList memberIds;
	QVERIFY(fixture.manager->FilterContractMembers(contractId, {"u1", "u9"}, memberIds));
	QCOMPARE(memberIds, QByteArrayList({"u1"}));

	// The reminder reads the ones who did not answer a portion at a time, however many there are
	for (int number = 1; number <= 1500; ++number){
		fixture.groupMembers->unansweredIds.append(QStringLiteral("u%1").arg(number, 4, 10, QLatin1Char('0')).toUtf8());
	}

	const imtauth::ContractActor actor = {tenantId, "user", QStringLiteral("User"), "ProLife"};
	QString error;
	QVERIFY2(fixture.manager->RemindContractMembers(actor, contractId, error), qPrintable(error));
	QCOMPARE(fixture.groupMembers->unansweredReadCount, 2);
	QCOMPARE(fixture.acceptances->GetLoadCount(), 0);
}

void COrganizationLookupTest::testMemberAcceptances_OnlyOfTheUsersAskedAbout()
{
	CContractFixture fixture;
	const QByteArray contractId = NewId();
	const QByteArray otherContractId = NewId();
	auto answer = [&fixture](const QByteArray& answeredContractId, const QByteArray& userId, bool isAccepted){
		imtauth::CIdentifiableContractMemberAcceptance acceptance;
		acceptance.SetContractId(answeredContractId);
		acceptance.SetUserId(userId);
		acceptance.SetAccepted(isAccepted);

		return fixture.acceptances->AddObject("ContractMemberAcceptance", acceptance, answeredContractId + '.' + userId);
	};

	QVERIFY(!answer(contractId, "u1", true).isEmpty());
	QVERIFY(!answer(contractId, "u2", false).isEmpty());
	QVERIFY(!answer(contractId, "u3", true).isEmpty());
	QVERIFY(!answer(otherContractId, "u4", true).isEmpty());

	// Only the answers of the users asked about are read, the others of the contract and of other contracts not
	fixture.acceptances->ResetLoadCount();
	bool isRead = false;
	imtauth::ContractMemberAcceptanceList acceptances = fixture.manager->GetMemberAcceptances(contractId, {"u3", "u1", "u4", "u9", "u1"}, &isRead);
	QVERIFY(isRead);
	QByteArrayList userIds;
	for (const imtauth::IContractMemberAcceptanceSharedPtr& acceptancePtr : acceptances){
		userIds.append(acceptancePtr->GetUserId());
	}

	std::sort(userIds.begin(), userIds.end());
	QCOMPARE(userIds, QByteArrayList({"u1", "u3"}));
	QCOMPARE(fixture.acceptances->GetLoadCount(), 2);

	acceptances = fixture.manager->GetMemberAcceptances(contractId, {}, &isRead);
	QVERIFY(isRead);
	QVERIFY(acceptances.isEmpty());

	// A store that cannot select says so: no answer is no proof of none
	fixture.acceptances->SetSelectionFailing(true);
	fixture.manager->GetMemberAcceptances(contractId, {"u1"}, &isRead);
	QVERIFY(!isRead);
}

/**
	The journal is read a page at a time and the reminder looks for its record in the database, without the whole
	journal.
*/
void COrganizationLookupTest::testJournal_PagesAndTheReminderLookupInTheDatabase()
{
	const QByteArray tenantId = "11111111-1111-4111-8111-111111111111";
	CContractFixture fixture;

	imtauth::CIdentifiableContractInfo contract;
	const QByteArray contractId = NewId();
	contract.SetContractId(contractId);
	contract.SetProductId("ProLife");
	contract.SetInitiatorTenantId(tenantId);
	contract.SetRevision(1);
	imtauth::IContractInfo::Party organization;
	organization.tenantId = tenantId;
	organization.state = imtauth::IContractInfo::PS_SIGNED;
	contract.SetParties({organization});
	QCOMPARE(fixture.contracts->AddObject("Contract", contract, contractId), contractId);

	imtauth::ContractEventListRequest request;
	request.contractId = contractId;
	request.tenantId = tenantId;
	request.eventTypes = {int(imtauth::IContractEventInfo::ET_SIGNED)};
	request.offset = 50;
	request.count = 50;
	fixture.journal->listResult.totalCount = 1234;
	fixture.events->ResetLoadCount();
	imtauth::ContractEventPage page;
	QVERIFY(fixture.manager->ListEvents(request, page));
	QCOMPARE(page.totalCount, 1234);
	QCOMPARE(fixture.journal->requests.size(), 1);
	QCOMPARE(fixture.journal->requests[0].offset, 50);
	QCOMPARE(fixture.journal->requests[0].eventTypes, QList<int>({int(imtauth::IContractEventInfo::ET_SIGNED)}));

	// A reminder of a key is recorded once: the record is looked for, the journal is not read
	fixture.journal->foundSubjectIds = {"k1"};
	QVERIFY(!fixture.manager->RecordReminder(contractId, tenantId, "k1"));
	QVERIFY(fixture.manager->RecordReminder(contractId, tenantId, "k2"));
	QCOMPARE(fixture.journal->lookups, QByteArrayList({
				contractId + '|' + tenantId + '|' + QByteArray::number(int(imtauth::IContractEventInfo::ET_REMINDER_SENT)) + "|k1",
				contractId + '|' + tenantId + '|' + QByteArray::number(int(imtauth::IContractEventInfo::ET_REMINDER_SENT)) + "|k2"}));
	QCOMPARE(fixture.events->GetSelectionCount(), 0);
	QCOMPARE(fixture.events->GetLoadCount(), 0);
	QCOMPARE(fixture.events->GetElementIds().size(), 1);

	// A journal that cannot be read records no reminder
	fixture.journal->isReadable = false;
	QVERIFY(!fixture.manager->RecordReminder(contractId, tenantId, "k3"));
	QCOMPARE(fixture.events->GetElementIds().size(), 1);
}


/**
	A choice of the groups getting what the organization receives changes the access in the contracts giving it
	permissions only: they are selected by the index of the allocations, not among all contracts of the party.
*/
void COrganizationLookupTest::testReceivedGroups_TellTheContractsGivingPermissions()
{
	CContractFixture fixture;
	const QByteArray ownerId = "11111111-1111-4111-8111-111111111111";
	imtauth::CIdentifiableUserGroupInfo group;
	QCOMPARE(fixture.groups->AddObject("UserGroup", group, "G1"), QByteArray("G1"));
	QVERIFY(fixture.bindings->AddBinding("partner", "UserGroups", "G1"));

	const QByteArray givingId = fixture.Add("ProLife", QByteArray(), true);
	// A party that is given nothing
	fixture.Add("ProLife", QByteArray(), true);
	const QByteArray otherProductId = fixture.Add("Puma", QByteArray(), true);
	for (const QByteArray& contractId : {givingId, otherProductId}){
		imtbase::IObjectCollection::DataPtr dataPtr;
		QVERIFY(fixture.contracts->GetObjectData(contractId, dataPtr));
		imtauth::IContractInfo* contractPtr = dynamic_cast<imtauth::IContractInfo*>(dataPtr.GetPtr());
		QVERIFY(contractPtr != nullptr);
		imtauth::IContractInfo::Allocation allocation;
		allocation.allocationId = "a1";
		allocation.linkId = "link";
		allocation.grantorTenantId = ownerId;
		allocation.granteeTenantId = "partner";
		contractPtr->SetAllocations({allocation});
		QVERIFY(fixture.contracts->SetObjectData(contractId, *contractPtr));
	}

	fixture.manager->TakeEventTypes();
	const imtauth::ContractActor actor = {"partner", "user", QStringLiteral("User"), "ProLife"};
	QString error;
	QVERIFY2(fixture.manager->SetReceivedGroups(actor, QByteArray(), QByteArray(), false, {"G1"}, error), qPrintable(error));
	QCOMPARE(fixture.manager->TakeEventTypes().count(imtauth::TenantEvent::s_contractChanged), 1);
}



void COrganizationLookupTest::testUnendedContracts_WithoutTheEndedOnesAndTheDraftsOfOthers()
{
	CContractFixture fixture;
	const QByteArray ownerId = "11111111-1111-4111-8111-111111111111";

	// A draft of the owner, not sent: the partner does not see it yet
	const QByteArray draftId = fixture.Add("ProLife");
	const QByteArray negotiatedId = fixture.Add("ProLife", QByteArray(), true);
	const QByteArray signedId = fixture.Add("ProLife", QByteArray(), true);
	fixture.SignUnderFramework(signedId, QByteArray());
	const QByteArray terminatedId = fixture.Add("ProLife", QByteArray(), true);
	fixture.SignUnderFramework(terminatedId, QByteArray());
	{
		imtbase::IObjectCollection::DataPtr dataPtr;
		QVERIFY(fixture.contracts->GetObjectData(terminatedId, dataPtr));
		imtauth::IContractInfo* contractPtr = dynamic_cast<imtauth::IContractInfo*>(dataPtr.GetPtr());
		QVERIFY(contractPtr != nullptr);
		contractPtr->SetTerminatedAt(QDateTime::currentDateTimeUtc().addSecs(-30));
		QVERIFY(fixture.contracts->SetObjectData(terminatedId, *contractPtr));
	}
	fixture.Add("Puma", QByteArray(), true);

	const auto ids = [](const imtauth::ContractInfoList& contracts){
		QByteArrayList retVal;
		for (const imtauth::IContractInfoSharedPtr& contractPtr : contracts){
			retVal.append(contractPtr->GetContractId());
		}
		std::sort(retVal.begin(), retVal.end());
		return retVal;
	};
	const auto sorted = [](QByteArrayList list){
		std::sort(list.begin(), list.end());
		return list;
	};

	bool isRead = false;
	QCOMPARE(ids(fixture.manager->GetUnendedContractsOfParty(ownerId, "ProLife", &isRead)), sorted({draftId, negotiatedId, signedId}));
	QVERIFY(isRead);
	QCOMPARE(ids(fixture.manager->GetUnendedContractsOfParty("partner", "ProLife", &isRead)), sorted({negotiatedId, signedId}));
	QVERIFY(isRead);
	QVERIFY(fixture.manager->GetUnendedContractsOfParty("stranger", "ProLife", &isRead).isEmpty());
	QVERIFY(fixture.manager->GetUnendedContractsOfParty(ownerId, QByteArray(), &isRead).isEmpty());
	QVERIFY(!isRead);
}


I_ADD_TEST(COrganizationLookupTest);


