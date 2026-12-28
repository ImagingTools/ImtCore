// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CLdapAuthorizationControllerTest.h"


// Qt includes
#include <QtCore/QUuid>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <ilog/CMessage.h>
#include <iprm/CEnableableParamComp.h>
#include <iprm/TParamsPtr.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CObjectCollectionBase.h>
#include <imtbase/IComplexCollectionFilter.h>
#include <imtauth/CLdapUserCollectionControllerComp.h>
#include <imtauth/CRole.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/ICredentialController.h>
#include <imtauth/UserIdentifiers.h>
#include <imtauthgql/CLdapAuthorizationControllerComp.h>
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Authorization.h>


namespace
{


/**
	Users and roles selected by their columns like the SQL tables do; it counts the loaded objects.
*/
class CTestFilteredCollectionComp:
			public icomp::CComponentBase,
			public imtbase::CObjectCollectionBase
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestFilteredCollectionComp);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
		I_REGISTER_INTERFACE(imtbase::IObjectCollectionInfo);
		I_REGISTER_INTERFACE(imtbase::ICollectionInfo);
	I_END_COMPONENT;

	bool m_isFilterSupported = true;
	bool m_isSelectionFailing = false;
	bool m_isInsertionFailing = false;
	mutable int m_loadCount = 0;
	mutable int m_selectionCount = 0;

	// reimplemented (imtbase::IObjectCollection)
	virtual bool GetObjectData(const Id& objectId, DataPtr& dataPtr, const iprm::IParamsSet* dataConfigurationPtr = nullptr) const override
	{
		++m_loadCount;

		return imtbase::CObjectCollectionBase::GetObjectData(objectId, dataPtr, dataConfigurationPtr);
	}

	virtual Id InsertNewObject(
				const QByteArray& typeId,
				const QString& name,
				const QString& description,
				const istd::IChangeable* defaultValuePtr = nullptr,
				const Id& proposedObjectId = Id(),
				const idoc::IDocumentMetaInfo* dataMetaInfoPtr = nullptr,
				const idoc::IDocumentMetaInfo* elementMetaInfoPtr = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override
	{
		if (m_isInsertionFailing){
			return Id();
		}

		return imtbase::CObjectCollectionBase::InsertNewObject(
					typeId,
					name,
					description,
					defaultValuePtr,
					proposedObjectId,
					dataMetaInfoPtr,
					elementMetaInfoPtr,
					operationContextPtr);
	}

	// reimplemented (imtbase::ICollectionInfo)
	virtual Ids GetElementIds(
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr,
				ilog::IMessageConsumer* logPtr = nullptr) const override
	{
		++m_selectionCount;

		if (m_isSelectionFailing){
			if (logPtr != nullptr){
				logPtr->AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_ERROR, 0, "Read failed", "Test")));
			}

			return Ids();
		}

		const Ids ids = imtbase::CObjectCollectionBase::GetElementIds(offset, count, selectionParamsPtr, logPtr);
		iprm::TParamsPtr<imtbase::IComplexCollectionFilter> filterPtr(selectionParamsPtr, "ComplexFilter", false);
		if (!m_isFilterSupported || !filterPtr.IsValid()){
			return ids;
		}

		Ids retVal;
		for (const Id& id : ids){
			DataPtr dataPtr;
			if (imtbase::CObjectCollectionBase::GetObjectData(id, dataPtr) && Matches(*dataPtr, filterPtr->GetFilterExpression())){
				retVal << id;
			}
		}

		return retVal;
	}

protected:
	// reimplemented (imtbase::CObjectCollectionBase)
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& typeId) const override
	{
		if (typeId == "Role"){
			return new imtauth::CIdentifiableRoleInfo;
		}

		return new imtauth::CIdentifiableUserInfo;
	}

