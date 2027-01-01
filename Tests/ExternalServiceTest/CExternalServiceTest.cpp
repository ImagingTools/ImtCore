// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CExternalServiceTest.h"


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <icomp/TSimComponentsFactory.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>
#include <istd/TSingleFactory.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtbase/CObjectCollection.h>
#include <imtcrypt/ISecretProtector.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtintegration/CExternalServiceCatalogComp.h>
#include <imtintegration/CExternalServiceConfigurationComp.h>
#include <imtintegration/CExternalServiceDescriptionComp.h>
#include <imtintegration/CExternalServiceRegistryComp.h>
#include <imtintegrationgql/CExternalServiceControllerComp.h>


using namespace imtintegration;


namespace
{


typedef IExternalServiceRegistry Registry;

const QByteArray s_tenantA = "tenant-a";
const QByteArray s_tenantB = "tenant-b";
const QByteArray s_apiKey = "sk-test-secret-value";


class CTestProtectorComp: public icomp::CComponentBase, virtual public imtcrypt::ISecretProtector
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestProtectorComp);
		I_REGISTER_INTERFACE(imtcrypt::ISecretProtector);
	I_END_COMPONENT;

	// reimplemented (imtcrypt::ISecretProtector)
	virtual bool Protect(const QByteArray& secret, QByteArray& protectedSecret) const override
	{
		protectedSecret = "P:" + secret.toHex();

		return true;
	}

	virtual bool Unprotect(const QByteArray& protectedSecret, QByteArray& secret) const override
	{
		secret = protectedSecret.startsWith("P:") ? QByteArray::fromHex(protectedSecret.mid(2)) : QByteArray();

		return !secret.isEmpty();
	}
};


class CTestCollectionComp: public icomp::CComponentBase, public imtbase::CObjectCollection
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestCollectionComp);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
	I_END_COMPONENT;

	CTestCollectionComp()
	{
		RegisterFactory<istd::TSingleFactory<istd::IChangeable, CIdentifiableExternalServiceConfiguration>>("ExternalServiceConfiguration");
	}

	// reimplemented (imtbase::IObjectCollection)
	virtual bool GetObjectData(const Id& objectId, DataPtr& dataPtr, const iprm::IParamsSet* dataConfigurationPtr = nullptr) const override
	{
		return !isBroken && imtbase::CObjectCollection::GetObjectData(objectId, dataPtr, dataConfigurationPtr);
	}

	bool isBroken = false;
};


/**
	Registry without network: answers the connection check and the names of the hosts itself.
*/
class CTestRegistryComp: public CExternalServiceRegistryComp
{
public:
	typedef CExternalServiceRegistryComp BaseClass;

	I_BEGIN_COMPONENT(CTestRegistryComp);
	I_END_COMPONENT;

	mutable QList<QPair<QUrl, QByteArray>> requests;
	int httpStatus = 200;
	QByteArray body;
	QHostAddress hostAddress = QHostAddress("93.184.216.34");

protected:
	// reimplemented (CExternalServiceRegistryComp)
	virtual CheckReply ReadAddress(const QUrl& url, const imtassist::IHttpAssistantProvider::Settings& settings) const override
	{
		requests.append(qMakePair(url, settings.authHeaderName + ": " + settings.authValuePrefix + settings.apiKey));

		CheckReply retVal;
		retVal.httpStatus = httpStatus;
		retVal.body = body;

		return retVal;
	}

	virtual QList<QHostAddress> ResolveHost(const QString& /*hostName*/) const override
	{
		return {hostAddress};
	}
};


class CTestController: public imtintegrationgql::CExternalServiceControllerComp
{
public:
	using imtintegrationgql::CExternalServiceControllerComp::CreateInternalResponse;
};


typedef icomp::TSimSharedComponentPtr<CTestProtectorComp> TestProtector;
typedef icomp::TSimSharedComponentPtr<CTestCollectionComp> TestCollection;
typedef icomp::TSimSharedComponentPtr<CTestRegistryComp> TestRegistry;
typedef icomp::TSimSharedComponentPtr<CExternalServiceCatalogComp> TestCatalog;
typedef icomp::TSimSharedComponentPtr<CExternalServiceDescriptionComp> TestDescription;


