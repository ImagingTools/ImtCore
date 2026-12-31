// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CServerSettingsTest.h"


// std includes
#include <atomic>
#include <thread>

// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QThread>
#include <QtCore/QTranslator>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <imod/CSingleModelObserverBase.h>
#include <iprm/CComposedParamsSetComp.h>
#include <iprm/COptionsManager.h>
#include <iprm/ITextParam.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>
#include <iqt/ITranslationManager.h>
#include <itest/CStandardTestExecutor.h>

// ACF-Solutions includes
#include <imeas/CNumericConstraintsComp.h>

// ImtCore includes
#include <imtauth/CSettingsAuditComp.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/SecurityAudit.h>
#include <imtbase/CTextStoredNumericParamComp.h>
#include <imtbase/CThreadSafeTextParamComp.h>
#include <imtcom/CServerConnectionInterfaceParam.h>
#include <imtcrypt/CSecretParamComp.h>
#include <imtcrypt/ISecretStore.h>
#include <imtgql/CGqlContext.h>
#include <imthttp/Test/TSimModelComponentPtr.h>
#include <imtserverapp/CConstrainedIntegerParamRepresentationControllerComp.h>
#include <imtserverapp/CParamSetRepresentationControllerComp.h>
#include <imtserverapp/CSecretParamRepresentationControllerComp.h>
#include <imtserverapp/CServerConnectionParamRepresentationControllerComp.h>
#include <imtserverapp/CTextParamRepresentationControllerComp.h>
#include <imtservergql/CServerSettingsControllerComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ServerSettings.h>


namespace
{


typedef imtcom::IServerConnectionInterface Connection;


imtcom::CServerConnectionInterfaceParam CreateConnection(bool isSinglePort, int httpPort, int webSocketPort)
{
	imtcom::CServerConnectionInterfaceParam retVal;
	retVal.SetSinglePort(isSinglePort);
	retVal.RegisterProtocol(Connection::PT_HTTP);
	retVal.RegisterProtocol(Connection::PT_WEBSOCKET);
	retVal.SetHost("localhost");
	retVal.SetPort(Connection::PT_HTTP, httpPort);
	retVal.SetPort(Connection::PT_WEBSOCKET, webSocketPort);

	return retVal;
}


/** Opens what the server uses to fill the page. */
class CConnectionRepresentationComp: public imtserverapp::CServerConnectionParamRepresentationControllerComp
{
public:
	using imtserverapp::CServerConnectionParamRepresentationControllerComp::GetSdlRepresentationFromDataModel;
};


static const QString s_secret = QStringLiteral("SmtpSecret-4711");


class CUser: public imtauth::CUserInfo
{
public:
	explicit CUser(bool isAdmin = false)
		:m_isAdmin(isAdmin)
	{
	}

	virtual bool IsAdmin() const override
	{
		return m_isAdmin;
	}

	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override
	{
		istd::IChangeableUniquePtr clonePtr(new CUser(m_isAdmin));
		if (clonePtr->CopyFrom(*this, mode)){
			return clonePtr;
		}

		return nullptr;
	}

private:
	bool m_isAdmin = false;
};


class CRecordingAuditLogComp:
			public icomp::CComponentBase,
			virtual public imtauth::ISecurityAuditLog
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CRecordingAuditLogComp);
		I_REGISTER_INTERFACE(imtauth::ISecurityAuditLog);
	I_END_COMPONENT;

	virtual void ReportSecurityEvent(const Event& event) const override
	{
		m_events.append(event);
	}

	mutable QList<Event> m_events;
};


/// Store that has the secret but refuses to change it, e.g. a vault that is read-only for the server
class CReadOnlySecretStoreComp:
			public icomp::CComponentBase,
			virtual public imtcrypt::ISecretStore
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CReadOnlySecretStoreComp);
		I_REGISTER_INTERFACE(imtcrypt::ISecretStore);
	I_END_COMPONENT;

	virtual ReadResult GetSecret(const QByteArray& /*name*/, QByteArray& secret) const override
	{
		secret = s_secret.toUtf8();

		return RR_FOUND;
	}

	virtual bool SetSecret(const QByteArray& /*name*/, const QByteArray& /*secret*/) override
	{
		return false;
	}

	virtual bool AddSecret(const QByteArray& /*name*/, const QByteArray& /*secret*/) override
	{
		return false;
	}

	virtual bool RemoveSecret(const QByteArray& /*name*/) override
	{
		return false;
	}

	virtual QByteArrayList GetSecretNames(bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return QByteArrayList() << "smtp/password";
	}
};