private:
	static QVariant GetFieldValue(const istd::IChangeable& object, const QByteArray& fieldId)
	{
		if (const imtauth::IUserInfo* userPtr = dynamic_cast<const imtauth::IUserInfo*>(&object)){
			if (fieldId == "Id"){
				return QString::fromUtf8(userPtr->GetId());
			}
			if (fieldId == "Sid"){
				return QString::fromUtf8(userPtr->GetSid());
			}
			if (fieldId == imtauth::UserIdentifiers::s_loginKeyColumn){
				return imtauth::UserIdentifiers::CreateIdentifierKey(userPtr->GetId());
			}
		}
		else if (const imtauth::IRole* rolePtr = dynamic_cast<const imtauth::IRole*>(&object)){
			if (fieldId == "ProductId"){
				return QString::fromUtf8(rolePtr->GetProductId());
			}
			if (fieldId == "IsDefault"){
				return rolePtr->IsDefault();
			}
			if (fieldId == "IsGuest"){
				return rolePtr->IsGuest();
			}
			if (fieldId == "RoleId"){
				return QString::fromUtf8(rolePtr->GetRoleId());
			}
			if (fieldId == imtauth::UserIdentifiers::s_roleIdKeyColumn){
				return imtauth::UserIdentifiers::CreateIdentifierKey(rolePtr->GetRoleId());
			}
		}

		return QVariant();
	}

	static bool Matches(const istd::IChangeable& object, const imtbase::IComplexCollectionFilter::FilterExpression& expression)
	{
		QList<bool> results;
		for (const imtbase::IComplexCollectionFilter::FieldFilter& fieldFilter : expression.fieldFilters){
			const QVariant value = GetFieldValue(object, fieldFilter.fieldId);
			results << (value.isValid() && value.toString() == fieldFilter.filterValue.toString());
		}
		for (const imtbase::IComplexCollectionFilter::FilterExpression& nested : expression.filterExpressions){
			results << Matches(object, nested);
		}

		if (results.isEmpty()){
			return true;
		}

		return expression.logicalOperation == imtbase::IComplexCollectionFilter::LO_OR ? results.contains(true) : !results.contains(false);
	}
};


/**
	Only the password "Right_Pass_1" is right, for every login.
*/
class CTestLdapCredentialControllerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ICredentialController
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestLdapCredentialControllerComp);
		I_REGISTER_INTERFACE(imtauth::ICredentialController);
	I_END_COMPONENT;

	// reimplemented (imtauth::ICredentialController)
	virtual bool CheckCredential(const QByteArray& /*login*/, const QByteArray& password) const override
	{
		return password == QByteArrayLiteral("Right_Pass_1");
	}
};


class CTestLdapAuthorizationControllerComp: public imtauthgql::CLdapAuthorizationControllerComp
{
public:
	typedef imtauthgql::CLdapAuthorizationControllerComp BaseClass;

	I_BEGIN_COMPONENT(CTestLdapAuthorizationControllerComp);
	I_END_COMPONENT;

	using BaseClass::OnAuthorization;
	using BaseClass::GetUserObjectIdBySid;

	QByteArray FindDefaultRole(const QByteArray& productId) const
	{
		return CheckExistsRole(productId, RT_DEFAULT);
	}

	QByteArray FindGuestRole(const QByteArray& productId) const
	{
		return CheckExistsRole(productId, RT_GUEST);
	}
};


class CFixture
{
public:
	CFixture()
	{
		users->InitComponent();
		roles->InitComponent();
		credentials->InitComponent();
		enabled->InitComponent();
		enabled->SetEnabled(true);

		controller->SetRef("UserCollection", users);
		controller->SetRef("RoleCollection", roles);
		controller->SetRef("LdapEnableableParam", enabled);
		controller->SetIdAttr("SystemId", "Ldap");
		for (const QByteArray& systemId : {QByteArray(), QByteArrayLiteral("Ldap")}){
			controller->InsertMultiRef("CredentialControllers", credentials);
			controller->InsertMultiAttr("SystemIds", systemId);
		}
		controller->InitComponent();
	}

	QByteArray AddUser(const QByteArray& login, const QByteArray& sid)
	{
		const QByteArray userId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);

		imtauth::CIdentifiableUserInfo user;
		user.SetObjectUuid(userId);
		user.SetId(login);
		user.SetName(QString::fromUtf8(login));
		user.SetSid(sid);
		user.SetEnabled(true);

