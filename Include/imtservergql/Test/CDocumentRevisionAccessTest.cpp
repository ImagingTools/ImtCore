// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CDocumentRevisionAccessTest.h"


// ACF includes
#include <ilog/CMessage.h>
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <iprm/TParamsPtr.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtauth/ITenantFilterParam.h>
#include <imtbase/CObjectCollection.h>
#include <imtcol/IDocumentIdFilter.h>
#include <imtcol/IObjectIdFilter.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtservergql/CDocumentRevisionControllerComp.h>


namespace
{


/**
	A collection counting the documents as the SQL filter selects them: "own-doc" is in the space of the request,
	"system-doc" is a system document, selected up to the access level of the filter to the system documents,
	"foreign-doc" is in a space of somebody else.
*/
class CSpaceCollectionComp: public icomp::CComponentBase, public imtbase::CObjectCollection
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CSpaceCollectionComp)
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
	I_END_COMPONENT

	bool isReadable = true;
	// A collection that ignores the tenant filter selects every document asked for
	bool knowsSpaces = true;

	Ids GetElementIds(int /*offset*/, int /*count*/, const iprm::IParamsSet* selectionParamsPtr, ilog::IMessageConsumer* logPtr) const override
	{
		if (!isReadable){
			if (logPtr != nullptr){
				logPtr->AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_ERROR, 0, "The collection could not be read", "Test")));
			}

			return Ids();
		}

		iprm::TParamsPtr<imtauth::ITenantFilterParam> tenantFilterPtr(selectionParamsPtr, QByteArrayLiteral("TenantFilter"), false);
		iprm::TParamsPtr<imtcol::IObjectIdFilter> objectIdFilterPtr(selectionParamsPtr, imtcol::IObjectIdFilter::PARAM_ID, false);
		if (!tenantFilterPtr.IsValid() || !objectIdFilterPtr.IsValid()){
			return Ids();
		}

		Ids retVal;
		for (const QByteArray& documentId : objectIdFilterPtr->GetObjectIds()){
			const bool isInSpace = documentId == QByteArrayLiteral("system-doc") && tenantFilterPtr->GetTenantId() == imtbase::s_systemTenantId.toByteArray();
			if (!knowsSpaces || isInSpace == (tenantFilterPtr->GetFilterMode() == imtauth::TFM_INCLUDE)){
				retVal.push_back(documentId);
			}
		}

		return retVal;
	}

	int GetElementsCount(const iprm::IParamsSet* selectionParamsPtr, ilog::IMessageConsumer* /*logPtr*/) const override
	{
		iprm::TParamsPtr<imtauth::ITenantFilterParam> tenantFilterPtr(selectionParamsPtr, QByteArrayLiteral("TenantFilter"), false);
		iprm::TParamsPtr<imtcol::IDocumentIdFilter> documentIdFilterPtr(selectionParamsPtr, QByteArrayLiteral("DocumentIdFilter"), false);
		if (!tenantFilterPtr.IsValid() || !documentIdFilterPtr.IsValid()){
			return 0;
		}

		int retVal = 0;
		for (const QByteArray& documentId : documentIdFilterPtr->GetDocumentIds()){
			if (IsSelected(*tenantFilterPtr, documentId)){
				++retVal;
			}
		}

		return retVal;
	}

private:
	static bool IsSelected(const imtauth::ITenantFilterParam& tenantFilter, const QByteArray& documentId)
	{
		if (documentId == QByteArrayLiteral("own-doc")){
			return true;
		}

		if (documentId == QByteArrayLiteral("system-doc")){
			return tenantFilter.GetMinimumAccessLevel() <= tenantFilter.GetSystemDocumentsAccessLevel();
		}

		return false;
	}
};


class CRevisionControllerComp: public imtservergql::CDocumentRevisionControllerComp
{
public:
	typedef imtservergql::CDocumentRevisionControllerComp BaseClass;
	I_BEGIN_COMPONENT(CRevisionControllerComp)
	I_END_COMPONENT

	using BaseClass::CheckDocumentAccess;
};


// A copy keeps the type, as the copy of a user component does; the type decides whether the user is the superuser
class CTestUser: public imtauth::CIdentifiableUserInfo
{
public:
	bool isAdmin = false;

	bool IsAdmin() const override
	{
		return isAdmin;
	}

	istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override
	{
		istd::TDelPtr<CTestUser> clonePtr(new CTestUser);
		if (!clonePtr->CopyFrom(*this, mode)){
			return istd::IChangeableUniquePtr();
		}

		clonePtr->isAdmin = isAdmin;

		return istd::IChangeableUniquePtr(clonePtr.PopPtr());
	}
};


struct CFixture
{
	icomp::TSimSharedComponentPtr<CSpaceCollectionComp> collection;
	icomp::TSimSharedComponentPtr<CRevisionControllerComp> controller;

	explicit CFixture(bool tenantFilterEnabled = true)
	{
		collection->InitComponent();

		controller->InsertMultiAttr("CollectionIds", QByteArrayLiteral("Accounts"));
		controller->InsertMultiRef("ObjectCollections", collection);
		controller->SetBoolAttr("TenantFilterEnabled", tenantFilterEnabled);
		controller->InitComponent();
	}

	bool Check(const imtgql::CGqlRequest& request, const QByteArray& objectId, imtauth::IDocumentShareInfo::AccessLevel accessLevel, QString& errorMessage)
	{
		return controller->CheckDocumentAccess(request, QByteArrayLiteral("Accounts"), *collection, objectId, accessLevel, errorMessage);
	}
};


/**
	The request of a member of the organization A; the superuser outside of organizations without one, unless \a tenantId
	is given. A personal token of the user bounds its permissions.
*/
void CreateRequest(bool isSuperuser, imtgql::CGqlRequest& request, const QByteArray& tenantId = QByteArray(), bool hasPermissionBoundary = false)
{
	CTestUser user;
	user.SetId(isSuperuser ? QByteArrayLiteral("su") : QByteArrayLiteral("carol"));
	user.isAdmin = isSuperuser;

	imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
	contextPtr->SetUserId(user.GetId());
	contextPtr->SetTenantId(isSuperuser ? tenantId : QByteArrayLiteral("A"));
	contextPtr->SetUserInfo(&user);
	if (hasPermissionBoundary){
		contextPtr->SetPermissionBoundary(QByteArrayList());
	}
	request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));
}


} // namespace


// private slots

void CDocumentRevisionAccessTest::MemberReadsTheRevisionsOfSystemDocumentsTest()
{
	CFixture fixture;
	imtgql::CGqlRequest request;
	CreateRequest(false, request);

	QString errorMessage;
	QVERIFY(fixture.Check(request, QByteArrayLiteral("system-doc"), imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage));
	QVERIFY(fixture.Check(request, QByteArrayLiteral("own-doc"), imtauth::IDocumentShareInfo::DAL_OWNER, errorMessage));
	QVERIFY(errorMessage.isEmpty());
}


void CDocumentRevisionAccessTest::MemberDoesNotChangeTheRevisionsOfSystemDocumentsTest()
{
	CFixture fixture;
	imtgql::CGqlRequest request;
	CreateRequest(false, request);

	for (const imtauth::IDocumentShareInfo::AccessLevel accessLevel : {imtauth::IDocumentShareInfo::DAL_EDIT, imtauth::IDocumentShareInfo::DAL_OWNER}){
		QString errorMessage;
		QVERIFY(!fixture.Check(request, QByteArrayLiteral("system-doc"), accessLevel, errorMessage));
		QVERIFY(errorMessage.contains(QStringLiteral("cannot be changed")));
	}
}


void CDocumentRevisionAccessTest::SuperuserChangesTheRevisionsOfSystemDocumentsTest()
{
	CFixture fixture;
	imtgql::CGqlRequest request;
	CreateRequest(true, request);

	QString errorMessage;
	QVERIFY(fixture.Check(request, QByteArrayLiteral("system-doc"), imtauth::IDocumentShareInfo::DAL_EDIT, errorMessage));
	QVERIFY(fixture.Check(request, QByteArrayLiteral("system-doc"), imtauth::IDocumentShareInfo::DAL_OWNER, errorMessage));
}