/// Translates the texts of the server settings to "de_DE" by a prefix "de: ", the names of the parameters stay
class CPrefixTranslator: public QTranslator
{
public:
	virtual QString translate(const char* context, const char* sourceText, const char* /*disambiguation*/ = nullptr, int /*n*/ = -1) const override
	{
		const QByteArray contextId(context);
		if ((contextId == "SettingsValidation") || (contextId == "CServerSettingsControllerComp")){
			return QStringLiteral("de: ") + QString::fromUtf8(sourceText);
		}

		return QString();
	}

	virtual bool isEmpty() const override
	{
		return false;
	}
};


class CTestTranslationManagerComp:
			public icomp::CComponentBase,
			virtual public iqt::ITranslationManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestTranslationManagerComp);
		I_REGISTER_INTERFACE(iqt::ITranslationManager);
	I_END_COMPONENT;

	CTestTranslationManagerComp()
	{
		m_languages.InsertOption(QStringLiteral("Deutsch"), "de_DE");
	}

	virtual const iprm::IOptionsList& GetLanguagesInfo() const override
	{
		return m_languages;
	}

	virtual int GetCurrentLanguageIndex() const override
	{
		return 0;
	}

	virtual const QTranslator* GetLanguageTranslator(int languageIndex) const override
	{
		return (languageIndex == 0) ? &m_translator : nullptr;
	}

	virtual const ITranslationManager* GetSlaveTranslationManager() const override
	{
		return nullptr;
	}

	virtual void SwitchLanguage(int /*languageIndex*/) override
	{
	}

	virtual void SetSystemLanguage() override
	{
	}

private:
	iprm::COptionsManager m_languages;
	CPrefixTranslator m_translator;
};


/// Counts the notifications of a model and remembers the thread of the last one
class CUpdateCounter: public imod::CSingleModelObserverBase
{
public:
	int count = 0;
	QThread* threadPtr = nullptr;

protected:
	virtual void OnUpdate(const istd::IChangeable::ChangeSet& /*changeSet*/) override
	{
		++count;
		threadPtr = QThread::currentThread();
	}
};


typedef TSimModelComponentPtr<iprm::CComposedParamsSetComp> ParamsSetPtr;


void AddParameter(ParamsSetPtr& paramsSet, icomp::IComponentSharedPtr parameterPtr, const QByteArray& id, const QString& name)
{
	paramsSet->InsertMultiRef("Parameters", parameterPtr);
	paramsSet->InsertMultiAttr("ParametersId", id);
	paramsSet->InsertMultiAttr("ParametersName", name);
	paramsSet->InsertMultiAttr("ParametersDescription", QString());
}


/**
	Settings of a server with two sections:
	- SMTP (Smtp): Host (text), Password (secret)
	- Sessions: Note (text), Session lifetime (whole number 60...86400)
*/
struct CFixture
{
	TSimModelComponentPtr<imtbase::CThreadSafeTextParamComp> host;
	icomp::TSimSharedComponentPtr<CReadOnlySecretStoreComp> secretStore;
	TSimModelComponentPtr<imtcrypt::CSecretParamComp> password;
	TSimModelComponentPtr<imtbase::CThreadSafeTextParamComp> note;
	icomp::TSimSharedComponentPtr<imeas::CNumericConstraintsComp> lifetimeConstraints;
	TSimModelComponentPtr<imtbase::CTextStoredNumericParamComp> lifetime;
	ParamsSetPtr smtp;
	ParamsSetPtr sessions;
	ParamsSetPtr settings;

	icomp::TSimSharedComponentPtr<imtserverapp::CTextParamRepresentationControllerComp> textController;
	icomp::TSimSharedComponentPtr<imtserverapp::CSecretParamRepresentationControllerComp> secretController;
	icomp::TSimSharedComponentPtr<imtserverapp::CConstrainedIntegerParamRepresentationControllerComp> integerController;
	icomp::TSimSharedComponentPtr<imtserverapp::CParamSetRepresentationControllerComp> representation;
	icomp::TSimSharedComponentPtr<CTestTranslationManagerComp> translationManager;

