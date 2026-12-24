// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CConnectionSettingsTest.h"


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QUrl>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TModelCompWrap.h>
#include <icomp/TSimComponentWrap.h>
#include <imod/CSingleModelObserverBase.h>
#include <imod/IModel.h>
#include <iprm/CEnableableParam.h>
#include <iprm/CTextParam.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>
#include <istd/CChangeNotifier.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtcom/CScriptedServerConnectionInterfaceComp.h>
#include <imtcom/CServerConnectionInterfaceParam.h>
#include <imtdb/CDatabaseAccessSettings.h>
#include <imtdb/CScriptedDatabaseAccessSettingsComp.h>
#include <imtsettings/IScriptedSettings.h>


namespace
{


typedef imtcom::IServerConnectionInterface Connection;


/**
	Settings with the groups Server and Database of the connections, as ScriptedSettings gives them: a group is an
	object of the values, a parameter of a group its value; the values are kept as given (the schema is not run).
*/
class CTestConnectionSettingsComp:
			public icomp::CComponentBase,
			virtual public imtsettings::IScriptedSettings
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestConnectionSettingsComp);
		I_REGISTER_INTERFACE(imtsettings::IScriptedSettings);
		I_REGISTER_INTERFACE(istd::IChangeable);
	I_END_COMPONENT;

	// reimplemented (imtsettings::IScriptedSettings)
	virtual QJsonValue GetValue(const QByteArray& path) const override
	{
		const QList<QByteArray> ids = path.split('/');
		if (!isAvailable || !values.contains(QString::fromUtf8(ids.first())) || (ids.size() > 2)){
			return QJsonValue(QJsonValue::Undefined);
		}

		const QJsonValue group = values.value(QString::fromUtf8(ids.first()));

		return (ids.size() == 1) ? group : group.toObject().value(QString::fromUtf8(ids.last()));
	}

	virtual bool SetValue(const QByteArray& path, const QJsonValue& value, QString* /*errorMessagePtr*/ = nullptr) override
	{
		const QList<QByteArray> ids = path.split('/');
		if (!isAvailable || isRefusing || (ids.size() != 2) || GetValue(path).isUndefined()){
			return false;
		}

		++setCount;

		Change(ids.first(), ids.last(), value);

		return true;
	}

	virtual QJsonObject GetParameterInfo(const QByteArray& /*path*/) const override
	{
		return QJsonObject();
	}

	virtual QString GetDataLocation() const override
	{
		return QString();
	}

	/// A change of the settings file, e.g. by Agentino or by a text editor: notified
	void Change(const QByteArray& groupId, const QByteArray& id, const QJsonValue& value)
	{
		istd::CChangeNotifier notifier(this);

		QJsonObject group = values.value(QString::fromUtf8(groupId)).toObject();
		group.insert(QString::fromUtf8(id), value);
		values.insert(QString::fromUtf8(groupId), group);
	}

	bool isAvailable = true;
	bool isRefusing = false;
	int setCount = 0;
	QJsonObject values = QJsonObject{
				{"Server", QJsonObject{{"Host", "srv"}, {"HttpPort", 9000}, {"WebSocketPort", 9001}}},
				{"Database", QJsonObject{{"Host", "db"}, {"Port", 5433}, {"DatabaseName", "puma"}, {"UserName", "user"}}}};
};


/// The password, e.g. a secret of the secret store
class CTestTextComp:
			public icomp::CComponentBase,
			public iprm::CTextParam
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestTextComp);
		I_REGISTER_INTERFACE(iprm::ITextParam);
		I_REGISTER_INTERFACE(istd::IChangeable);
	I_END_COMPONENT;
};


/// The external SSL configuration being enabled
class CTestEnableableComp:
			public icomp::CComponentBase,
			public iprm::CEnableableParam
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestEnableableComp);
		I_REGISTER_INTERFACE(iprm::IEnableableParam);
		I_REGISTER_INTERFACE(istd::IChangeable);
	I_END_COMPONENT;
};


