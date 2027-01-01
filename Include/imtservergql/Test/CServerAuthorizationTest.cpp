// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CServerAuthorizationTest.h"


#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMap>
#include <icomp/TSimComponentWrap.h>
#include <imod/TModelWrap.h>
#include <itest/CStandardTestExecutor.h>
#include <imtclientgql/CEnrollingServerCredentialProviderComp.h>
#include <imtcrypt/ISecretStore.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/CGqlResponse.h>
#include <imtservergql/CConnectionStatusSubscriberControllerComp.h>


namespace
{


typedef imtclientgql::IServerCredentialProvider Provider;


// The registration at the remote server
class CRegistrationClientComp: public icomp::CComponentBase, virtual public imtclientgql::IAsyncGqlClient
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CRegistrationClientComp)
		I_REGISTER_INTERFACE(imtclientgql::IAsyncGqlClient);
	I_END_COMPONENT

	QString status = QStringLiteral("Pending");
	bool isReachable = true;
	bool areTokensEnabled = true;
	mutable int requestCount = 0;
	mutable QByteArray lastQuery;

	QFuture<GqlResult> SendRequest(GqlRequestPtr requestPtr, imtbase::IUrlParam*) const override
	{
		++requestCount;
		lastQuery = requestPtr->GetQuery();
		if (!isReachable){
			return QtFuture::makeReadyValueFuture(GqlResult{{}, EC_NETWORK, QStringLiteral("Connection refused")});
		}

		QJsonObject payload{{"status", status}, {"clientProductId", "Product"}, {"verificationCode", "0000-0000"}, {"serverTokensEnabled", areTokensEnabled}};
		if (status == QStringLiteral("Authorized")){
			payload.insert("token", "imt_srv_token");
		}

		auto* responsePtr = new imtgql::CGqlResponse(requestPtr);
		responsePtr->SetResponseData(QJsonDocument(QJsonObject{{"data", QJsonObject{{"RequestServerEnrollment", payload}}}}).toJson(QJsonDocument::Compact));
		GqlResponsePtr response;
		response.SetPtr(responsePtr);

		return QtFuture::makeReadyValueFuture(GqlResult{response, EC_NONE, {}});
	}
};


class CMemorySecretStoreComp: public icomp::CComponentBase, virtual public imtcrypt::ISecretStore
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CMemorySecretStoreComp)
		I_REGISTER_INTERFACE(imtcrypt::ISecretStore);
	I_END_COMPONENT

	QMap<QByteArray, QByteArray> secrets;

	ReadResult GetSecret(const QByteArray& name, QByteArray& secret) const override
	{
		secret = secrets.value(name);

		return secrets.contains(name) ? RR_FOUND : RR_NOT_FOUND;
	}
	bool SetSecret(const QByteArray& name, const QByteArray& secret) override { secrets[name] = secret; return true; }
	bool AddSecret(const QByteArray& name, const QByteArray& secret) override
	{
		if (secrets.contains(name)){
			return false;
		}
		secrets[name] = secret;

		return true;
	}
	bool RemoveSecret(const QByteArray& name) override { secrets.remove(name); return true; }
	QByteArrayList GetSecretNames(bool* isReadPtr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return secrets.keys();
	}
};


class CConnection: virtual public imtcom::IConnectionStatusProvider
{
public:
	ConnectionStatus GetConnectionStatus() const override { return CS_CONNECTED; }
};


class CConnectionComp: public icomp::CComponentBase, public imod::TModelWrap<CConnection>
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CConnectionComp)
		I_REGISTER_INTERFACE(imtcom::IConnectionStatusProvider);
		I_REGISTER_INTERFACE(imod::IModel);
	I_END_COMPONENT
};


class CObservableProviderComp: public imod::TModelWrap<imtclientgql::CEnrollingServerCredentialProviderComp>
{
public:
	typedef imod::TModelWrap<imtclientgql::CEnrollingServerCredentialProviderComp> BaseClass;
	I_BEGIN_COMPONENT(CObservableProviderComp)
		I_REGISTER_INTERFACE(imod::IModel);
	I_END_COMPONENT
};


// Keeps what the clients are told
class CStatusPublisherComp: public imtservergql::CConnectionStatusSubscriberControllerComp
{
public:
	QStringList told;

	QString GetCurrentStatus() const { return CreateBodySubscription(); }

protected:
	void OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& changeSet) override
	{
		told << CreateBodySubscription();

		imtservergql::CConnectionStatusSubscriberControllerComp::OnModelChanged(modelId, changeSet);
	}
};