	icomp::TSimSharedComponentPtr<CRecordingAuditLogComp> auditLog;
	icomp::TSimSharedComponentPtr<imtauth::CSettingsAuditComp> settingsAudit;
	icomp::TSimSharedComponentPtr<imtservergql::CServerSettingsControllerComp> controller;

	CUser superuser{true};
	CUser user{false};

	/// Language of the requests; without it the texts stay English
	QByteArray languageId;

	/**
		\param isTextControllerFirst	Order of the sub-controllers; the text controller first must not take the secret
		\param isSecretStoreReadOnly	The password is kept in a store that refuses a change
	*/
	explicit CFixture(bool isTextControllerFirst = true, bool areUnknownParamsRefused = true, int applyTimeout = 10000, bool isSecretStoreReadOnly = false)
	{
		host->InitComponent();
		host->SetText("smtp.example.com");

		password->SetIdAttr("SecretName", "smtp/password");
		if (isSecretStoreReadOnly){
			secretStore->InitComponent();
			password->SetRef("SecretStore", secretStore);
		}
		password->InitComponent();
		if (!isSecretStoreReadOnly){
			password->SetText(s_secret);
		}

		note->InitComponent();
		note->SetText("first");

		lifetimeConstraints->SetDoubleAttr("MinValue", 60);
		lifetimeConstraints->SetDoubleAttr("MaxValue", 86400);
		lifetimeConstraints->SetIntAttr("Precision", 0);
		lifetimeConstraints->InitComponent();

		lifetime->SetRef("Constraints", lifetimeConstraints);
		lifetime->InitComponent();
		imath::CVarVector values(1, 3600);
		lifetime->SetValues(values);

		AddParameter(smtp, host, "Host", "Host");
		AddParameter(smtp, password, "Password", "Password");
		smtp->SetIdAttr("TypeId", "Default");
		smtp->InitComponent();

		AddParameter(sessions, note, "Note", "Note");
		AddParameter(sessions, lifetime, "SessionLifetime", "Session lifetime");
		sessions->SetIdAttr("TypeId", "Default");
		sessions->InitComponent();

		AddParameter(settings, smtp, "Smtp", "SMTP");
		AddParameter(settings, sessions, "Sessions", "Sessions");
		settings->SetIdAttr("TypeId", "Default");
		settings->InitComponent();

		translationManager->InitComponent();

		textController->InitComponent();
		secretController->InitComponent();
		integerController->SetRef("TranslationManager", translationManager);
		integerController->InitComponent();

		if (isTextControllerFirst){
			representation->InsertMultiRef("ParamRepresentationControllers", textController);
			representation->InsertMultiRef("ParamRepresentationControllers", secretController);
		}
		else{
			representation->InsertMultiRef("ParamRepresentationControllers", secretController);
			representation->InsertMultiRef("ParamRepresentationControllers", textController);
		}
		representation->InsertMultiRef("ParamRepresentationControllers", integerController);
		representation->SetBoolAttr("RefuseUnknownParams", areUnknownParamsRefused);
		representation->SetRef("TranslationManager", translationManager);
		representation->InitComponent();

		auditLog->InitComponent();

		settingsAudit->SetRef("Settings", settings);
		settingsAudit->SetRef("SecurityAuditLog", auditLog);
		settingsAudit->SetStringAttr("SettingsName", "Server settings");
		settingsAudit->InitComponent();

		controller->InsertMultiAttr("CommandIds", QByteArray("GetServerSettings"));
		controller->InsertMultiAttr("CommandIds", QByteArray("SetServerSettings"));
		controller->InsertMultiAttr("CommandIds", QByteArray("SendTestMail"));
		controller->SetRef("Settings", settings);
		controller->SetRef("RepresentationController", representation);
		controller->SetRef("SecurityAuditLog", auditLog);
		controller->SetRef("SettingsChangeAudit", settingsAudit);
		controller->SetIntAttr("ApplyTimeout", applyTimeout);
		controller->SetRef("TranslationManager", translationManager);
		controller->InitComponent();

		superuser.SetId("su");
		user.SetId("alice");
	}

	iprm::IParamsSet& Settings()
	{
		return static_cast<iprm::IParamsSet&>(settings.GetImpl());
	}

	int Lifetime()
	{
		return qRound(lifetime->GetValues()[0]);
	}

