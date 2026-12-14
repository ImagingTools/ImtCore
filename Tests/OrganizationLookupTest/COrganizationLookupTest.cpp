// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "COrganizationLookupTest.h"


// STL includes
#include <atomic>
#include <thread>

// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QUuid>

// ACF includes
#include <icomp/TMakeComponentWrap.h>
#include <icomp/TModelCompWrap.h>
#include <icomp/TSimComponentWrap.h>
#include <icomp/TSimComponentsFactory.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CUserGroupInfo.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/imtauth.h>
#include <imtauth/CDocumentShareInfo.h>
#include <imtauth/CContractManagerComp.h>
#include <imtauth/CContractInfoComp.h>
#include <imtauth/CContractEventInfoComp.h>
#include <imtauth/CContractPartyPrivateInfoComp.h>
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
#include <imtauth/CTenantConnection.h>
#include <imtauth/CTenantConnectionComp.h>
#include <imtauth/CTenantConnectionRequestManagerComp.h>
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
	CShareFixture()
	{
		collection->InitComponent();
		relationships->InitComponent();

		manager->SetRef("ShareCollection", collection);
		manager->SetFactory("ShareFactory", &shareFactory);
		manager->SetRef("RelationshipProvider", relationships);
		manager->SetBoolAttr("AutoAccept", true);
		manager->SetIntAttr("RelationshipCacheTimeout", 10);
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


/**
	The connection manager keeping the events it publishes.
*/
class CTestConnectionManagerComp: public imtauth::CTenantConnectionRequestManagerComp
{
public:
	typedef imtauth::CTenantConnectionRequestManagerComp BaseClass;

	I_BEGIN_COMPONENT(CTestConnectionManagerComp);
	I_END_COMPONENT;

	QStringList GetEventTypes() const
	{
		QStringList retVal;
		for (const QVariantMap& event : m_events){
			retVal << event.value(imtauth::TenantEvent::s_type).toString();
		}

		return retVal;
	}

	QList<QVariantMap> m_events;

	// reimplemented (istd::IChangeable)
	virtual void EndChanges(const ChangeSet& changeSet) override
	{
		m_events += imtauth::TenantEvent::GetEvents(changeSet);

		BaseClass::EndChanges(changeSet);
	}
};


class CConnectionFixture
{
public:
	CConnectionFixture()
	{
		for (CTestCollectionComp* collectionPtr : {&requests.GetImpl(), &codes.GetImpl(), &connections.GetImpl()}){
			collectionPtr->SetUuidFieldIds({"TenantAId", "TenantBId", "SourceTenantId", "TargetTenantId", "ConnectionId", "Id"});
		}
		requests->InitComponent();
		codes->InitComponent();
		connections->InitComponent();

		manager->SetRef("RequestCollection", requests);
		manager->SetRef("ConnectionCodeCollection", codes);
		manager->SetRef("ConnectionCollection", connections);
		manager->SetFactory("ConnectionFactory", &connectionFactory);
		manager->InitComponent();
	}

	QByteArray AddConnection(
				const QByteArray& tenantAId,
				const QByteArray& tenantBId,
				imtauth::ITenantConnectionInfo::ConnectionStatus status = imtauth::ITenantConnectionInfo::CS_ACTIVE)
	{
		const QByteArray connectionId = NewId();

		imtauth::CIdentifiableTenantConnection connection;
		connection.SetConnectionId(connectionId);
		connection.SetTenantAId(tenantAId);
		connection.SetTenantBId(tenantBId);
		connection.SetStatus(status);

		return connections->AddObject("TenantConnection", connection, connectionId);
	}

	CTestCollectionComp& Connections()
	{
		return connections.GetImpl();
	}

	imtauth::ITenantConnectionRequestManager& Manager()
	{
		return manager.GetImpl();
	}

	CTestConnectionManagerComp& EventManager()
	{
		return manager.GetImpl();
	}

	icomp::TSimSharedComponentPtr<CTestCollectionComp> requests;
	icomp::TSimSharedComponentPtr<CTestCollectionComp> codes;
	icomp::TSimSharedComponentPtr<CTestCollectionComp> connections;
	icomp::TSimComponentsFactory<imtauth::CTenantConnectionComp> connectionFactory;
	icomp::TSimSharedComponentPtr<CTestConnectionManagerComp> manager;
};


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

	QVERIFY(fixture.Manager().RevokeInvitationsSentBy(tenantId, inviterId, adminId));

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

	QVERIFY(fixture.Manager().RevokeInvitationsSentBy(tenantId, inviterId, adminId));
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


// Connections and relationships

void COrganizationLookupTest::testGetConnectionIds_LoadsOnlyTheTenants()
{
	CConnectionFixture fixture;

	const QByteArray tenantId = NewId();
	for (int i = 0; i < 20; ++i){
		fixture.AddConnection(NewId(), NewId());
	}
	const QByteArray asFirstId = fixture.AddConnection(tenantId, NewId());
	const QByteArray asSecondId = fixture.AddConnection(NewId(), tenantId);
	fixture.AddConnection(tenantId, NewId(), imtauth::ITenantConnectionInfo::CS_REMOVED);

	fixture.Connections().ResetLoadCount();
	QCOMPARE(Sorted(fixture.Manager().GetConnectionIds(tenantId)), Sorted({asFirstId, asSecondId}));
	QCOMPARE(fixture.Connections().GetLoadCount(), 3);
	QCOMPARE(fixture.Connections().GetUnfilteredSelectionCount(), 0);
	QVERIFY(fixture.Connections().GetUnknownFieldIds().isEmpty());
}


void COrganizationLookupTest::testConnectionLookups_NonUuidIds_MatchNothing()
{
	CConnectionFixture fixture;
	fixture.AddConnection("not-a-tenant", NewId());

	fixture.Connections().ResetLoadCount();
	QVERIFY(fixture.Manager().GetConnectionIds("not-a-tenant").isEmpty());
	QVERIFY(fixture.Manager().GetConnectionIds(QByteArray()).isEmpty());
	QCOMPARE(fixture.Connections().GetLoadCount(), 0);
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


void COrganizationLookupTest::testRemoveUnrelatedShares_ReadsTheRelationshipsOncePerCachePeriod()
{
	CShareFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	fixture.Relationships().AddRelationship(tenantId, partnerId);
	fixture.Add(tenantId, NewId());

	QCOMPARE(fixture.Manager().RemoveUnrelatedShares(tenantId), 1);
	QCOMPARE(fixture.Manager().RemoveUnrelatedShares(tenantId), 0);
	QCOMPARE(fixture.Manager().GetShareOwnerTenantIds(tenantId), QByteArrayList({partnerId}));
	QCOMPARE(fixture.Relationships().GetReadCount(), 1);
}


// Removal events

void COrganizationLookupTest::testRemoveConnection_PublishesTheConnectionRemoval()
{
	CConnectionFixture fixture;

	const QByteArray tenantId = NewId();
	const QByteArray partnerId = NewId();
	const QByteArray connectionId = fixture.AddConnection(tenantId, partnerId);

	// The owners are told once about the removed entry of the address book
	QVERIFY(fixture.Manager().RemoveConnection(connectionId, tenantId));
	QCOMPARE(fixture.EventManager().GetEventTypes(), QStringList({imtauth::TenantEvent::s_connectionRemoved}));
	QVERIFY(!fixture.Manager().AreConnected(tenantId, partnerId));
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
class CTestContractManagerComp: public imtauth::CContractManagerComp
{
public:
	typedef imtauth::CContractManagerComp BaseClass;

	I_BEGIN_COMPONENT(CTestContractManagerComp);
	I_END_COMPONENT;

	QStringList TakeEventTypes()
	{
		QStringList retVal;
		for (const QVariantMap& event : std::as_const(m_events)){
			retVal << event.value(imtauth::TenantEvent::s_type).toString();
		}

		m_events.clear();

		return retVal;
	}

	// reimplemented (istd::IChangeable)
	virtual void EndChanges(const ChangeSet& changeSet) override
	{
		m_events += imtauth::TenantEvent::GetEvents(changeSet);

		BaseClass::EndChanges(changeSet);
	}

private:
	QList<QVariantMap> m_events;
};


class CContractFixture
{
public:
	CContractFixture()
	{
		contracts->InitComponent();
		privateRecords->InitComponent();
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
		manager->InitComponent();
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

	icomp::TSimSharedComponentPtr<CTestCollectionComp> contracts, privateRecords, events, snapshots, partyRoles;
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
	icomp::TSimSharedComponentPtr<CTestContractManagerComp> manager;
};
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


I_ADD_TEST(COrganizationLookupTest);