class CChangeCounter: public imod::CSingleModelObserverBase
{
public:
	int count = 0;

protected:
	// reimplemented (imod::CSingleModelObserverBase)
	virtual void OnUpdate(const istd::IChangeable::ChangeSet& /*changeSet*/) override
	{
		++count;
	}
};


/// Ends a simulated component while its wrapper is whole (see Tests/ScriptedSettingsTest)
class CComponentEnd
{
public:
	explicit CComponentEnd(icomp::IComponent& component)
		:m_component(component)
	{
	}

	~CComponentEnd()
	{
		m_component.SetComponentContext(icomp::IComponentContextSharedPtr(), nullptr, false);
	}

private:
	icomp::IComponent& m_component;
};


typedef icomp::TSimSharedComponentPtr<icomp::TModelCompWrap<CTestConnectionSettingsComp>> SettingsPtr;
typedef icomp::TSimSharedComponentPtr<icomp::TModelCompWrap<imtcom::CScriptedServerConnectionInterfaceComp>> ServerPtr;
typedef icomp::TSimSharedComponentPtr<icomp::TModelCompWrap<imtdb::CScriptedDatabaseAccessSettingsComp>> DatabasePtr;
typedef icomp::TSimSharedComponentPtr<CTestTextComp> TextPtr;
typedef icomp::TSimSharedComponentPtr<CTestEnableableComp> EnableablePtr;


ServerPtr CreateServer(SettingsPtr& settingsPtr, bool withWebSocket = true, EnableablePtr* sslPtr = nullptr)
{
	ServerPtr retVal;
	retVal->SetRef("Settings", settingsPtr);
	retVal->SetIdAttr("Path", QByteArrayLiteral("Server"));
	retVal->SetIntAttr("DefaultHttpPort", 7788);
	if (withWebSocket){
		retVal->SetIntAttr("DefaultWebSocketPort", 8788);
	}

	if (sslPtr != nullptr){
		retVal->SetRef("ExternalEnableSSL", *sslPtr);
	}

	retVal->InitComponent();

	return retVal;
}


DatabasePtr CreateDatabase(SettingsPtr& settingsPtr, TextPtr* passwordPtr = nullptr)
{
	DatabasePtr retVal;
	retVal->SetRef("Settings", settingsPtr);
	retVal->SetIdAttr("Path", QByteArrayLiteral("Database"));
	retVal->SetIdAttr("HostName", QByteArrayLiteral("localhost"));
	retVal->SetIntAttr("Port", 5432);
	retVal->SetIdAttr("DbName", QByteArrayLiteral("postgres"));
	retVal->SetIdAttr("UserName", QByteArrayLiteral("postgres"));
	retVal->SetIdAttr("DbPath", QByteArrayLiteral("C:/Data/puma.sqlite"));
	retVal->SetBoolAttr("UseSSL", false);
	if (passwordPtr != nullptr){
		retVal->SetRef("PasswordParam", *passwordPtr);
	}

	retVal->InitComponent();

	return retVal;
}


QByteArray Write(iser::ISerializable& object)
{
	iser::CMemoryWriteArchive archive;
	if (!object.Serialize(archive)){
		return QByteArray();
	}

	return QByteArray(static_cast<const char*>(archive.GetBuffer()), archive.GetBufferSize());
}


bool Read(iser::ISerializable& object, const QByteArray& data)
{
	iser::CMemoryReadArchive archive(data.constData(), data.size());

	return object.Serialize(archive);
}


} // namespace