		return users->InsertNewObject("User", user.GetName(), QString(), &user, userId);
	}

	void AddUsers(int count)
	{
		for (int i = 0; i < count; ++i){
			AddUser("user" + QByteArray::number(i), "S-1-5-21-" + QByteArray::number(i));
		}
	}

	QByteArray AddRole(const QByteArray& productId, bool isDefault, bool isGuest)
	{
		const QByteArray objectId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);

		imtauth::CIdentifiableRoleInfo role;
		role.SetObjectUuid(objectId);
		role.SetRoleId("Role" + objectId);
		role.SetProductId(productId);
		role.SetDefault(isDefault);
		role.SetGuest(isGuest);

		return roles->InsertNewObject("Role", QString(), QString(), &role, objectId);
	}

	void SetUserRoles(const QByteArray& userId, const imtauth::IUserInfo::RoleIds& roleIds)
	{
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!users->GetObjectData(userId, dataPtr)){
			return;
		}

		imtauth::IUserInfo* userInfoPtr = dynamic_cast<imtauth::IUserInfo*>(dataPtr.GetPtr());
		if (userInfoPtr != nullptr){
			userInfoPtr->SetRoles("Product", roleIds);
			users->SetObjectData(userId, *userInfoPtr);
		}
	}

	/**
		The only stored user, \c nullptr if there is none or another one.
	*/
	const imtauth::IUserInfo* GetOnlyUser(imtbase::IObjectCollection::DataPtr& dataPtr)
	{
		const imtbase::ICollectionInfo::Ids userIds = users->GetElementIds();
		if (userIds.size() != 1 || !users->GetObjectData(userIds.first(), dataPtr)){
			return nullptr;
		}

		return dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
	}

	void ResetCounts()
	{
		for (CTestFilteredCollectionComp* collectionPtr : {&users.GetImpl(), &roles.GetImpl()}){
			collectionPtr->m_loadCount = 0;
			collectionPtr->m_selectionCount = 0;
		}
	}

	QString SignIn(const QByteArray& login, const QString& password)
	{
		imtgql::CGqlParamObject input;
		input.InsertParam("login", QVariant(QString::fromUtf8(login)));
		input.InsertParam("password", QVariant(password));
		input.InsertParam("productId", QVariant(QStringLiteral("Product")));

		imtgql::CGqlRequest request;
		request.SetCommandId(sdl::V1_0::imtauth::CAuthorizationGqlRequest::GetCommandId());
		request.AddParam("input", input);

		QString errorMessage;
		const sdl::V1_0::imtauth::CAuthorizationGqlRequest authorizationRequest(request, false);
		controller->OnAuthorization(authorizationRequest, request, errorMessage);

		return errorMessage;
	}

	icomp::TSimSharedComponentPtr<CTestFilteredCollectionComp> users;
	icomp::TSimSharedComponentPtr<CTestFilteredCollectionComp> roles;
	icomp::TSimSharedComponentPtr<CTestLdapCredentialControllerComp> credentials;
	icomp::TSimSharedComponentPtr<iprm::CEnableableParamComp> enabled;
	icomp::TSimSharedComponentPtr<CTestLdapAuthorizationControllerComp> controller;
};


/**
	The account of this test: the directory of the computer gives it a SID.
*/
QByteArray GetKnownLogin()
{
	return qEnvironmentVariable("USERNAME").toUtf8();
}


} // namespace


void CLdapAuthorizationControllerTest::testUserBySid_LoadsOnlyTheUser()
{
	CFixture fixture;
	fixture.AddUsers(40);
	const QByteArray userId = fixture.AddUser("wanted", "S-1-5-21-wanted");
	fixture.ResetCounts();

	bool isRead = false;
	QCOMPARE(fixture.controller->GetUserObjectIdBySid("S-1-5-21-wanted", &isRead), userId);
	QVERIFY(isRead);
	QCOMPARE(fixture.users->m_selectionCount, 1);
	QCOMPARE(fixture.users->m_loadCount, 1);

	fixture.ResetCounts();
	QVERIFY(fixture.controller->GetUserObjectIdBySid("S-1-5-21-unknown", &isRead).isEmpty());
	QVERIFY(isRead);
	QCOMPARE(fixture.users->m_loadCount, 0);

	// Users without a SID do not match an unknown one
	fixture.AddUser("local", QByteArray());
	QVERIFY(fixture.controller->GetUserObjectIdBySid(QByteArray()).isEmpty());
}