	QJsonObject Get(const imtauth::IUserInfo* userPtr, QString& errorMessage)
	{
		sdl::V1_0::imtbase::GetServerSettingsRequestArguments arguments;
		imtgql::CGqlRequest request;
		sdl::V1_0::imtbase::CGetServerSettingsGqlRequest::SetupGqlRequest(request, arguments);
		SetUser(request, userPtr);

		return controller->CreateResponse(request, errorMessage);
	}

	bool Set(const QByteArray& sectionId, const QJsonArray& parameters, const imtauth::IUserInfo* userPtr, QString& errorMessage)
	{
		QJsonObject section;
		section.insert("parameters", parameters);

		sdl::V1_0::imtbase::SetServerSettingsRequestArguments arguments;
		arguments.input.emplace();
		arguments.input->sectionId = sectionId;
		arguments.input->data = QString::fromUtf8(QJsonDocument(section).toJson(QJsonDocument::Compact));

		imtgql::CGqlRequest request;
		if (!sdl::V1_0::imtbase::CSetServerSettingsGqlRequest::SetupGqlRequest(request, arguments)){
			errorMessage = QStringLiteral("The request could not be set up");

			return false;
		}

		SetUser(request, userPtr);

		errorMessage.clear();
		const QJsonObject result = controller->CreateResponse(request, errorMessage);

		return errorMessage.isEmpty() && result.value("data").toObject().value("ok").toBool();
	}

	void SetUser(imtgql::CGqlRequest& request, const imtauth::IUserInfo* userPtr) const
	{
		if (userPtr == nullptr){
			return;
		}

		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetUserId(userPtr->GetId());
		contextPtr->SetUserInfo(userPtr);
		contextPtr->SetLanguageId(languageId);
		request.SetGqlContext(std::move(contextPtr));
	}
};


QJsonObject Parameter(const QByteArray& id, const QJsonObject& data)
{
	QJsonObject parameter;
	parameter.insert("id", QString::fromUtf8(id));
	parameter.insert("data", QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));

	return parameter;
}


QJsonObject TextData(const QString& text)
{
	return QJsonObject{{"text", text}};
}


QJsonObject IntegerData(int value)
{
	return QJsonObject{{"value", value}};
}


/// Data of a parameter of a section in the answer of GetServerSettings
QJsonObject FindParameter(const QJsonObject& response, const QByteArray& sectionId, const QByteArray& parameterId, QString& typeId)
{
	const QJsonArray sections = response.value("data").toObject().value("parameters").toArray();
	for (const QJsonValue& sectionValue : sections){
		const QJsonObject section = sectionValue.toObject();
		if (section.value("id").toString() != QString::fromUtf8(sectionId)){
			continue;
		}

		const QJsonArray parameters = QJsonDocument::fromJson(section.value("data").toString().toUtf8()).object().value("parameters").toArray();
		for (const QJsonValue& parameterValue : parameters){
			const QJsonObject parameter = parameterValue.toObject();
			if (parameter.value("id").toString() == QString::fromUtf8(parameterId)){
				typeId = parameter.value("typeId").toString();

				return QJsonDocument::fromJson(parameter.value("data").toString().toUtf8()).object();
			}
		}
	}

	return QJsonObject();
}


} // anonymous namespace


void CServerSettingsTest::testSet_OutOfLimitsRefusedWithPath()
{
	CFixture fixture;

	QString errorMessage;
	QVERIFY(!fixture.Set("Sessions", QJsonArray{Parameter("SessionLifetime", IntegerData(5))}, &fixture.superuser, errorMessage));
	QVERIFY2(errorMessage.startsWith("Sessions / Session lifetime: 5 is out of the allowed limits 60...86400"), qPrintable(errorMessage));
	QCOMPARE(fixture.Lifetime(), 3600);

	QVERIFY2(fixture.Set("Sessions", QJsonArray{Parameter("SessionLifetime", IntegerData(7200))}, &fixture.superuser, errorMessage), qPrintable(errorMessage));
	QCOMPARE(fixture.Lifetime(), 7200);
}


