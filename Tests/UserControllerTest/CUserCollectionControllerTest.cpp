// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CUserCollectionControllerTest.h"


// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CObjectCollectionBase.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauthgql/CAssignmentCollector.h>
#include <imtauthgql/CUserCollectionControllerComp.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Users.h>


namespace
{


const QByteArray s_productId = QByteArrayLiteral("Product");
const QByteArray s_tenantId = QByteArrayLiteral("A");
const QByteArray s_userId = QByteArrayLiteral("carol");


class CTestUserControllerComp: public imtauthgql::CUserCollectionControllerComp
{
public:
	typedef imtauthgql::CUserCollectionControllerComp BaseClass;

	I_BEGIN_COMPONENT(CTestUserControllerComp);
	I_END_COMPONENT;

	using BaseClass::UpdateObjectFromRepresentationRequest;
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
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& /*typeId*/) const override
	{
		return new imtauth::CIdentifiableUserInfo;
	}
};


// The roles and the groups bound to the organization A
class CTestBindingManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantEntityBindingManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestBindingManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantEntityBindingManager);
	I_END_COMPONENT;

	QSet<QByteArray> m_boundIds;

	virtual bool AddBinding(const QByteArray& /*tenantId*/, const QByteArray& /*entityType*/, const QByteArray& /*entityId*/) override { return false; }
	virtual bool RemoveBinding(const QByteArray& /*tenantId*/, const QByteArray& /*entityType*/, const QByteArray& /*entityId*/) override { return false; }
	virtual bool RemoveAllBindingsForEntity(const QByteArray& /*entityType*/, const QByteArray& /*entityId*/) override { return false; }
	virtual bool RemoveAllBindingsForTenant(const QByteArray& /*tenantId*/, const QByteArray& /*entityType*/) override { return false; }
	virtual bool HasBinding(
				const QByteArray& tenantId,
				const QByteArray& /*entityType*/,
				const QByteArray& entityId,
				bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return tenantId == s_tenantId && m_boundIds.contains(entityId);
	}
	virtual QByteArrayList GetEntityIds(const QByteArray& /*tenantId*/, const QByteArray& /*entityType*/) const override { return {}; }
	virtual QByteArrayList GetTenantIds(const QByteArray& /*entityType*/, const QByteArray& /*entityId*/) const override { return {}; }
	virtual bool HasOrganizationBinding(
				const QByteArray& /*entityType*/,
				const QByteArray& entityId,
				bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return m_boundIds.contains(entityId);
	}
};


class CFixture
{
public:
	CFixture()
	{
		users->InitComponent();
		bindings->m_boundIds = {QByteArrayLiteral("roleA1"), QByteArrayLiteral("roleA2"), QByteArrayLiteral("groupA")};
		bindings->InitComponent();

		controller->SetIdAttr("CollectionId", "Users");
		controller->SetRef("ObjectCollection", users);
		controller->SetRef("BindingManager", bindings);
		controller->InitComponent();

		user.SetObjectUuid(s_userId);
		user.SetId(s_userId);
		user.SetName(QStringLiteral("Carol"));
	}

	/**
		UserUpdate of the user with the given roles and groups, by the superuser in \a tenantId.
	*/
	void Update(const QByteArray& tenantId, const QByteArrayList& roleIds, const QByteArrayList& groupIds)
	{
		sdl::V1_0::imtauth::CUserData userData;
		userData.productId = s_productId;
		userData.username = s_userId;
		userData.name = QStringLiteral("Carol");
		userData.roles = imtauthgql::CAssignmentCollector::CreateDirectAssignments(roleIds);
		userData.groups = imtauthgql::CAssignmentCollector::CreateDirectAssignments(groupIds);

		sdl::V1_0::imtauth::UserUpdateRequestArguments arguments;
		arguments.input.Emplace();
		arguments.input->id = s_userId;
		arguments.input->typeId = QByteArrayLiteral("User");
		arguments.input->productId = s_productId;
		arguments.input->item = userData;

		imtgql::CGqlRequest gqlRequest(imtgql::IGqlRequest::RT_MUTATION);
		QVERIFY(sdl::V1_0::imtauth::CUserUpdateGqlRequest::SetupGqlRequest(gqlRequest, arguments));

		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetUserId(QByteArrayLiteral("su"));
		contextPtr->SetTenantId(tenantId);
		contextPtr->SetProductId(s_productId);
		gqlRequest.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));

		const sdl::V1_0::imtauth::CUserUpdateGqlRequest updateRequest(gqlRequest, false);

		// The grants of the request are another check: only the assignments it leaves on the user are looked at here
		QString errorMessage;
		controller->UpdateObjectFromRepresentationRequest(gqlRequest, updateRequest, user, errorMessage);
	}

	icomp::TSimSharedComponentPtr<CTestUserCollectionComp> users;
	icomp::TSimSharedComponentPtr<CTestBindingManagerComp> bindings;
	icomp::TSimSharedComponentPtr<CTestUserControllerComp> controller;
	imtauth::CIdentifiableUserInfo user;
};


QSet<QByteArray> ToSet(const QByteArrayList& ids)
{
	return QSet<QByteArray>(ids.cbegin(), ids.cend());
}


} // namespace


void CUserCollectionControllerTest::testUpdateInOrganization_KeepsTheRolesOutsideOfIt()
{
	CFixture fixture;
	fixture.user.SetRoles(s_productId, {QByteArrayLiteral("global"), QByteArrayLiteral("roleA1")});

	fixture.Update(s_tenantId, {QByteArrayLiteral("roleA2")}, {});

	QCOMPARE(ToSet(fixture.user.GetRoles(s_productId)), QSet<QByteArray>({QByteArrayLiteral("global"), QByteArrayLiteral("roleA2")}));
}


void CUserCollectionControllerTest::testUpdateInOrganization_KeepsTheGroupsOutsideOfIt()
{
	CFixture fixture;
	fixture.user.AddToGroup(QByteArrayLiteral("globalGroup"));
	fixture.user.AddToGroup(QByteArrayLiteral("groupA"));

	fixture.Update(s_tenantId, {}, {});

	QCOMPARE(fixture.user.GetGroups(), QByteArrayList({QByteArrayLiteral("globalGroup")}));
}


void CUserCollectionControllerTest::testUpdateWithoutRoles_KeepsTheDirectPermissions()
{
	const QByteArrayList permissions({QByteArrayLiteral("/Product/View")});

	CFixture fixture;
	fixture.user.SetRoles(s_productId, {QByteArrayLiteral("roleA1")});
	fixture.user.SetLocalPermissions(s_productId, permissions);

	fixture.Update(s_tenantId, {}, {});

	QVERIFY(fixture.user.GetRoles(s_productId).isEmpty());
	QCOMPARE(fixture.user.GetLocalPermissions(s_productId), permissions);
}


// Outside of organizations the editor shows all roles of the user: all are set
void CUserCollectionControllerTest::testUpdateInPersonalSpace_SetsAllRoles()
{
	CFixture fixture;
	fixture.user.SetRoles(s_productId, {QByteArrayLiteral("global"), QByteArrayLiteral("roleA1")});

	fixture.Update(QByteArray(), {QByteArrayLiteral("global2")}, {});

	QCOMPARE(fixture.user.GetRoles(s_productId), QByteArrayList({QByteArrayLiteral("global2")}));
}


I_ADD_TEST(CUserCollectionControllerTest);