void CLdapAuthorizationControllerTest::testUserBySid_CollectionWithoutFilters_FindsTheRightOne()
{
	CFixture fixture;
	fixture.AddUsers(5);
	const QByteArray userId = fixture.AddUser("wanted", "S-1-5-21-wanted");
	fixture.users->m_isFilterSupported = false;

	QCOMPARE(fixture.controller->GetUserObjectIdBySid("S-1-5-21-wanted"), userId);
	QVERIFY(fixture.controller->GetUserObjectIdBySid("S-1-5-21-unknown").isEmpty());
}


void CLdapAuthorizationControllerTest::testUserBySid_ReportsAFailedRead()
{
	CFixture fixture;
	fixture.AddUser("wanted", "S-1-5-21-wanted");
	fixture.users->m_isSelectionFailing = true;

	bool isRead = true;
	QVERIFY(fixture.controller->GetUserObjectIdBySid("S-1-5-21-wanted", &isRead).isEmpty());
	QVERIFY(!isRead);
}


void CLdapAuthorizationControllerTest::testExistingRole_LoadsOnlyTheRoleOfTheProductAndType()
{
	CFixture fixture;
	for (int i = 0; i < 20; ++i){
		fixture.AddRole("Product", false, false);
		fixture.AddRole("Other" + QByteArray::number(i), true, false);
	}
	const QByteArray defaultRoleId = fixture.AddRole("Product", true, false);
	const QByteArray guestRoleId = fixture.AddRole("Product", false, true);
	fixture.ResetCounts();

	QCOMPARE(fixture.controller->FindDefaultRole("Product"), defaultRoleId);
	QCOMPARE(fixture.controller->FindGuestRole("Product"), guestRoleId);
	QCOMPARE(fixture.roles->m_selectionCount, 2);
	QCOMPARE(fixture.roles->m_loadCount, 2);

	QVERIFY(fixture.controller->FindDefaultRole("Unknown").isEmpty());
}


void CLdapAuthorizationControllerTest::testExistingRole_CollectionWithoutFilters_FindsTheRightOne()
{
	CFixture fixture;
	fixture.AddRole("Other", true, false);
	fixture.AddRole("Product", false, true);
	const QByteArray defaultRoleId = fixture.AddRole("Product", true, false);
	fixture.roles->m_isFilterSupported = false;

	QCOMPARE(fixture.controller->FindDefaultRole("Product"), defaultRoleId);
	QVERIFY(fixture.controller->FindGuestRole("Other").isEmpty());
}


void CLdapAuthorizationControllerTest::testAuthorization_WrongPasswordLoadsNoUsers()
{
	const QByteArray login = GetKnownLogin();
	if (imtauth::CLdapUserCollectionControllerComp::GetSidForUser(login).isEmpty()){
		QSKIP("The directory of this computer does not know the account of the test");
	}

	CFixture fixture;
	fixture.AddUsers(40);
	fixture.ResetCounts();

	QVERIFY(!fixture.SignIn(login, QStringLiteral("Wrong_Pass_1")).isEmpty());
	QCOMPARE(fixture.users->m_loadCount, 0);
	QCOMPARE(fixture.roles->m_selectionCount, 0);
}


void CLdapAuthorizationControllerTest::testAuthorization_RightPasswordFindsTheUserBySid()
{
	const QByteArray login = GetKnownLogin();
	const QByteArray sid = imtauth::CLdapUserCollectionControllerComp::GetSidForUser(login);
	if (sid.isEmpty()){
		QSKIP("The directory of this computer does not know the account of the test");
	}

	CFixture fixture;
	fixture.AddUsers(5);
	const QByteArray userId = fixture.AddUser("earlier-login", sid);
	const int userCount = fixture.users->GetElementsCount();

	fixture.SignIn(login, QStringLiteral("Right_Pass_1"));

	// The same account under the new login, no second one
	QCOMPARE(fixture.users->GetElementsCount(), userCount);
	imtbase::IObjectCollection::DataPtr dataPtr;
	QVERIFY(fixture.users->GetObjectData(userId, dataPtr));
	const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
	QVERIFY(userInfoPtr != nullptr);
	QCOMPARE(userInfoPtr->GetId(), login);
}