struct Fixture
{
	explicit Fixture(bool allowCustomEndpoints = false)
	{
		catalog->InsertMultiAttr("CategoryIds", QByteArray("generation"));
		catalog->InsertMultiAttr("CategoryIds", QByteArray("assistant"));
		catalog->InsertMultiAttr("CategoryNames", QString("Generation"));
		catalog->InsertMultiAttr("CategoryNames", QString("Assistants"));
		catalog->InsertMultiAttr("ModelCategoryIds", QByteArray("assistant"));

		// Out of the order of the categories on purpose
		TestDescription& claude = AddService("claude", "Claude", "assistant", {"manual", "direct"});
		claude->SetIdAttr("Preset", "anthropic");
		TestDescription& chatGpt = AddService("chatgpt", "ChatGPT", "assistant", {"manual", "direct"});
		chatGpt->SetIdAttr("Preset", "openai");
		TestDescription& own = AddService("own", "Own server", "assistant", {"direct"});
		own->SetIdAttr("Preset", "openai-compatible");
		own->SetBoolAttr("EndpointEditable", true);
		TestDescription& suno = AddService("suno", "Suno", "generation", {"manual", "local"});
		suno->SetBoolAttr("EnabledByDefault", true);
		TestDescription& converter = AddService("converter", "Converter", "generation", {"direct"});
		converter->SetStringAttr("Endpoint", "https://converter.test/v1/jobs");
		converter->SetStringAttr("CheckEndpoint", "https://converter.test/v1/account");
		converter->SetIdAttr("AuthHeaderName", "x-api-key");
		converter->SetIdAttr("AuthValuePrefix", "");

		for (TestDescription& description: descriptions){
			description->InitComponent();
			catalog->InsertMultiRef("Services", description);
		}

		catalog->InitComponent();
		protector->InitComponent();
		collection->InitComponent();

		registry->SetRef("Catalog", catalog);
		registry->SetRef("ConfigurationCollection", collection);
		registry->SetRef("SecretProtector", protector);
		registry->SetFactory("ConfigurationFactory", &configurationFactory);
		registry->SetBoolAttr("AllowCustomEndpoints", allowCustomEndpoints);
		registry->InitComponent();
	}

	TestDescription& AddService(const QByteArray& id, const QString& name, const QByteArray& categoryId, const QByteArrayList& workModes)
	{
		descriptions.emplace_back();
		TestDescription& description = descriptions.back();
		description->SetIdAttr("ServiceId", id);
		description->SetStringAttr("Name", name);
		description->SetIdAttr("CategoryId", categoryId);
		for (const QByteArray& workMode: workModes){
			description->InsertMultiAttr("WorkModes", workMode);
		}

		return description;
	}

	Registry::Service Get(const QByteArray& serviceId, const QByteArray& tenantId = s_tenantA)
	{
		Registry::Service retVal;
		registry->GetService(tenantId, serviceId, retVal);

		return retVal;
	}

	Registry::SaveResult Save(
				const Registry::Service& service,
				Registry::ApiKeyChange change = Registry::AKC_KEEP,
				const QByteArray& apiKey = QByteArray(),
				const QByteArray& tenantId = s_tenantA)
	{
		return registry->SaveService(tenantId, service, change, apiKey, savedId);
	}

	Registry::Service Direct(const QByteArray& serviceId, const QString& model = "test-model")
	{
		Registry::Service retVal = Get(serviceId);
		retVal.isEnabled = true;
		retVal.workMode = WorkMode::s_direct;
		retVal.model = model;

		return retVal;
	}

	std::list<TestDescription> descriptions;
	TestCatalog catalog;
	TestProtector protector;
	TestCollection collection;
	icomp::TSimComponentsFactory<CExternalServiceConfigurationComp> configurationFactory;
	TestRegistry registry;
	QByteArray savedId;
};


Registry::Service CreateCustomService(const QString& name, const QByteArray& categoryId, const QString& endpoint = QString())
{
	Registry::Service retVal;
	retVal.description.name = name;
	retVal.description.categoryId = categoryId;
	retVal.isEnabled = true;
	retVal.workMode = WorkMode::s_manual;
	retVal.endpoint = endpoint;

	return retVal;
}


struct ControllerFixture: Fixture
{
	ControllerFixture()
	{
		controller.SetRef("ServiceRegistry", registry);
		controller.InitComponent();
	}