void CConnectionSettingsTest::testServer_ReadAndWrite()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	ServerPtr serverPtr = CreateServer(settingsPtr);
	CComponentEnd serverEnd(*serverPtr);

	QCOMPARE(serverPtr->GetHost(), QStringLiteral("srv"));
	QCOMPARE(serverPtr->GetPort(Connection::PT_HTTP), 9000);
	QCOMPARE(serverPtr->GetPort(Connection::PT_WEBSOCKET), 9001);

	QUrl url;
	QVERIFY(serverPtr->GetUrl(Connection::PT_HTTP, url));
	QCOMPARE(url.host(), QStringLiteral("srv"));
	QCOMPARE(url.port(), 9000);

	// The host and the ports are written to the settings and taken from their notification
	serverPtr->SetPort(Connection::PT_HTTP, 9100);
	QCOMPARE(settingsPtr->GetValue("Server/HttpPort").toInt(), 9100);
	QCOMPARE(serverPtr->GetPort(Connection::PT_HTTP), 9100);

	serverPtr->SetHost(QStringLiteral("other"));
	QCOMPARE(settingsPtr->GetValue("Server/Host").toString(), QStringLiteral("other"));
	QCOMPARE(serverPtr->GetHost(), QStringLiteral("other"));
	QCOMPARE(settingsPtr->setCount, 2);

	// Refused by the settings: the value stays
	settingsPtr->isRefusing = true;
	serverPtr->SetPort(Connection::PT_WEBSOCKET, 9200);
	QCOMPARE(serverPtr->GetPort(Connection::PT_WEBSOCKET), 9001);
	settingsPtr->isRefusing = false;

	// The paths are kept in memory, the port of a protocol not supported is not set
	serverPtr->SetPath(Connection::PT_HTTP, QStringLiteral("/api"));
	QCOMPARE(serverPtr->GetPath(Connection::PT_HTTP), QStringLiteral("/api"));
	serverPtr->SetPort(Connection::PT_GRPC, 50101);
	QVERIFY(!serverPtr->GetSupportedProtocols().contains(Connection::PT_GRPC));
	QCOMPARE(settingsPtr->setCount, 2);
}


void CConnectionSettingsTest::testServer_ProtocolsOfTheAttributes()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	ServerPtr serverPtr = CreateServer(settingsPtr, false);
	CComponentEnd serverEnd(*serverPtr);

	// Without DefaultWebSocketPort no WebSocket, whatever the settings hold
	const Connection::ProtocolTypes protocols = serverPtr->GetSupportedProtocols();
	QVERIFY(protocols.contains(Connection::PT_HTTP));
	QVERIFY(!protocols.contains(Connection::PT_WEBSOCKET));

	serverPtr->SetPort(Connection::PT_WEBSOCKET, 9200);
	QCOMPARE(settingsPtr->setCount, 0);
	QCOMPARE(settingsPtr->GetValue("Server/WebSocketPort").toInt(), 9001);
}


void CConnectionSettingsTest::testServer_WithoutSettings()
{
	SettingsPtr settingsPtr;
	settingsPtr->isAvailable = false;
	settingsPtr->InitComponent();
	ServerPtr serverPtr = CreateServer(settingsPtr);
	CComponentEnd serverEnd(*serverPtr);

	// The attributes
	QCOMPARE(serverPtr->GetHost(), QStringLiteral("localhost"));
	QCOMPARE(serverPtr->GetPort(Connection::PT_HTTP), 7788);
	QCOMPARE(serverPtr->GetPort(Connection::PT_WEBSOCKET), 8788);

	serverPtr->SetPort(Connection::PT_HTTP, 9100);
	QCOMPARE(serverPtr->GetPort(Connection::PT_HTTP), 7788);

	// The settings becoming available
	settingsPtr->isAvailable = true;
	settingsPtr->Change("Server", "Host", QStringLiteral("srv"));
	QCOMPARE(serverPtr->GetPort(Connection::PT_HTTP), 9000);
}