void CServerSettingsTest::testSet_RefusalInLanguageOfRequest()
{
	CFixture fixture;
	fixture.languageId = "de_DE";

	// The reason is translated before its values are set; the names of the path come from the settings
	QString errorMessage;
	QVERIFY(!fixture.Set("Sessions", QJsonArray{Parameter("SessionLifetime", IntegerData(5))}, &fixture.superuser, errorMessage));
	QCOMPARE(errorMessage, QStringLiteral("Sessions / Session lifetime: de: 5 is out of the allowed limits 60...86400"));

	QVERIFY(!fixture.Set("Sessions", QJsonArray{Parameter("Unknown", TextData("x"))}, &fixture.superuser, errorMessage));
	QCOMPARE(errorMessage, QStringLiteral("Sessions / de: Unknown: unknown parameter"));

	QVERIFY(!fixture.Set("Database", QJsonArray{Parameter("Note", TextData("x"))}, &fixture.superuser, errorMessage));
	QCOMPARE(errorMessage, QStringLiteral("de: Unknown section 'Database'"));

	errorMessage.clear();
	fixture.Get(&fixture.user, errorMessage);
	QCOMPARE(errorMessage, QStringLiteral("de: Only the superuser may read the settings of the server"));
}


void CServerSettingsTest::testSet_RefusedChangeKeepsOtherParameters()
{
	CFixture fixture;

	// The note comes first: a change applied one parameter after another would have changed it
	QString errorMessage;
	QVERIFY(!fixture.Set(
				"Sessions",
				QJsonArray{Parameter("Note", TextData("second")), Parameter("SessionLifetime", IntegerData(100000))},
				&fixture.superuser,
				errorMessage));
	QCOMPARE(fixture.note->GetText(), QString("first"));
	QCOMPARE(fixture.Lifetime(), 3600);
	QVERIFY(fixture.auditLog->m_events.isEmpty());
}


void CServerSettingsTest::testSet_ApplyFailureRestoresChangedParameters()
{
	// The check cannot know that the store refuses the password: the host changed before it is restored
	CFixture fixture(true, true, 10000, true);

	QString errorMessage;
	QVERIFY(!fixture.Set(
				"Smtp",
				QJsonArray{Parameter("Host", TextData("mail.example.com")), Parameter("Password", TextData("NewSecret"))},
				&fixture.superuser,
				errorMessage));
	QCOMPARE(fixture.host->GetText(), QString("smtp.example.com"));
	QCOMPARE(fixture.password->GetText(), s_secret);
	QVERIFY(fixture.auditLog->m_events.isEmpty());
}


void CServerSettingsTest::testRepresentation_RefusedChangeNotifiesNothing()
{
	// Without the server controller: the representation itself checks the whole change before it changes anything
	CFixture fixture;

	CUpdateCounter sectionCounter;
	QVERIFY(fixture.sessions->AttachObserver(&sectionCounter));
	sectionCounter.count = 0;

	QJsonObject sessions;
	sessions.insert("parameters", QJsonArray{Parameter("Note", TextData("second")), Parameter("SessionLifetime", IntegerData(5))});

	QJsonObject settings;
	settings.insert("parameters", QJsonArray{Parameter("Sessions", sessions)});

	const imtserverapp::IJsonRepresentationController* representationPtr =
				dynamic_cast<const imtserverapp::IJsonRepresentationController*>(fixture.representation.get());
	QVERIFY(representationPtr != nullptr);
	QVERIFY(!representationPtr->GetDataModelFromRepresentation(settings, fixture.Settings()));
	QCOMPARE(fixture.note->GetText(), QString("first"));
	QCOMPARE(sectionCounter.count, 0);

	sectionCounter.EnsureModelDetached();
}


void CServerSettingsTest::testSet_UnknownParameterAndSectionRefused()
{
	CFixture fixture;

	QString errorMessage;
	QVERIFY(!fixture.Set(
				"Sessions",
				QJsonArray{Parameter("Note", TextData("second")), Parameter("Unknown", TextData("x"))},
				&fixture.superuser,
				errorMessage));
	QVERIFY2(errorMessage.contains("Unknown: unknown parameter"), qPrintable(errorMessage));
	QCOMPARE(fixture.note->GetText(), QString("first"));

	QVERIFY(!fixture.Set("Database", QJsonArray{Parameter("Note", TextData("second"))}, &fixture.superuser, errorMessage));
	QVERIFY2(errorMessage.contains("Unknown section 'Database'"), qPrintable(errorMessage));

	// A path into another section is no parameter of this one
	QVERIFY(!fixture.Set("Sessions", QJsonArray{Parameter("Smtp/Host", TextData("evil"))}, &fixture.superuser, errorMessage));
	QCOMPARE(fixture.host->GetText(), QString("smtp.example.com"));
}