	QJsonObject Send(
				const QByteArray& commandId,
				const QVariantMap& input,
				const QByteArrayList& permissions,
				QString& errorMessage,
				const QByteArray& tenantId = s_tenantA)
	{
		const bool isQuery = (commandId == "ExternalServicesGet");
		imtgql::CGqlRequest request(isQuery ? imtgql::IGqlRequest::RT_QUERY : imtgql::IGqlRequest::RT_MUTATION, commandId);
		imtgql::CGqlParamObject inputObject;
		for (auto iter = input.cbegin(); iter != input.cend(); ++iter){
			inputObject.InsertParam(iter.key().toUtf8(), iter.value());
		}

		request.AddParam("input", inputObject);

		imtauth::CUserInfo user;
		user.SetId("alice");
		user.SetLocalPermissions("product-1", permissions);

		imtgql::CGqlContext* contextPtr = new imtgql::CGqlContext;
		contextPtr->SetUserId("alice");
		contextPtr->SetTenantId(tenantId);
		contextPtr->SetProductId("product-1");
		contextPtr->SetTenantPermissions(permissions);
		contextPtr->SetUserInfo(&user);
		request.SetGqlContext(istd::TUniqueInterfacePtr<imtgql::IGqlContext>(contextPtr));

		errorMessage.clear();

		return controller.CreateInternalResponse(request, errorMessage);
	}

	icomp::TSimComponentWrap<CTestController> controller;
};


} // anonymous namespace


void CExternalServiceTest::testConfiguration_SerializeRoundTrip()
{
	CExternalServiceConfiguration configuration;
	configuration.SetTenantId(s_tenantA);

	IExternalServiceConfiguration::Entry entry;
	entry.serviceId = "claude";
	entry.isEnabled = true;
	entry.isDefault = true;
	entry.workMode = WorkMode::s_direct;
	entry.model = "test-model";
	entry.protectedApiKey = "P:00";
	entry.updatedAt = QDateTime::fromString("2027-01-01T10:00:00Z", Qt::ISODate);

	IExternalServiceConfiguration::Entry customEntry;
	customEntry.serviceId = "custom";
	customEntry.isCustom = true;
	customEntry.name = QString::fromUtf8("Кларнет");
	customEntry.categoryId = "generation";
	customEntry.endpoint = "https://clarinet.test";
	configuration.SetEntries({entry, customEntry});

	iser::CMemoryWriteArchive writeArchive;
	QVERIFY(configuration.Serialize(writeArchive));

	CExternalServiceConfiguration restored;
	iser::CMemoryReadArchive readArchive(writeArchive);
	QVERIFY(restored.Serialize(readArchive));
	QVERIFY(restored.IsEqual(configuration));
	QCOMPARE(restored.GetEntries().size(), 2);
	QCOMPARE(restored.GetEntries().at(1).name, customEntry.name);
}


void CExternalServiceTest::testCatalog_ServicesAndDefaults()
{
	Fixture fixture;

	Registry::Services services;
	QVERIFY(fixture.registry->GetServices(s_tenantA, services));
	QCOMPARE(services.size(), 5);
	QCOMPARE(services.at(0).description.id, QByteArray("suno"));
	QCOMPARE(services.at(2).description.id, QByteArray("claude"));

	QVERIFY(services.at(0).isEnabled);
	QCOMPARE(services.at(0).workMode, WorkMode::s_manual);
	QVERIFY(!services.at(2).isEnabled);
	QVERIFY(!services.at(2).hasApiKey);

	QVERIFY(!fixture.registry->GetServices(QByteArray(), services));
	QVERIFY(services.isEmpty());

	Registry::Service service;
	QVERIFY(!fixture.registry->GetService(s_tenantA, "unknown", service));

	Fixture open(true);
	QCOMPARE(fixture.registry->GetCustomWorkModes("assistant"), QByteArrayList({WorkMode::s_manual}));
	QCOMPARE(open.registry->GetCustomWorkModes("assistant"), QByteArrayList({WorkMode::s_manual, WorkMode::s_direct}));
	QCOMPARE(open.registry->GetCustomWorkModes("generation"), QByteArrayList({WorkMode::s_manual}));
}