void CConnectionSettingsTest::testServer_SettingsReadAtTheirFirstUse()
{
	// As ScriptedSettings before there is a QCoreApplication: not available when the adapter is created, then read
	// at the first use without a notification
	SettingsPtr settingsPtr;
	settingsPtr->isAvailable = false;
	settingsPtr->InitComponent();
	ServerPtr serverPtr = CreateServer(settingsPtr);
	CComponentEnd serverEnd(*serverPtr);

	imod::IModel* modelPtr = dynamic_cast<imod::IModel*>(serverPtr.get());
	QVERIFY(modelPtr != nullptr);

	CChangeCounter counter;
	modelPtr->AttachObserver(&counter);
	counter.count = 0;

	settingsPtr->isAvailable = true;
	QCOMPARE(serverPtr->GetPort(Connection::PT_HTTP), 9000);
	QCOMPARE(serverPtr->GetPort(Connection::PT_WEBSOCKET), 9001);
	QCOMPARE(serverPtr->GetHost(), QStringLiteral("srv"));

	QUrl url;
	QVERIFY(serverPtr->GetUrl(Connection::PT_HTTP, url));
	QCOMPARE(url.port(), 9000);

	// The values were not used before: no notification
	QCOMPARE(counter.count, 0);

	// Then the changes are notified
	settingsPtr->Change("Server", "HttpPort", 9100);
	QCOMPARE(counter.count, 1);
	QCOMPARE(serverPtr->GetPort(Connection::PT_HTTP), 9100);

	modelPtr->DetachObserver(&counter);
}


void CConnectionSettingsTest::testServer_OnlyItsChangeIsNotified()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	ServerPtr serverPtr = CreateServer(settingsPtr);
	CComponentEnd serverEnd(*serverPtr);

	imod::IModel* modelPtr = dynamic_cast<imod::IModel*>(serverPtr.get());
	QVERIFY(modelPtr != nullptr);

	// ACF calls OnUpdate of a new observer once
	CChangeCounter counter;
	QVERIFY(modelPtr->AttachObserver(&counter));
	QCOMPARE(counter.count, 1);
	counter.count = 0;

	// The database: not the server
	settingsPtr->Change("Database", "Port", 5434);
	QCOMPARE(counter.count, 0);

	// The port changed in the settings file, e.g. by Agentino: the server listens on the new one
	settingsPtr->Change("Server", "HttpPort", 9100);
	QCOMPARE(counter.count, 1);
	QCOMPARE(serverPtr->GetPort(Connection::PT_HTTP), 9100);

	// The same value again
	settingsPtr->Change("Server", "HttpPort", 9100);
	QCOMPARE(counter.count, 1);

	serverPtr->SetPort(Connection::PT_WEBSOCKET, 9101);
	QCOMPARE(counter.count, 2);

	serverPtr->SetPath(Connection::PT_HTTP, QStringLiteral("/api"));
	QCOMPARE(counter.count, 3);

	modelPtr->DetachObserver(&counter);
}


void CConnectionSettingsTest::testServer_SecureWithExternalSsl()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	EnableablePtr sslPtr;
	sslPtr->InitComponent();
	ServerPtr serverPtr = CreateServer(settingsPtr, true, &sslPtr);
	CComponentEnd serverEnd(*serverPtr);

	sslPtr->SetEnabled(false);
	QVERIFY((serverPtr->GetConnectionFlags() & Connection::CF_SECURE) == 0);

	sslPtr->SetEnabled(true);
	QVERIFY((serverPtr->GetConnectionFlags() & Connection::CF_SECURE) != 0);

	QUrl url;
	QVERIFY(serverPtr->GetUrl(Connection::PT_HTTP, url));
	QCOMPARE(url.scheme(), QStringLiteral("https"));

	// The copy has the flags given (the wrapper of the component clones the component, CloneMe of the adapter is called directly)
	istd::IChangeableUniquePtr clonePtr = serverPtr->imtcom::CScriptedServerConnectionInterfaceComp::CloneMe();
	const Connection* copyPtr = dynamic_cast<const Connection*>(clonePtr.get());
	QVERIFY(copyPtr != nullptr);
	QVERIFY((copyPtr->GetConnectionFlags() & Connection::CF_SECURE) != 0);
}