void CServerSettingsTest::testSet_UnknownParameterIgnoredWithoutRefusal()
{
	// Without RefuseUnknownParams an unknown parameter is ignored as before, e.g. a filter a client sends to every list
	CFixture fixture(true, false);

	QString errorMessage;
	QVERIFY2(fixture.Set(
				"Sessions",
				QJsonArray{Parameter("Note", TextData("second")), Parameter("Unknown", TextData("x"))},
				&fixture.superuser,
				errorMessage), qPrintable(errorMessage));
	QCOMPARE(fixture.note->GetText(), QString("second"));
}


void CServerSettingsTest::testGet_SecretNotGiven()
{
	CFixture fixture;

	QString errorMessage;
	const QJsonObject response = fixture.Get(&fixture.superuser, errorMessage);
	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QVERIFY(!QJsonDocument(response).toJson().contains(s_secret.toUtf8()));

	QString typeId;
	const QJsonObject passwordData = FindParameter(response, "Smtp", "Password", typeId);
	QCOMPARE(typeId, QString("SecretParam"));
	QCOMPARE(passwordData.value("isSet").toBool(), true);
	QCOMPARE(passwordData.value("text").toString(), QString());

	const QJsonObject hostData = FindParameter(response, "Smtp", "Host", typeId);
	QCOMPARE(typeId, QString("TextParam"));
	QCOMPARE(hostData.value("text").toString(), QString("smtp.example.com"));
}


void CServerSettingsTest::testSet_EmptySecretKept()
{
	CFixture fixture;

	QString errorMessage;
	QVERIFY2(fixture.Set(
				"Smtp",
				QJsonArray{Parameter("Host", TextData("mail.example.com")), Parameter("Password", QJsonObject{{"isSet", true}, {"text", QString()}})},
				&fixture.superuser,
				errorMessage), qPrintable(errorMessage));
	QCOMPARE(fixture.host->GetText(), QString("mail.example.com"));
	QCOMPARE(fixture.password->GetText(), s_secret);

	QVERIFY2(fixture.Set("Smtp", QJsonArray{Parameter("Password", TextData("NewSecret"))}, &fixture.superuser, errorMessage), qPrintable(errorMessage));
	QCOMPARE(fixture.password->GetText(), QString("NewSecret"));

	// The change of a secret is reported, its value never
	QVERIFY(!fixture.auditLog->m_events.isEmpty());
	const imtauth::ISecurityAuditLog::Event& event = fixture.auditLog->m_events.last();
	QCOMPARE(event.details, QString("Changed: Smtp/Password"));
	QVERIFY(!event.details.contains("NewSecret"));
}


void CServerSettingsTest::testTextController_NeverTakesSecret()
{
	for (bool isTextControllerFirst : {true, false}){
		CFixture fixture(isTextControllerFirst);

		const imtserverapp::IJsonRepresentationController* textControllerPtr = dynamic_cast<const imtserverapp::IJsonRepresentationController*>(fixture.textController.get());
		QVERIFY(textControllerPtr != nullptr);
		QVERIFY(!textControllerPtr->IsModelSupported(fixture.password.GetImpl()));
		QVERIFY(textControllerPtr->IsModelSupported(fixture.host.GetImpl()));

		QString errorMessage;
		const QJsonObject response = fixture.Get(&fixture.superuser, errorMessage);
		QString typeId;
		FindParameter(response, "Smtp", "Password", typeId);
		QCOMPARE(typeId, QString("SecretParam"));
		QVERIFY(!QJsonDocument(response).toJson().contains(s_secret.toUtf8()));
	}
}


void CServerSettingsTest::testAccess_SuperuserOnly()
{
	CFixture fixture;

	QString errorMessage;
	QVERIFY(fixture.Get(&fixture.user, errorMessage).value("data").toObject().value("parameters").toArray().isEmpty());
	QVERIFY(errorMessage.contains("Only the superuser"));

	errorMessage.clear();
	QVERIFY(fixture.Get(nullptr, errorMessage).value("data").toObject().value("parameters").toArray().isEmpty());
	QVERIFY(errorMessage.contains("Only the superuser"));

	QVERIFY(!fixture.Set("Sessions", QJsonArray{Parameter("Note", TextData("second"))}, &fixture.user, errorMessage));
	QVERIFY(errorMessage.contains("Only the superuser"));
	QVERIFY(!fixture.Set("Sessions", QJsonArray{Parameter("Note", TextData("second"))}, nullptr, errorMessage));
	QCOMPARE(fixture.note->GetText(), QString("first"));

	errorMessage.clear();
	const QJsonObject response = fixture.Get(&fixture.superuser, errorMessage);
	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QCOMPARE(response.value("data").toObject().value("parameters").toArray().size(), 2);
}