void CDocumentRevisionAccessTest::DocumentOfAnotherSpaceIsMissingTest()
{
	CFixture fixture;
	imtgql::CGqlRequest request;
	CreateRequest(false, request);

	for (const imtauth::IDocumentShareInfo::AccessLevel accessLevel : {imtauth::IDocumentShareInfo::DAL_VIEW, imtauth::IDocumentShareInfo::DAL_EDIT}){
		QString errorMessage;
		QVERIFY(!fixture.Check(request, QByteArrayLiteral("foreign-doc"), accessLevel, errorMessage));
		QVERIFY(errorMessage.contains(QStringLiteral("does not exist")));
	}
}


void CDocumentRevisionAccessTest::CheckIsOffWithoutTheTenantFilterTest()
{
	CFixture fixture(false);
	imtgql::CGqlRequest request;
	CreateRequest(false, request);

	QString errorMessage;
	QVERIFY(fixture.Check(request, QByteArrayLiteral("foreign-doc"), imtauth::IDocumentShareInfo::DAL_OWNER, errorMessage));
}


void CDocumentRevisionAccessTest::SystemDocumentsAreCheckedWithoutTheTenantFilterTest()
{
	CFixture fixture(false);

	imtgql::CGqlRequest memberRequest;
	CreateRequest(false, memberRequest);

	QString errorMessage;
	QVERIFY(fixture.Check(memberRequest, QByteArrayLiteral("system-doc"), imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage));
	QVERIFY(errorMessage.isEmpty());

	for (const imtauth::IDocumentShareInfo::AccessLevel accessLevel : {imtauth::IDocumentShareInfo::DAL_EDIT, imtauth::IDocumentShareInfo::DAL_OWNER}){
		errorMessage.clear();
		QVERIFY(!fixture.Check(memberRequest, QByteArrayLiteral("system-doc"), accessLevel, errorMessage));
		QVERIFY(errorMessage.contains(QStringLiteral("cannot be changed")));
	}

	imtgql::CGqlRequest superuserRequest;
	CreateRequest(true, superuserRequest, QByteArrayLiteral("A"));

	errorMessage.clear();
	QVERIFY(fixture.Check(superuserRequest, QByteArrayLiteral("system-doc"), imtauth::IDocumentShareInfo::DAL_OWNER, errorMessage));
}


// Whether the document is a system document is not known, so nothing is allowed
void CDocumentRevisionAccessTest::UnreadableSpaceIsRefusedWithoutTheTenantFilterTest()
{
	CFixture fixture(false);
	fixture.collection->isReadable = false;

	imtgql::CGqlRequest request;
	CreateRequest(false, request);

	QString errorMessage;
	QVERIFY(!fixture.Check(request, QByteArrayLiteral("system-doc"), imtauth::IDocumentShareInfo::DAL_EDIT, errorMessage));
	QVERIFY(errorMessage.contains(QStringLiteral("could not be read")));
}


void CDocumentRevisionAccessTest::CollectionWithoutSpacesHasNoSystemDocumentsTest()
{
	CFixture fixture(false);
	fixture.collection->knowsSpaces = false;

	imtgql::CGqlRequest request;
	CreateRequest(false, request);

	QString errorMessage;
	QVERIFY(fixture.Check(request, QByteArrayLiteral("foreign-doc"), imtauth::IDocumentShareInfo::DAL_OWNER, errorMessage));
}


// In an organization a personal token of the superuser only reads the revisions of a system document, a session changes them
void CDocumentRevisionAccessTest::SuperuserTokenDoesNotChangeTheRevisionsOfSystemDocumentsTest()
{
	CFixture fixture;

	imtgql::CGqlRequest tokenRequest;
	CreateRequest(true, tokenRequest, QByteArrayLiteral("A"), true);

	QString errorMessage;
	QVERIFY(fixture.Check(tokenRequest, QByteArrayLiteral("system-doc"), imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage));
	QVERIFY(!fixture.Check(tokenRequest, QByteArrayLiteral("system-doc"), imtauth::IDocumentShareInfo::DAL_EDIT, errorMessage));
	QVERIFY(errorMessage.contains(QStringLiteral("cannot be changed")));

	imtgql::CGqlRequest sessionRequest;
	CreateRequest(true, sessionRequest, QByteArrayLiteral("A"));

	errorMessage.clear();
	QVERIFY(fixture.Check(sessionRequest, QByteArrayLiteral("system-doc"), imtauth::IDocumentShareInfo::DAL_EDIT, errorMessage));
}


I_ADD_TEST(CDocumentRevisionAccessTest);