struct CFixture
{
	icomp::TSimSharedComponentPtr<CRegistrationClientComp> client;
	icomp::TSimSharedComponentPtr<CMemorySecretStoreComp> store;
	icomp::TSimSharedComponentPtr<CConnectionComp> connection;
	icomp::TSimSharedComponentPtr<CObservableProviderComp> provider;
	icomp::TSimSharedComponentPtr<CStatusPublisherComp> publisher;

	CFixture(const QString& status, int pollInterval, bool areTokensEnabled = true, bool isReachable = true, const QString& productName = QString())
	{
		client->status = status;
		client->areTokensEnabled = areTokensEnabled;
		client->isReachable = isReachable;
		client->InitComponent();
		store->InitComponent();
		connection->InitComponent();
		provider->SetIdAttr("ServerProductId", "Remote");
		provider->SetIdAttr("ProductId", "Product");
		provider->SetIntAttr("PollInterval", pollInterval);
		if (!productName.isEmpty()){
			provider->SetStringAttr("ProductName", productName);
		}
		provider->SetRef("SecretStore", store);
		provider->SetRef("AsyncClient", client);
		provider->InitComponent();
		publisher->SetRef("LoginStatusProvider", connection);
		publisher->SetRef("ServerCredentialProvider", provider);
		publisher->InitComponent();
	}

	bool IsTold(const QString& status) { return publisher->GetCurrentStatus().contains('"' + status + '"') && !publisher->told.isEmpty() && publisher->told.last().contains('"' + status + '"'); }
};


} // namespace


void CServerAuthorizationTest::ClientsAreToldTheAuthorization()
{
	CFixture fixture(QStringLiteral("Pending"), 1000);
	QCOMPARE(fixture.provider->GetAuthorizationStatus(), Provider::AS_UNKNOWN);

	QTRY_VERIFY(fixture.IsTold("NotAuthorized"));
	QCOMPARE(fixture.provider->GetAuthorizationStatus(), Provider::AS_NOT_AUTHORIZED);

	fixture.client->status = QStringLiteral("Authorized");
	QTRY_VERIFY(fixture.IsTold("Connected"));
	QCOMPARE(fixture.provider->GetServerToken(), QByteArray("imt_srv_token"));

	fixture.client->status = QStringLiteral("Rejected");
	QTRY_VERIFY(fixture.IsTold("NotAuthorized"));
	QVERIFY(fixture.provider->GetServerToken().isEmpty());
}


void CServerAuthorizationTest::ServerWithoutTokensNeedsNoAuthorization()
{
	CFixture fixture(QStringLiteral("Pending"), 60000, false);

	QTRY_COMPARE(fixture.provider->GetAuthorizationStatus(), Provider::AS_AUTHORIZED);
	QVERIFY(fixture.publisher->GetCurrentStatus().contains("\"Connected\""));
}


void CServerAuthorizationTest::RefusalIsCheckedAtOnce()
{
	CFixture fixture(QStringLiteral("Authorized"), 60000);
	QTRY_COMPARE(fixture.provider->GetAuthorizationStatus(), Provider::AS_AUTHORIZED);

	fixture.client->status = QStringLiteral("Rejected");
	for (int i = 0; i < 10; ++i){
		fixture.provider->CheckAuthorization();
	}

	// Long before the next regular check, and the refusals are one question
	QTRY_VERIFY_WITH_TIMEOUT(fixture.IsTold("NotAuthorized"), 4000);
	QCOMPARE(fixture.client->requestCount, 2);
}


void CServerAuthorizationTest::ServerThatDoesNotAnswerChangesNothing()
{
	CFixture fixture(QStringLiteral("Authorized"), 1000);
	QTRY_COMPARE(fixture.provider->GetAuthorizationStatus(), Provider::AS_AUTHORIZED);

	fixture.client->isReachable = false;
	const int requestCount = fixture.client->requestCount;
	QTRY_VERIFY(fixture.client->requestCount > requestCount);
	QTest::qWait(50);
	QCOMPARE(fixture.provider->GetAuthorizationStatus(), Provider::AS_AUTHORIZED);
	QCOMPARE(fixture.provider->GetServerToken(), QByteArray("imt_srv_token"));
}


void CServerAuthorizationTest::AdministratorSeesTheNameOfTheProduct()
{
	// Users know the product by another name than by its ID
	CFixture fixture(QStringLiteral("Pending"), 60000, true, true, QStringLiteral("Impresono Studio"));

	QTRY_VERIFY(fixture.client->requestCount > 0);
	QVERIFY2(fixture.client->lastQuery.contains("Impresono Studio"), fixture.client->lastQuery.constData());
}


I_ADD_TEST(CServerAuthorizationTest);