void CServerSettingsTest::testSet_OneNotificationAndOneAuditEvent()
{
	CFixture fixture;

	CUpdateCounter sectionCounter;
	CUpdateCounter settingsCounter;
	QVERIFY(fixture.sessions->AttachObserver(&sectionCounter));
	QVERIFY(fixture.settings->AttachObserver(&settingsCounter));
	sectionCounter.count = 0;
	settingsCounter.count = 0;

	QString errorMessage;
	QVERIFY2(fixture.Set(
				"Sessions",
				QJsonArray{Parameter("Note", TextData("second")), Parameter("SessionLifetime", IntegerData(7200))},
				&fixture.superuser,
				errorMessage), qPrintable(errorMessage));

	QCOMPARE(sectionCounter.count, 1);
	QCOMPARE(settingsCounter.count, 1);

	// One event with the superuser, from the controller; the observer of the settings leaves it out
	QCOMPARE(int(fixture.auditLog->m_events.size()), 1);
	const imtauth::ISecurityAuditLog::Event& event = fixture.auditLog->m_events.first();
	QCOMPARE(event.eventId, imtauth::SecurityAuditEvents::s_configurationChanged);
	QCOMPARE(event.actorId, QByteArray("su"));
	QCOMPARE(event.subjectId, QByteArray("Sessions"));
	QCOMPARE(event.details, QString("Changed: Sessions/Note, Sessions/SessionLifetime"));

	// A change of the settings file is still reported by the observer
	fixture.note->SetText("third");
	QCOMPARE(int(fixture.auditLog->m_events.size()), 2);
	QVERIFY(fixture.auditLog->m_events.last().details.startsWith("Changed: Sessions"));
	QVERIFY(fixture.auditLog->m_events.last().actorId.isEmpty());

	sectionCounter.EnsureModelDetached();
	settingsCounter.EnsureModelDetached();
}


void CServerSettingsTest::testSet_FromWorkerAppliedInMainThread()
{
	CFixture fixture;

	CUpdateCounter sectionCounter;
	QVERIFY(fixture.sessions->AttachObserver(&sectionCounter));
	sectionCounter.count = 0;

	QString errorMessage;
	std::atomic<bool> isFinished = false;
	bool isSet = false;
	std::thread worker([&](){
		isSet = fixture.Set("Sessions", QJsonArray{Parameter("Note", TextData("second"))}, &fixture.superuser, errorMessage);
		isFinished = true;
	});

	// The main thread serves its events while the request waits for it
	QTRY_VERIFY_WITH_TIMEOUT(isFinished.load(), 5000);
	worker.join();
	QVERIFY2(isSet, qPrintable(errorMessage));
	QCOMPARE(fixture.note->GetText(), QString("second"));
	QCOMPARE(sectionCounter.count, 1);
	QVERIFY(sectionCounter.threadPtr == QThread::currentThread());

	sectionCounter.EnsureModelDetached();
}


void CServerSettingsTest::testSet_BusyMainThreadRefusedAndNotApplied()
{
	CFixture fixture(true, true, 100);

	QString errorMessage;
	bool isSet = true;
	std::thread worker([&](){
		isSet = fixture.Set("Sessions", QJsonArray{Parameter("Note", TextData("second"))}, &fixture.superuser, errorMessage);
	});

	// The main thread does not serve its events until the request has given up
	worker.join();
	QVERIFY(!isSet);
	QVERIFY2(errorMessage.contains("busy"), qPrintable(errorMessage));

	// The task queued for the main thread is not run any more
	QCoreApplication::processEvents();
	QCOMPARE(fixture.note->GetText(), QString("first"));
}