void CExternalServiceTest::testSave_KeepsAndDropsApiKey()
{
	Fixture fixture(true);

	QCOMPARE(fixture.Save(fixture.Direct("claude"), Registry::AKC_SET, s_apiKey), Registry::SR_OK);
	QVERIFY(fixture.Get("claude").hasApiKey);

	// Protected in the collection
	imtbase::IObjectCollection::DataPtr dataPtr;
	QVERIFY(fixture.collection->GetObjectData(s_tenantA, dataPtr));
	const IExternalServiceConfiguration* configurationPtr = dynamic_cast<const IExternalServiceConfiguration*>(dataPtr.GetPtr());
	QVERIFY(configurationPtr != nullptr);
	QVERIFY(configurationPtr->GetEntries().at(0).protectedApiKey.startsWith("P:"));
	QVERIFY(!configurationPtr->GetEntries().at(0).protectedApiKey.contains(s_apiKey));

	Registry::Service service = fixture.Get("claude");
	service.model = "other-model";
	QCOMPARE(fixture.Save(service), Registry::SR_OK);

	Registry::Connection connection;
	QVERIFY(fixture.registry->GetConnection(s_tenantA, "claude", connection));
	QCOMPARE(connection.settings.apiKey, s_apiKey);
	QCOMPARE(connection.settings.model, QByteArray("other-model"));

	QCOMPARE(fixture.Save(service, Registry::AKC_CLEAR), Registry::SR_API_KEY_NEEDED);
	QVERIFY(fixture.Get("claude").hasApiKey);

	service.isEnabled = false;
	QCOMPARE(fixture.Save(service, Registry::AKC_CLEAR), Registry::SR_OK);
	QVERIFY(!fixture.Get("claude").hasApiKey);

	// The key of one address is never used for another one
	Registry::Service own = fixture.Direct("own");
	own.endpoint = "https://first.test/v1/chat/completions";
	QCOMPARE(fixture.Save(own, Registry::AKC_SET, s_apiKey), Registry::SR_OK);
	own.endpoint = "https://second.test/v1/chat/completions";
	QCOMPARE(fixture.Save(own), Registry::SR_API_KEY_NEEDED);
	own.isEnabled = false;
	QCOMPARE(fixture.Save(own), Registry::SR_OK);
	QVERIFY(!fixture.Get("own").hasApiKey);
}


void CExternalServiceTest::testSave_RefusesInvalidValues()
{
	Fixture fixture(true);

	QCOMPARE(fixture.Save(fixture.Direct("claude", ""), Registry::AKC_SET, s_apiKey), Registry::SR_INVALID_MODEL);
	QCOMPARE(fixture.Save(fixture.Direct("claude", "a\nb"), Registry::AKC_SET, s_apiKey), Registry::SR_INVALID_MODEL);
	QCOMPARE(fixture.Save(fixture.Direct("claude"), Registry::AKC_SET, "a\r\nHost: other"), Registry::SR_INVALID_API_KEY);
	QCOMPARE(fixture.Save(fixture.Direct("claude"), Registry::AKC_SET, QByteArray()), Registry::SR_INVALID_API_KEY);
	QCOMPARE(fixture.Save(fixture.Get("suno"), Registry::AKC_SET, s_apiKey), Registry::SR_INVALID_API_KEY);

	Registry::Service suno = fixture.Get("suno");
	suno.workMode = WorkMode::s_direct;
	QCOMPARE(fixture.Save(suno), Registry::SR_INVALID_WORK_MODE);

	Registry::Service own = fixture.Direct("own");
	const QStringList endpoints = {
		"",
		"http://server.test/v1/chat/completions",
		"https://localhost/v1/chat/completions",
		"https://10.1.2.3/v1/chat/completions",
		"https://[::1]/v1/chat/completions",
		"https://user:secret@server.test/v1/chat/completions",
		"https://server.test/v1/chat/completions?key=1",
		"https://server.test/{model}",
		"file:///etc/passwd"
	};
	for (const QString& endpoint: endpoints){
		own.endpoint = endpoint;
		QCOMPARE(fixture.Save(own, Registry::AKC_SET, s_apiKey), Registry::SR_INVALID_ENDPOINT);
	}

	Registry::Service unknown = fixture.Get("claude");
	unknown.description.id = "unknown";
	QCOMPARE(fixture.Save(unknown), Registry::SR_UNKNOWN_SERVICE);
	QCOMPARE(fixture.registry->RemoveService(s_tenantA, "unknown"), Registry::SR_UNKNOWN_SERVICE);
	QCOMPARE(fixture.Save(fixture.Get("suno"), Registry::AKC_KEEP, QByteArray(), QByteArray()), Registry::SR_STORAGE_ERROR);
}


void CExternalServiceTest::testSave_IncompleteServiceStaysDisabled()
{
	Fixture fixture;

	Registry::Service claude = fixture.Direct("claude", "");
	claude.isEnabled = false;
	claude.isDefault = true;
	QCOMPARE(fixture.Save(claude), Registry::SR_OK);
	QCOMPARE(fixture.Get("claude").workMode, WorkMode::s_direct);

	// Nobody can work with a disabled service, so it is not proposed either
	QVERIFY(!fixture.Get("claude").isDefault);
}