void CConnectionSettingsTest::testServer_SerializedAsServerConnectionInterfaceParam()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	ServerPtr serverPtr = CreateServer(settingsPtr);
	CComponentEnd serverEnd(*serverPtr);

	// An older version reads it as ServerConnectionInterfaceParam
	imtcom::CServerConnectionInterfaceParam legacy;
	legacy.RegisterProtocol(Connection::PT_HTTP);
	legacy.RegisterProtocol(Connection::PT_WEBSOCKET);
	QVERIFY(Read(legacy, Write(*serverPtr)));
	QCOMPARE(legacy.GetHost(), QStringLiteral("srv"));
	QCOMPARE(legacy.GetPort(Connection::PT_HTTP), 9000);
	QCOMPARE(legacy.GetPort(Connection::PT_WEBSOCKET), 9001);

	// Values read from such a file are ignored: the settings file holds them
	legacy.SetHost(QStringLiteral("old"));
	legacy.SetPort(Connection::PT_HTTP, 1);
	QVERIFY(Read(*serverPtr, Write(legacy)));
	QCOMPARE(serverPtr->GetHost(), QStringLiteral("srv"));
	QCOMPARE(serverPtr->GetPort(Connection::PT_HTTP), 9000);
	QCOMPARE(settingsPtr->setCount, 0);
}


void CConnectionSettingsTest::testServer_CopyFrom()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	ServerPtr serverPtr = CreateServer(settingsPtr);
	CComponentEnd serverEnd(*serverPtr);

	imtcom::CServerConnectionInterfaceParam source;
	source.RegisterProtocol(Connection::PT_HTTP);
	source.RegisterProtocol(Connection::PT_WEBSOCKET);
	source.SetHost(QStringLiteral("copy"));
	source.SetPort(Connection::PT_HTTP, 9300);
	source.SetPort(Connection::PT_WEBSOCKET, 9301);
	source.SetPath(Connection::PT_HTTP, QStringLiteral("/api"));

	QVERIFY(!serverPtr->IsEqual(source));
	QVERIFY(serverPtr->CopyFrom(source));
	QCOMPARE(settingsPtr->GetValue("Server/Host").toString(), QStringLiteral("copy"));
	QCOMPARE(settingsPtr->GetValue("Server/HttpPort").toInt(), 9300);
	QCOMPARE(settingsPtr->GetValue("Server/WebSocketPort").toInt(), 9301);
	QCOMPARE(serverPtr->GetPath(Connection::PT_HTTP), QStringLiteral("/api"));
	QVERIFY(serverPtr->IsEqual(source));

	// The copy of the adapter has the values of the settings
	istd::IChangeableUniquePtr clonePtr = serverPtr->imtcom::CScriptedServerConnectionInterfaceComp::CloneMe();
	QVERIFY(clonePtr.IsValid());
	QVERIFY(clonePtr->IsEqual(source));

	// Refused by the settings (TModelCompWrap would copy by the archive then, CopyFrom of the adapter is called directly)
	settingsPtr->isRefusing = true;
	source.SetPort(Connection::PT_HTTP, 9400);
	QVERIFY(!serverPtr->imtcom::CScriptedServerConnectionInterfaceComp::CopyFrom(source));
	QCOMPARE(serverPtr->GetPort(Connection::PT_HTTP), 9300);
}


