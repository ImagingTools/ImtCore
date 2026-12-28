// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CPermissionPublicationTest.h"


// Qt includes
#include <QtCore/QMutex>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <iprm/CIdParamComp.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/IRoleTemplateProvider.h>
#include <imtauthgql/CAuthorizationServerProductInfoComp.h>
#include <imtclientgql/IGqlClient.h>
#include <imtclientgql/IServerCredentialProvider.h>
#include <imtgql/CGqlResponse.h>
#include <imtlic/CProductInfoComp.h>


/**
	The authorization server: takes every publication and names the root organization of the product.
*/
class CTestAuthorizationServerComp: public icomp::CComponentBase, virtual public imtclientgql::IGqlClient
{
public:
	using BaseClass = icomp::CComponentBase;

	I_BEGIN_COMPONENT(CTestAuthorizationServerComp);
		I_REGISTER_INTERFACE(imtclientgql::IGqlClient);
	I_END_COMPONENT;

	QByteArray GetPublication() const
	{
		QMutexLocker locker(&m_mutex);

		return m_publication;
	}

	// reimplemented (imtclientgql::IGqlClient)
	virtual GqlResult SendRequest(GqlRequestPtr requestPtr, imtbase::IUrlParam* /*urlParamPtr*/) const override
	{
		QByteArray responseData = QByteArrayLiteral(R"({"data":{"GetServerTokenFeatures":{"features":[]}}})");
		if (requestPtr->GetCommandId() == QByteArrayLiteral("PublishProductPermissions")){
			QMutexLocker locker(&m_mutex);
			m_publication = requestPtr->GetQuery();
			responseData = QByteArrayLiteral(R"({"data":{"PublishProductPermissions":{"success":true,"rootOrganizationId":"root"}}})");
		}

		imtgql::CGqlResponse* responsePtr = new imtgql::CGqlResponse(requestPtr);
		responsePtr->SetResponseData(responseData);

		GqlResult retVal;
		retVal.responsePtr.SetPtr(responsePtr);

		return retVal;
	}

	virtual bool SendRequestNoWait(GqlRequestPtr /*requestPtr*/, imtbase::IUrlParam* /*urlParamPtr*/) const override
	{
		return false;
	}

private:
	/// The requests come from the thread of the publisher
	mutable QMutex m_mutex;
	mutable QByteArray m_publication;
};


class CTestServerCredentialComp: public icomp::CComponentBase, virtual public imtclientgql::IServerCredentialProvider
{
public:
	using BaseClass = icomp::CComponentBase;

	I_BEGIN_COMPONENT(CTestServerCredentialComp);
		I_REGISTER_INTERFACE(imtclientgql::IServerCredentialProvider);
	I_END_COMPONENT;

	// reimplemented (imtclientgql::IServerCredentialProvider)
	virtual QByteArray GetServerToken() const override
	{
		return QByteArrayLiteral("server");
	}
};


class CTestRoleTemplateProviderComp: public icomp::CComponentBase, virtual public imtauth::IRoleTemplateProvider
{
public:
	using BaseClass = icomp::CComponentBase;

	I_BEGIN_COMPONENT(CTestRoleTemplateProviderComp);
		I_REGISTER_INTERFACE(imtauth::IRoleTemplateProvider);
	I_END_COMPONENT;

	void SetValid(bool isValid)
	{
		m_isValid = isValid;
	}

	// reimplemented (imtauth::IRoleTemplateProvider)
	virtual bool GetRoleTemplates(
				imtlic::IProductInfo& /*productInfo*/,
				imtauth::RoleTemplateSet& templates,
				QString& errorMessage) const override
	{
		// A provider may have read a part of the templates before it finds the mistake
		imtauth::RoleTemplate role;
		role.roleId = QByteArrayLiteral("StandardViewer");
		role.names.append({QByteArrayLiteral("en_US"), QStringLiteral("Viewer")});
		role.permissions.append(QByteArrayLiteral("/Devices/View"));
		templates.roles.append(role);
		templates.defaultRoleId = role.roleId;

		if (!m_isValid){
			errorMessage = QStringLiteral("Not valid");
		}

		return m_isValid;
	}

private:
	bool m_isValid = true;
};


class CPublicationFixture
{
public:
	CPublicationFixture()
	{
		product->InitComponent();
		product->SetProductId(QByteArrayLiteral("Product"));
		server->InitComponent();
		credential->InitComponent();
		templates->InitComponent();
		rootOrganizationId->InitComponent();

		publisher->SetRef("ProductInfo", product);
		publisher->SetRef("ApiClient", server);
		publisher->SetRef("ServerCredentialProvider", credential);
		publisher->SetRef("RoleTemplateProvider", templates);
		publisher->SetRef("RootOrganizationId", rootOrganizationId);
	}

	icomp::TSimSharedComponentPtr<imtlic::CProductInfoComp> product;
	icomp::TSimSharedComponentPtr<CTestAuthorizationServerComp> server;
	icomp::TSimSharedComponentPtr<CTestServerCredentialComp> credential;
	icomp::TSimSharedComponentPtr<CTestRoleTemplateProviderComp> templates;
	icomp::TSimSharedComponentPtr<iprm::CIdParamComp> rootOrganizationId;
	icomp::TSimSharedComponentPtr<imtauthgql::CAuthorizationServerProductInfoComp> publisher;
};


// private slots

void CPermissionPublicationTest::testPublish_FillsTheEmptyRootOrganization()
{
	CPublicationFixture fixture;
	fixture.publisher->InitComponent();

	QTRY_COMPARE(fixture.rootOrganizationId->GetId(), QByteArrayLiteral("root"));
	QVERIFY(fixture.server->GetPublication().contains("StandardViewer"));
}


void CPermissionPublicationTest::testPublish_KeepsTheChosenRootOrganization()
{
	CPublicationFixture fixture;
	fixture.rootOrganizationId->SetId(QByteArrayLiteral("chosen"));
	fixture.publisher->InitComponent();

	QTRY_VERIFY(!fixture.server->GetPublication().isEmpty());

	// The answer reaches the parameter through the event loop
	QTest::qWait(200);
	QCOMPARE(fixture.rootOrganizationId->GetId(), QByteArrayLiteral("chosen"));
}


void CPermissionPublicationTest::testPublish_InvalidTemplatesAreLeftOut()
{
	CPublicationFixture fixture;
	fixture.templates->SetValid(false);
	fixture.publisher->InitComponent();

	QTRY_VERIFY(!fixture.server->GetPublication().isEmpty());
	QVERIFY(!fixture.server->GetPublication().contains("StandardViewer"));
}


I_ADD_TEST(CPermissionPublicationTest);