void CExternalServiceTest::testSave_OneDefaultForEachCategory()
{
	Fixture fixture;

	Registry::Service suno = fixture.Get("suno");
	suno.isDefault = true;
	QCOMPARE(fixture.Save(suno), Registry::SR_OK);

	Registry::Service claude = fixture.Get("claude");
	claude.isEnabled = true;
	claude.isDefault = true;
	QCOMPARE(fixture.Save(claude), Registry::SR_OK);

	Registry::Service chatGpt = fixture.Get("chatgpt");
	chatGpt.isEnabled = true;
	chatGpt.isDefault = true;
	QCOMPARE(fixture.Save(chatGpt), Registry::SR_OK);

	QVERIFY(fixture.Get("suno").isDefault);
	QVERIFY(!fixture.Get("claude").isDefault);
	QVERIFY(fixture.Get("chatgpt").isDefault);
}


void CExternalServiceTest::testSave_CustomServices()
{
	Fixture fixture;

	QCOMPARE(fixture.Save(CreateCustomService("Notes", "generation", "https://notes.test")), Registry::SR_OK);
	const QByteArray serviceId = fixture.savedId;
	QVERIFY(!serviceId.isEmpty());

	Registry::Service service = fixture.Get(serviceId);
	QVERIFY(service.isCustom);
	QCOMPARE(service.description.name, QString("Notes"));
	QCOMPARE(service.description.website, QString("https://notes.test"));
	QCOMPARE(service.description.workModes, QByteArrayList({WorkMode::s_manual}));

	QCOMPARE(fixture.Save(CreateCustomService("notes", "generation")), Registry::SR_NAME_EXISTS);
	QCOMPARE(fixture.Save(CreateCustomService("SUNO", "generation")), Registry::SR_NAME_EXISTS);
	QCOMPARE(fixture.Save(CreateCustomService("", "generation")), Registry::SR_INVALID_NAME);
	QCOMPARE(fixture.Save(CreateCustomService(QString(61, 'a'), "generation")), Registry::SR_INVALID_NAME);
	QCOMPARE(fixture.Save(CreateCustomService("Other", "unknown")), Registry::SR_UNKNOWN_CATEGORY);
	QCOMPARE(fixture.Save(CreateCustomService("Other", "generation", "javascript:alert(1)")), Registry::SR_INVALID_ENDPOINT);

	service.description.name = "Scores";
	service.description.categoryId = "assistant";
	QCOMPARE(fixture.Save(service), Registry::SR_OK);
	QCOMPARE(fixture.Get(serviceId).description.name, QString("Scores"));
	QCOMPARE(fixture.Get(serviceId).description.categoryId, QByteArray("generation"));

	QCOMPARE(fixture.registry->RemoveService(s_tenantA, serviceId), Registry::SR_OK);
	QVERIFY(fixture.Get(serviceId).description.id.isEmpty());

	for (int i = 0; i < CExternalServiceRegistryComp::MAX_CUSTOM_SERVICES; ++i){
		QCOMPARE(fixture.Save(CreateCustomService(QString("Service %1").arg(i), "generation")), Registry::SR_OK);
	}

	QCOMPARE(fixture.Save(CreateCustomService("One more", "generation")), Registry::SR_TOO_MANY_SERVICES);

	// The settings of a service of the catalog are only reset
	Registry::Service suno = fixture.Get("suno");
	suno.isEnabled = false;
	QCOMPARE(fixture.Save(suno), Registry::SR_OK);
	QCOMPARE(fixture.registry->RemoveService(s_tenantA, "suno"), Registry::SR_OK);
	QVERIFY(fixture.Get("suno").isEnabled);
}