void CConnectionSettingsTest::testDatabase_ReadAndWrite()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	TextPtr passwordPtr;
	passwordPtr->InitComponent();
	DatabasePtr databasePtr = CreateDatabase(settingsPtr, &passwordPtr);
	CComponentEnd databaseEnd(*databasePtr);

	QCOMPARE(databasePtr->GetHost(), QStringLiteral("db"));
	QCOMPARE(databasePtr->GetPort(), 5433);
	QCOMPARE(databasePtr->GetDatabaseName(), QStringLiteral("puma"));
	QCOMPARE(databasePtr->GetUserName(), QStringLiteral("user"));

	// Not settings: of the attributes
	QCOMPARE(databasePtr->GetDatabasePath(), QStringLiteral("C:/Data/puma.sqlite"));
	QVERIFY((databasePtr->GetConnectionFlags() & imtdb::IDatabaseLoginSettings::COF_SSL) == 0);

	databasePtr->SetPort(5434);
	databasePtr->SetDatabaseName(QStringLiteral("puma_test"));
	databasePtr->SetHost(QStringLiteral("db2"));
	databasePtr->SetUserName(QStringLiteral("admin"));
	QCOMPARE(settingsPtr->GetValue("Database/Port").toInt(), 5434);
	QCOMPARE(settingsPtr->GetValue("Database/DatabaseName").toString(), QStringLiteral("puma_test"));
	QCOMPARE(databasePtr->GetPort(), 5434);
	QCOMPARE(databasePtr->GetDatabaseName(), QStringLiteral("puma_test"));
	QCOMPARE(databasePtr->GetHost(), QStringLiteral("db2"));
	QCOMPARE(databasePtr->GetUserName(), QStringLiteral("admin"));
	QCOMPARE(settingsPtr->setCount, 4);

	// The password is of PasswordParam
	databasePtr->SetPassword(QStringLiteral("secret"));
	QCOMPARE(passwordPtr->GetText(), QStringLiteral("secret"));
	QCOMPARE(databasePtr->GetPassword(), QStringLiteral("secret"));
	QCOMPARE(settingsPtr->setCount, 4);
}


void CConnectionSettingsTest::testDatabase_WithoutSettings()
{
	SettingsPtr settingsPtr;
	settingsPtr->isAvailable = false;
	settingsPtr->InitComponent();
	DatabasePtr databasePtr = CreateDatabase(settingsPtr);
	CComponentEnd databaseEnd(*databasePtr);

	QCOMPARE(databasePtr->GetHost(), QStringLiteral("localhost"));
	QCOMPARE(databasePtr->GetPort(), 5432);
	QCOMPARE(databasePtr->GetDatabaseName(), QStringLiteral("postgres"));
	QCOMPARE(databasePtr->GetUserName(), QStringLiteral("postgres"));

	// Without PasswordParam there is no password
	databasePtr->SetPassword(QStringLiteral("secret"));
	QVERIFY(databasePtr->GetPassword().isEmpty());
}


void CConnectionSettingsTest::testDatabase_SettingsReadAtTheirFirstUse()
{
	SettingsPtr settingsPtr;
	settingsPtr->isAvailable = false;
	settingsPtr->InitComponent();
	DatabasePtr databasePtr = CreateDatabase(settingsPtr);
	CComponentEnd databaseEnd(*databasePtr);

	settingsPtr->isAvailable = true;
	QCOMPARE(databasePtr->GetDatabaseName(), QStringLiteral("puma"));
	QCOMPARE(databasePtr->GetHost(), QStringLiteral("db"));
	QCOMPARE(databasePtr->GetPort(), 5433);
	QCOMPARE(databasePtr->GetUserName(), QStringLiteral("user"));
}


void CConnectionSettingsTest::testDatabase_OnlyItsChangeIsNotified()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	TextPtr passwordPtr;
	passwordPtr->InitComponent();
	DatabasePtr databasePtr = CreateDatabase(settingsPtr, &passwordPtr);
	CComponentEnd databaseEnd(*databasePtr);

	imod::IModel* modelPtr = dynamic_cast<imod::IModel*>(databasePtr.get());
	QVERIFY(modelPtr != nullptr);

	// ACF calls OnUpdate of a new observer once
	CChangeCounter counter;
	QVERIFY(modelPtr->AttachObserver(&counter));
	QCOMPARE(counter.count, 1);
	counter.count = 0;

	// The server or another parameter: the database is not connected again
	settingsPtr->Change("Server", "HttpPort", 9100);
	settingsPtr->Change("Sessions", "SessionLifetime", 600);
	QCOMPARE(counter.count, 0);

	settingsPtr->Change("Database", "DatabaseName", QStringLiteral("other"));
	QCOMPARE(counter.count, 1);
	QCOMPARE(databasePtr->GetDatabaseName(), QStringLiteral("other"));

	databasePtr->SetPassword(QStringLiteral("secret"));
	QCOMPARE(counter.count, 2);
	databasePtr->SetPassword(QStringLiteral("secret"));
	QCOMPARE(counter.count, 2);

	modelPtr->DetachObserver(&counter);
}