// A server that has been installed with two ports gets one: its settings file still has the old WebSocket port
void CServerSettingsTest::testSinglePort_StoredWebSocketPortIgnored()
{
	const imtcom::CServerConnectionInterfaceParam twoPorts = CreateConnection(false, 7778, 8778);
	QCOMPARE(twoPorts.GetPort(Connection::PT_WEBSOCKET), 8778);

	imtcom::CServerConnectionInterfaceParam connection = CreateConnection(true, 1000, 2000);
	QCOMPARE(connection.GetPort(Connection::PT_WEBSOCKET), 1000);
	QCOMPARE(connection.GetSupportedProtocols(), Connection::ProtocolTypes{Connection::PT_HTTP});

	iser::CMemoryWriteArchive storedArchive;
	QVERIFY(const_cast<imtcom::CServerConnectionInterfaceParam&>(twoPorts).Serialize(storedArchive));
	iser::CMemoryReadArchive readArchive(storedArchive);
	QVERIFY(connection.Serialize(readArchive));
	QCOMPARE(connection.GetPort(Connection::PT_HTTP), 7778);
	QCOMPARE(connection.GetPort(Connection::PT_WEBSOCKET), 7778);
	QCOMPARE(connection.GetSupportedProtocols(), Connection::ProtocolTypes{Connection::PT_HTTP});

	QUrl url;
	QVERIFY(connection.GetUrl(Connection::PT_WEBSOCKET, url));
	QCOMPARE(url, QUrl("ws://localhost:7778"));

	// The port follows, a client that still sends one of its own changes nothing
	connection.SetPort(Connection::PT_HTTP, 9000);
	connection.SetPort(Connection::PT_WEBSOCKET, 9001);
	QCOMPARE(connection.GetPort(Connection::PT_WEBSOCKET), 9000);

	// It is not stored again
	iser::CMemoryWriteArchive nextArchive;
	QVERIFY(connection.Serialize(nextArchive));
	iser::CMemoryReadArchive nextReadArchive(nextArchive);
	imtcom::CServerConnectionInterfaceParam loaded;
	QVERIFY(loaded.Serialize(nextReadArchive));
	QCOMPARE(loaded.GetSupportedProtocols(), Connection::ProtocolTypes{Connection::PT_HTTP});
}


void CServerSettingsTest::testSinglePort_CopyAndClone()
{
	imtcom::CServerConnectionInterfaceParam connection = CreateConnection(true, 1000, 0);
	QVERIFY(connection.CopyFrom(CreateConnection(false, 7778, 8778)));
	QVERIFY(connection.IsSinglePort());
	QCOMPARE(connection.GetPort(Connection::PT_WEBSOCKET), 7778);

	const istd::IChangeableUniquePtr clonePtr = connection.CloneMe(istd::IChangeable::CM_WITHOUT_REFS);
	const auto* clonedConnectionPtr = dynamic_cast<const imtcom::CServerConnectionInterfaceParam*>(clonePtr.GetPtr());
	QVERIFY(clonedConnectionPtr != nullptr);
	QVERIFY(clonedConnectionPtr->IsSinglePort());
	QVERIFY(clonedConnectionPtr->IsEqual(connection));
	QCOMPARE(clonedConnectionPtr->GetPort(Connection::PT_WEBSOCKET), 7778);
}


// The page shows no field for a port that does not exist
void CServerSettingsTest::testSinglePort_Representation()
{
	icomp::TSimSharedComponentPtr<CConnectionRepresentationComp> controller;
	controller->InitComponent();

	const imtcom::CServerConnectionInterfaceParam singlePort = CreateConnection(true, 7778, 0);
	sdl::V1_0::imtbase::CServerConnectionParam representation;
	QVERIFY(controller->GetSdlRepresentationFromDataModel(representation, singlePort, nullptr));
	QVERIFY(representation.isSinglePort && *representation.isSinglePort);
	QCOMPARE(*representation.httpPort, 7778);
	QVERIFY(!representation.wsPort);

	const imtcom::CServerConnectionInterfaceParam twoPorts = CreateConnection(false, 7778, 8778);
	sdl::V1_0::imtbase::CServerConnectionParam nextRepresentation;
	QVERIFY(controller->GetSdlRepresentationFromDataModel(nextRepresentation, twoPorts, nullptr));
	QVERIFY(nextRepresentation.isSinglePort && !*nextRepresentation.isSinglePort);
	QCOMPARE(*nextRepresentation.wsPort, 8778);
}


I_ADD_TEST(CServerSettingsTest);