void CExternalServiceTest::testSave_CustomEndpointsOnlyWhenAllowed()
{
	const QString endpoint = "https://server.test/v1/chat/completions";

	Fixture strict;
	Registry::Service own = strict.Direct("own");
	own.endpoint = endpoint;
	QCOMPARE(strict.Save(own, Registry::AKC_SET, s_apiKey), Registry::SR_INVALID_API_KEY);
	QCOMPARE(strict.Save(own), Registry::SR_INVALID_WORK_MODE);
	QCOMPARE(strict.Save(CreateCustomService("Server", "assistant", endpoint)), Registry::SR_OK);
	QCOMPARE(strict.Get(strict.savedId).description.workModes, QByteArrayList({WorkMode::s_manual}));

	Fixture open(true);
	Registry::Service server = CreateCustomService("Server", "assistant", endpoint);
	server.workMode = WorkMode::s_direct;
	server.model = "test-model";
	QCOMPARE(open.Save(server, Registry::AKC_SET, s_apiKey), Registry::SR_OK);

	Registry::Connection connection;
	QVERIFY(open.registry->GetConnection(s_tenantA, open.savedId, connection));
	QCOMPARE(connection.settings.endpoint, QUrl(endpoint));
	QCOMPARE(connection.presetId, QByteArray("openai-compatible"));
}


void CExternalServiceTest::testSave_UnreadableSettingsAreKept()
{
	Fixture fixture;
	QCOMPARE(fixture.Save(fixture.Direct("claude"), Registry::AKC_SET, s_apiKey), Registry::SR_OK);

	fixture.collection->isBroken = true;
	Registry::Services services;
	QVERIFY(!fixture.registry->GetServices(s_tenantA, services));
	QCOMPARE(fixture.Save(fixture.Get("suno")), Registry::SR_STORAGE_ERROR);
	QCOMPARE(fixture.registry->RemoveService(s_tenantA, "claude"), Registry::SR_STORAGE_ERROR);

	fixture.collection->isBroken = false;
	QVERIFY(fixture.Get("claude").hasApiKey);
}


void CExternalServiceTest::testTenantsAreIsolated()
{
	Fixture fixture;
	QCOMPARE(fixture.Save(fixture.Direct("claude"), Registry::AKC_SET, s_apiKey), Registry::SR_OK);
	QCOMPARE(fixture.Save(CreateCustomService("Notes", "generation")), Registry::SR_OK);

	QVERIFY(!fixture.Get("claude", s_tenantB).isEnabled);
	QVERIFY(!fixture.Get("claude", s_tenantB).hasApiKey);
	QVERIFY(fixture.Get(fixture.savedId, s_tenantB).description.id.isEmpty());
	QCOMPARE(fixture.registry->RemoveService(s_tenantB, fixture.savedId), Registry::SR_UNKNOWN_SERVICE);

	Registry::Connection connection;
	QVERIFY(!fixture.registry->GetConnection(s_tenantB, "claude", connection));
}


void CExternalServiceTest::testConnection_OnlyForEnabledDirectService()
{
	Fixture fixture;
	QCOMPARE(fixture.Save(fixture.Direct("claude"), Registry::AKC_SET, s_apiKey), Registry::SR_OK);

	Registry::Connection connection;
	QVERIFY(fixture.registry->GetConnection(s_tenantA, "claude", connection));
	QCOMPARE(connection.settings.endpoint, QUrl("https://api.anthropic.com/v1/messages"));
	QCOMPARE(connection.settings.authHeaderName, QByteArray("x-api-key"));

	QVERIFY(!fixture.registry->GetConnection(s_tenantA, "suno", connection));
	QVERIFY(!fixture.registry->GetConnection(s_tenantA, "chatgpt", connection));

	Registry::Service claude = fixture.Get("claude");
	claude.workMode = WorkMode::s_manual;
	QCOMPARE(fixture.Save(claude), Registry::SR_OK);
	QVERIFY(!fixture.registry->GetConnection(s_tenantA, "claude", connection));

	claude.workMode = WorkMode::s_direct;
	claude.isEnabled = false;
	QCOMPARE(fixture.Save(claude), Registry::SR_OK);
	QVERIFY(!fixture.registry->GetConnection(s_tenantA, "claude", connection));

	// A service without language model
	QCOMPARE(fixture.Save(fixture.Direct("converter", ""), Registry::AKC_SET, s_apiKey), Registry::SR_OK);
	QVERIFY(fixture.registry->GetConnection(s_tenantA, "converter", connection));
	QVERIFY(connection.presetId.isEmpty());
	QCOMPARE(connection.settings.endpoint, QUrl("https://converter.test/v1/jobs"));
	QCOMPARE(connection.settings.authHeaderName, QByteArray("x-api-key"));
}