void CConnectionSettingsTest::testDatabase_SerializedWithoutPassword()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	TextPtr passwordPtr;
	passwordPtr->InitComponent();
	passwordPtr->SetText(QStringLiteral("secret"));
	DatabasePtr databasePtr = CreateDatabase(settingsPtr, &passwordPtr);
	CComponentEnd databaseEnd(*databasePtr);

	// An older version reads it as CDatabaseAccessSettings, without the password
	imtdb::CDatabaseAccessSettings legacy;
	QVERIFY(Read(legacy, Write(*databasePtr)));
	QCOMPARE(legacy.GetHost(), QStringLiteral("db"));
	QCOMPARE(legacy.GetPort(), 5433);
	QCOMPARE(legacy.GetDatabaseName(), QStringLiteral("puma"));
	QCOMPARE(legacy.GetUserName(), QStringLiteral("user"));
	QVERIFY(legacy.GetPassword().isEmpty());

	// Values read from an old file are ignored; its password does not replace the one of PasswordParam
	legacy.SetHost(QStringLiteral("old"));
	legacy.SetPassword(QStringLiteral("old password"));
	const QByteArray oldFile = Write(legacy);
	QVERIFY(Read(*databasePtr, oldFile));
	QCOMPARE(databasePtr->GetHost(), QStringLiteral("db"));
	QCOMPARE(passwordPtr->GetText(), QStringLiteral("secret"));
	QCOMPARE(settingsPtr->setCount, 0);

	// Without a password there, it is taken over
	passwordPtr->SetText(QString());
	QVERIFY(Read(*databasePtr, oldFile));
	QCOMPARE(passwordPtr->GetText(), QStringLiteral("old password"));
}


void CConnectionSettingsTest::testDatabase_CopyFrom()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	TextPtr passwordPtr;
	passwordPtr->InitComponent();
	passwordPtr->SetText(QStringLiteral("secret"));
	DatabasePtr databasePtr = CreateDatabase(settingsPtr, &passwordPtr);
	CComponentEnd databaseEnd(*databasePtr);

	imtdb::CDatabaseAccessSettings source;
	source.SetHost(QStringLiteral("copy"));
	source.SetPort(5435);
	source.SetDatabaseName(QStringLiteral("copied"));
	source.SetUserName(QStringLiteral("user"));

	// Only the changed values are written; an empty password keeps the current one
	QVERIFY(databasePtr->CopyFrom(source));
	QCOMPARE(settingsPtr->setCount, 3);
	QCOMPARE(databasePtr->GetHost(), QStringLiteral("copy"));
	QCOMPARE(databasePtr->GetPort(), 5435);
	QCOMPARE(databasePtr->GetDatabaseName(), QStringLiteral("copied"));
	QCOMPARE(passwordPtr->GetText(), QStringLiteral("secret"));
	QVERIFY(!databasePtr->IsEqual(source));

	source.SetPassword(QStringLiteral("new"));
	QVERIFY(databasePtr->CopyFrom(source));
	QCOMPARE(passwordPtr->GetText(), QStringLiteral("new"));
	QVERIFY(databasePtr->IsEqual(source));

	// The copy of the adapter, with the path of the database file
	istd::IChangeableUniquePtr clonePtr = databasePtr->imtdb::CScriptedDatabaseAccessSettingsComp::CloneMe();
	const imtdb::IDatabaseLoginSettings* copyPtr = dynamic_cast<const imtdb::IDatabaseLoginSettings*>(clonePtr.get());
	QVERIFY(copyPtr != nullptr);
	QCOMPARE(copyPtr->GetHost(), QStringLiteral("copy"));
	QCOMPARE(copyPtr->GetPassword(), QStringLiteral("new"));
	QCOMPARE(copyPtr->GetDatabasePath(), QStringLiteral("C:/Data/puma.sqlite"));
}


I_ADD_TEST(CConnectionSettingsTest);