void CLdapAuthorizationControllerTest::testAuthorization_UnreadUsersRefuseTheSignIn()
{
	const QByteArray login = GetKnownLogin();
	const QByteArray sid = imtauth::CLdapUserCollectionControllerComp::GetSidForUser(login);
	if (sid.isEmpty()){
		QSKIP("The directory of this computer does not know the account of the test");
	}

	CFixture fixture;
	fixture.AddUser("earlier-login", sid);
	const int userCount = fixture.users->GetElementsCount();
	fixture.users->m_isSelectionFailing = true;

	QCOMPARE(fixture.SignIn(login, QStringLiteral("Right_Pass_1")), QStringLiteral("The user cannot be read at the moment. Please try again later."));
	QCOMPARE(fixture.users->GetElementsCount(), userCount);
}


void CLdapAuthorizationControllerTest::testAuthorization_NewUserWithoutDefaultRoleGetsItLater()
{
	const QByteArray login = GetKnownLogin();
	if (imtauth::CLdapUserCollectionControllerComp::GetSidForUser(login).isEmpty()){
		QSKIP("The directory of this computer does not know the account of the test");
	}

	CFixture fixture;
	fixture.roles->m_isInsertionFailing = true;
	fixture.SignIn(login, QStringLiteral("Right_Pass_1"));

	imtbase::IObjectCollection::DataPtr dataPtr;
	const imtauth::IUserInfo* userInfoPtr = fixture.GetOnlyUser(dataPtr);
	QVERIFY(userInfoPtr != nullptr);
	QVERIFY(userInfoPtr->GetRoles("Product").isEmpty());
	QVERIFY(!userInfoPtr->GetProducts().contains("Product"));

	fixture.roles->m_isInsertionFailing = false;
	fixture.SignIn(login, QStringLiteral("Right_Pass_1"));

	const QByteArray defaultRoleId = fixture.controller->FindDefaultRole("Product");
	QVERIFY(!defaultRoleId.isEmpty());
	userInfoPtr = fixture.GetOnlyUser(dataPtr);
	QVERIFY(userInfoPtr != nullptr);
	QCOMPARE(userInfoPtr->GetRoles("Product"), imtauth::IUserInfo::RoleIds{defaultRoleId});
}


void CLdapAuthorizationControllerTest::testAuthorization_StoredEmptyRoleIsReplaced()
{
	const QByteArray login = GetKnownLogin();
	const QByteArray sid = imtauth::CLdapUserCollectionControllerComp::GetSidForUser(login);
	if (sid.isEmpty()){
		QSKIP("The directory of this computer does not know the account of the test");
	}

	CFixture fixture;
	const QByteArray defaultRoleId = fixture.AddRole("Product", true, false);
	const QByteArray userId = fixture.AddUser(login, sid);
	fixture.SetUserRoles(userId, {QByteArray()});

	fixture.SignIn(login, QStringLiteral("Right_Pass_1"));

	imtbase::IObjectCollection::DataPtr dataPtr;
	const imtauth::IUserInfo* userInfoPtr = fixture.GetOnlyUser(dataPtr);
	QVERIFY(userInfoPtr != nullptr);
	QCOMPARE(userInfoPtr->GetRoles("Product"), imtauth::IUserInfo::RoleIds{defaultRoleId});
}


void CLdapAuthorizationControllerTest::testAuthorization_StoredEmptyRoleIsRemovedNextToOthers()
{
	const QByteArray login = GetKnownLogin();
	const QByteArray sid = imtauth::CLdapUserCollectionControllerComp::GetSidForUser(login);
	if (sid.isEmpty()){
		QSKIP("The directory of this computer does not know the account of the test");
	}

	CFixture fixture;
	fixture.AddRole("Product", true, false);
	const QByteArray userId = fixture.AddUser(login, sid);
	fixture.SetUserRoles(userId, {QByteArray(), "Administrator"});

	fixture.SignIn(login, QStringLiteral("Right_Pass_1"));

	// The role that an administrator gave stays the only one
	imtbase::IObjectCollection::DataPtr dataPtr;
	const imtauth::IUserInfo* userInfoPtr = fixture.GetOnlyUser(dataPtr);
	QVERIFY(userInfoPtr != nullptr);
	QCOMPARE(userInfoPtr->GetRoles("Product"), imtauth::IUserInfo::RoleIds{"Administrator"});
}


I_ADD_TEST(CLdapAuthorizationControllerTest);