void CExternalServiceTest::testConnection_RefusesPrivateNetwork()
{
	Fixture fixture(true);
	Registry::Service own = fixture.Direct("own");
	own.endpoint = "https://server.test/v1/chat/completions";
	QCOMPARE(fixture.Save(own, Registry::AKC_SET, s_apiKey), Registry::SR_OK);

	Registry::Connection connection;
	QVERIFY(fixture.registry->GetConnection(s_tenantA, "own", connection));

	// The name of the host can lead into the network of the server later
	fixture.registry->hostAddress = QHostAddress("192.168.0.10");
	QVERIFY(!fixture.registry->GetConnection(s_tenantA, "own", connection));

	QStringList models;
	QCOMPARE(fixture.registry->CheckConnection(s_tenantA, own, QByteArray(), models), Registry::CR_INVALID_ENDPOINT);
	QVERIFY(fixture.registry->requests.isEmpty());
}


void CExternalServiceTest::testCheck_ModelsAndRefusals()
{
	Fixture fixture;
	QStringList models;

	fixture.registry->body = R"({"data": [{"id": "gpt-test"}, {"id": "gpt-test"}, {"id": "whisper-1"}, {"id": "gpt-image"}, {"id": ""}]})";
	QCOMPARE(fixture.registry->CheckConnection(s_tenantA, fixture.Get("chatgpt"), s_apiKey, models), Registry::CR_CONNECTED);
	QCOMPARE(models, QStringList({"gpt-test"}));
	QCOMPARE(fixture.registry->requests.last().first, QUrl("https://api.openai.com/v1/models"));
	QCOMPARE(fixture.registry->requests.last().second, QByteArray("Authorization: Bearer ") + s_apiKey);

	QCOMPARE(fixture.registry->CheckConnection(s_tenantA, fixture.Get("claude"), s_apiKey, models), Registry::CR_CONNECTED);
	QCOMPARE(fixture.registry->requests.last().first, QUrl("https://api.anthropic.com/v1/models"));
	QCOMPARE(fixture.registry->requests.last().second, QByteArray("x-api-key: ") + s_apiKey);

	QCOMPARE(fixture.registry->CheckConnection(s_tenantA, fixture.Get("converter"), s_apiKey, models), Registry::CR_CONNECTED);
	QCOMPARE(fixture.registry->requests.last().first, QUrl("https://converter.test/v1/account"));
	QVERIFY(models.isEmpty());

	const int requestCount = fixture.registry->requests.size();
	QCOMPARE(fixture.registry->CheckConnection(s_tenantA, fixture.Get("claude"), QByteArray(), models), Registry::CR_API_KEY_NEEDED);
	QCOMPARE(fixture.registry->CheckConnection(s_tenantA, fixture.Get("claude"), "a\r\nb", models), Registry::CR_API_KEY_REFUSED);
	QCOMPARE(fixture.registry->CheckConnection(s_tenantA, fixture.Get("suno"), s_apiKey, models), Registry::CR_NOT_SUPPORTED);
	QCOMPARE(fixture.registry->CheckConnection(QByteArray(), fixture.Get("claude"), s_apiKey, models), Registry::CR_NOT_SUPPORTED);
	QCOMPARE(fixture.registry->requests.size(), requestCount);

	fixture.registry->httpStatus = 401;
	QCOMPARE(fixture.registry->CheckConnection(s_tenantA, fixture.Get("claude"), s_apiKey, models), Registry::CR_API_KEY_REFUSED);
	fixture.registry->httpStatus = 302;
	QCOMPARE(fixture.registry->CheckConnection(s_tenantA, fixture.Get("claude"), s_apiKey, models), Registry::CR_UNREACHABLE);
	fixture.registry->httpStatus = 0;
	QCOMPARE(fixture.registry->CheckConnection(s_tenantA, fixture.Get("claude"), s_apiKey, models), Registry::CR_UNREACHABLE);
	QVERIFY(models.isEmpty());
}


void CExternalServiceTest::testCheck_StoredKeyOnlyForStoredAddress()
{
	Fixture fixture(true);
	Registry::Service own = fixture.Direct("own");
	own.endpoint = "https://server.test/v1/chat/completions";
	QCOMPARE(fixture.Save(own, Registry::AKC_SET, s_apiKey), Registry::SR_OK);

	QStringList models;
	QCOMPARE(fixture.registry->CheckConnection(s_tenantA, own, QByteArray(), models), Registry::CR_CONNECTED);
	QCOMPARE(fixture.registry->requests.last().first, QUrl("https://server.test/v1/models"));

	own.endpoint = "https://attacker.test/v1/chat/completions";
	QCOMPARE(fixture.registry->CheckConnection(s_tenantA, own, QByteArray(), models), Registry::CR_API_KEY_NEEDED);
	QCOMPARE(fixture.registry->requests.size(), 1);
}


void CExternalServiceTest::testPublicAddresses()
{
	for (const char* address: {"93.184.216.34", "172.32.0.1", "2606:2800:220:1::1"}){
		QVERIFY2(CExternalServiceRegistryComp::IsPublicAddress(QHostAddress(QString(address))), address);
	}

	for (const char* address: {
				"0.0.0.0", "10.0.0.1", "100.64.0.1", "127.0.0.1", "169.254.169.254", "172.16.0.1", "192.168.1.1", "224.0.0.1",
				"255.255.255.255", "::", "::1", "::ffff:10.0.0.1", "64:ff9b::a00:1", "fc00::1", "fe80::1", "ff02::1", ""}){
		QVERIFY2(!CExternalServiceRegistryComp::IsPublicAddress(QHostAddress(QString(address))), address);
	}
}


void CExternalServiceTest::testController_PermissionsAndSecrets()
{
	ControllerFixture fixture;
	const QByteArrayList view = {"/ExternalServices/View"};
	const QByteArrayList edit = {"/ExternalServices/View", "/ExternalServices/Edit"};
	const QVariantMap claude = {
		{"id", "claude"}, {"workMode", "direct"}, {"isEnabled", true}, {"modelId", "test-model"}, {"apiKeyChange", "set"}, {"apiKey", QString(s_apiKey)}};
	QString errorMessage;

	QVERIFY(fixture.Send("ExternalServicesGet", {}, {}, errorMessage).isEmpty() || !errorMessage.isEmpty());
	QVERIFY(!errorMessage.isEmpty());
	fixture.Send("ExternalServicesGet", {}, view, errorMessage, QByteArray());
	QVERIFY(!errorMessage.isEmpty());

	for (const char* commandId: {"ExternalServiceSave", "ExternalServiceCheck", "ExternalServiceRemove"}){
		fixture.Send(commandId, claude, view, errorMessage);
		QVERIFY2(!errorMessage.isEmpty(), commandId);
	}

	QVERIFY(fixture.registry->requests.isEmpty());
	QVERIFY(!fixture.Get("claude").isEnabled);

	const QJsonObject saved = fixture.Send("ExternalServiceSave", claude, edit, errorMessage);
	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QVERIFY(!QJsonDocument(saved).toJson().contains(s_apiKey));
	QVERIFY(fixture.Get("claude").hasApiKey);

	const QByteArray answer = QJsonDocument(fixture.Send("ExternalServicesGet", {}, view, errorMessage)).toJson(QJsonDocument::Compact);
	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QVERIFY(answer.contains("\"Claude\""));
	QVERIFY(answer.contains("\"hasApiKey\":true"));
	QVERIFY(!answer.contains(s_apiKey));
	QVERIFY(!answer.contains(s_apiKey.toHex()));

	const QByteArray enabled = QJsonDocument(fixture.Send("ExternalServicesGet", {{"onlyEnabled", true}}, view, errorMessage)).toJson(QJsonDocument::Compact);
	QVERIFY(enabled.contains("\"claude\"") && enabled.contains("\"suno\"") && !enabled.contains("\"chatgpt\""));
}


void CExternalServiceTest::testController_ChangesOwnTenantOnly()
{
	ControllerFixture fixture;
	const QByteArrayList edit = {"/ExternalServices/Edit"};
	QString errorMessage;

	// A tenant in the input is not a field of the request
	fixture.Send("ExternalServiceSave", {{"id", "suno"}, {"tenantId", QString(s_tenantA)}, {"workMode", "manual"}, {"isEnabled", false}}, edit, errorMessage, s_tenantB);
	QVERIFY(fixture.Get("suno", s_tenantA).isEnabled);

	fixture.Send("ExternalServiceSave", {{"id", "suno"}, {"workMode", "manual"}, {"isEnabled", false}}, edit, errorMessage, s_tenantB);
	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QVERIFY(!fixture.Get("suno", s_tenantB).isEnabled);
	QVERIFY(fixture.Get("suno", s_tenantA).isEnabled);

	const QByteArray refused = QJsonDocument(fixture.Send("ExternalServiceSave", {{"id", "suno"}, {"workMode", "direct"}}, edit, errorMessage, s_tenantB)).toJson(QJsonDocument::Compact);
	QVERIFY(refused.contains("\"invalidWorkMode\""));
}


I_ADD_TEST(CExternalServiceTest);


