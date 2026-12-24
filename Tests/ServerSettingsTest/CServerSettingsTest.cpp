// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CServerSettingsTest.h"


// std includes
#include <atomic>
#include <thread>

// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QLockFile>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtCore/QTranslator>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <ifile/CCompactXmlFileReadArchive.h>
#include <ifile/CCompactXmlFileWriteArchive.h>
#include <ifile/CFileNameParam.h>
#include <ifile/CFileNameParamComp.h>
#include <ifile/TXmlFileSerializerComp.h>
#include <imod/CSingleModelObserverBase.h>
#include <imod/TModelWrap.h>
#include <iprm/CComposedParamsSetComp.h>
#include <iprm/CEnableableParam.h>
#include <iprm/COptionsManager.h>
#include <iprm/CSelectionParam.h>
#include <iprm/ITextParam.h>
#include <iqt/ITranslationManager.h>
#include <istd/CChangeNotifier.h>
#include <itest/CStandardTestExecutor.h>

// ACF-Solutions includes
#include <imeas/CNumericConstraintsComp.h>

// ImtCore includes
#include <imtapp/CSchedulerParams.h>
#include <imtauth/CSettingsAuditComp.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/SecurityAudit.h>
#include <imtbase/CTextStoredNumericParamComp.h>
#include <imtbase/CThreadSafeTextParamComp.h>
#include <imtcrypt/CSecretParamComp.h>
#include <imtcrypt/ISecretStore.h>
#include <imtgql/CGqlContext.h>
#include <imthttp/Test/TSimModelComponentPtr.h>
#include <imtserverapp/CConstrainedIntegerParamRepresentationControllerComp.h>
#include <imtserverapp/CEnableableParamRepresentationControllerComp.h>
#include <imtserverapp/CFileNameParamRepresentationControllerComp.h>
#include <imtserverapp/CParamSetRepresentationControllerComp.h>
#include <imtserverapp/CSchedulerParamsRepresentationControllerComp.h>
#include <imtserverapp/CSecretParamRepresentationControllerComp.h>
#include <imtserverapp/CSelectionParamRepresentationControllerComp.h>
#include <imtserverapp/CSettingsCommandLineHandlerComp.h>
#include <imtserverapp/CTextParamRepresentationControllerComp.h>
#include <imtservergql/CServerSettingsControllerComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ServerSettings.h>


namespace
{


static const QString s_secret = QStringLiteral("SmtpSecret-4711");


/// A path checked as by imtsettings::CScriptedFileNameParamComp: a path with "Refused" is refused by CopyFrom() and ignored by SetPath()
class CCheckedFileName: public ifile::CFileNameParam
{
public:
	typedef ifile::CFileNameParam BaseClass;

	virtual void SetPath(const QString& path) override
	{
		if (!path.contains(QStringLiteral("Refused"))){
			BaseClass::SetPath(path);
		}
	}

	virtual bool CopyFrom(const istd::IChangeable& object, CompatibilityMode /*mode*/ = CM_WITHOUT_REFS) override
	{
		const ifile::IFileNameParam* sourcePtr = dynamic_cast<const ifile::IFileNameParam*>(&object);
		if ((sourcePtr == nullptr) || sourcePtr->GetPath().contains(QStringLiteral("Refused"))){
			return false;
		}

		BaseClass::SetPath(sourcePtr->GetPath());

		return true;
	}
};


/// A schedule checked as by imtsettings::CScriptedSchedulerParamsComp: an interval without a start time is refused
class CCheckedSchedule: public imtapp::CSchedulerParams
{
public:
	typedef imtapp::CSchedulerParams BaseClass;

	virtual void SetStartTime(const QDateTime& startTime) override
	{
		if (startTime.isValid() || (GetInterval() <= 0)){
			BaseClass::SetStartTime(startTime);
		}
	}

	virtual void SetInterval(int interval) override
	{
		if (GetStartTime().isValid() || (interval <= 0)){
			BaseClass::SetInterval(interval);
		}
	}

	virtual bool CopyFrom(const istd::IChangeable& object, CompatibilityMode /*mode*/ = CM_WITHOUT_REFS) override
	{
		const imtapp::ISchedulerParams* sourcePtr = dynamic_cast<const imtapp::ISchedulerParams*>(&object);
		if ((sourcePtr == nullptr) || ((sourcePtr->GetInterval() > 0) && !sourcePtr->GetStartTime().isValid())){
			return false;
		}

		istd::CChangeNotifier notifier(this);

		m_startTime = sourcePtr->GetStartTime();
		m_interval = sourcePtr->GetInterval();

		return true;
	}
};


/// A schedule copying only from its own type: CopyFrom() refuses every source, SetInterval() ignores an interval over a day
class COwnTypeSchedule: public imtapp::CSchedulerParams
{
public:
	typedef imtapp::CSchedulerParams BaseClass;

	virtual void SetInterval(int interval) override
	{
		if (interval <= 86400){
			BaseClass::SetInterval(interval);
		}
	}

	virtual bool CopyFrom(const istd::IChangeable& /*object*/, CompatibilityMode /*mode*/ = CM_WITHOUT_REFS) override
	{
		return false;
	}
};


/// A state that cannot be changed: SetEnabled() refuses any state
class CFixedEnableable: public iprm::CEnableableParam
{
public:
	virtual bool IsEnablingAllowed() const override
	{
		return false;
	}
};


/// A selection that cannot be changed: SetSelectedOptionIndex() refuses any index
class CFixedSelection: public iprm::CSelectionParam
{
public:
	virtual bool SetSelectedOptionIndex(int /*index*/) override
	{
		return false;
	}
};


/// A path copying only from its own type, e.g. imtbase::CUrlParam
class COwnTypeFileName: public CCheckedFileName
{
public:
	virtual bool CopyFrom(const istd::IChangeable& /*object*/, CompatibilityMode /*mode*/ = CM_WITHOUT_REFS) override
	{
		return false;
	}
};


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
		\param auditSettingsFilePath	Settings file of the audit, next to which it keeps the state of the last run
	*/
	explicit CFixture(bool isTextControllerFirst = true, bool areUnknownParamsRefused = true, int applyTimeout = 10000, bool isSecretStoreReadOnly = false, const QString& auditSettingsFilePath = QString())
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
		if (!auditSettingsFilePath.isEmpty()){
			settingsAudit->SetStringAttr("SettingsFilePath", auditSettingsFilePath);
		}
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


QByteArray ReadTestFile(const QString& filePath)
{
	QFile file(filePath);

	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}


bool WriteTestFile(const QString& filePath, const QByteArray& content)
{
	QFile file(filePath);

	return file.open(QIODevice::WriteOnly) && (file.write(content) == content.size());
}


/**
	Command line handler with the settings of the fixture and the persistence of ImtQmlVoce/QmlClientFramework.
	The settings file and the files of the command line are in different folders of a temporary folder.
*/
class CCommandLineFixture
{
public:
	typedef ifile::TXmlFileSerializerComp<ifile::CCompactXmlFileReadArchive, ifile::CCompactXmlFileWriteArchive> SerializerComp;

	explicit CCommandLineFixture(CFixture& fixture, bool hasPersistence = true)
	{
		QDir(m_folder.path()).mkdir("Product");
		settingsFilePath = m_folder.filePath("Product/Settings.xml");

		m_settingsFilePathPtr->InitComponent();
		m_settingsFilePathPtr->SetPath(settingsFilePath);

		m_serializerPtr->InsertMultiAttr("FileExtensions", QString("xml"));
		m_serializerPtr->InitComponent();

		m_handlerPtr->SetRef("Settings", fixture.settings);
		m_handlerPtr->SetRef("SettingsRepresentationController", fixture.representation);
		m_handlerPtr->SetRef("SettingsFilePath", m_settingsFilePathPtr);
		if (hasPersistence){
			m_handlerPtr->SetRef("SettingsPersistence", m_serializerPtr);
		}
		m_handlerPtr->InitComponent();
	}

	/// The representation to import, with one changed parameter of the section Sessions
	bool WriteParameter(const QByteArray& id, const QJsonObject& data) const
	{
		QJsonObject sessions;
		sessions.insert("parameters", QJsonArray{Parameter(id, data)});

		QJsonObject settings;
		settings.insert("parameters", QJsonArray{Parameter("Sessions", sessions)});

		return WriteTestFile(GetCommandFilePath(), QJsonDocument(QJsonObject{{"settings", settings}}).toJson());
	}

	bool WriteNote(const QString& text) const
	{
		return WriteParameter("Note", TextData(text));
	}

	bool Handle(const QString& option, int& exitCode)
	{
		imtbase::ICommandLineHandler& handler = *m_handlerPtr;

		return handler.HandleCommandLine(QStringList{"Test", option + "=" + GetCommandFilePath()}, exitCode);
	}

	/// The answer of the last command
	QJsonObject ReadResult() const
	{
		return QJsonDocument::fromJson(ReadTestFile(GetCommandFilePath())).object();
	}

	QString settingsFilePath;

private:
	QString GetCommandFilePath() const
	{
		return m_folder.filePath("Command.json");
	}

private:
	QTemporaryDir m_folder;
	icomp::TSimSharedComponentPtr<ifile::CFileNameParamComp> m_settingsFilePathPtr;
	icomp::TSimSharedComponentPtr<SerializerComp> m_serializerPtr;
	icomp::TSimSharedComponentPtr<imtserverapp::CSettingsCommandLineHandlerComp> m_handlerPtr;
};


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


void CServerSettingsTest::testFileNameController_RefusedPathReported()
{
	icomp::TSimComponentWrap<imtserverapp::CFileNameParamRepresentationControllerComp> controller;
	controller.InitComponent();
	const imtserverapp::IJsonRepresentationController& representationController = controller;

	auto representation = [](const QString& path){
		return QJsonObject{{"__typename", "FileNameParam"}, {"path", path}, {"pathType", 2}};
	};

	ifile::CFileNameParam plainPath;
	QVERIFY(representationController.GetDataModelFromRepresentation(representation("C:/Data/Refused"), plainPath));
	QCOMPARE(plainPath.GetPath(), QString("C:/Data/Refused"));

	// As the model components: a refused copy would else be made by the archive (iser::TCopySerializedWrap)
	imod::TModelWrap<CCheckedFileName> checkedPath;
	checkedPath.SetPath("C:/Data/Backups");
	QVERIFY(representationController.GetDataModelFromRepresentation(representation("C:/Data/Other"), checkedPath));
	QCOMPARE(checkedPath.GetPath(), QString("C:/Data/Other"));
	QVERIFY(!representationController.GetDataModelFromRepresentation(representation("D:/Refused"), checkedPath));
	QCOMPARE(checkedPath.GetPath(), QString("C:/Data/Other"));

	// CopyFrom() refuses every source: the path is taken by SetPath(), a path not taken is refused
	imod::TModelWrap<COwnTypeFileName> ownTypePath;
	ownTypePath.SetPath("C:/Data/Backups");
	QVERIFY(representationController.GetDataModelFromRepresentation(representation("C:/Data/Other"), ownTypePath));
	QCOMPARE(ownTypePath.GetPath(), QString("C:/Data/Other"));
	QVERIFY(representationController.GetDataModelFromRepresentation(representation("c:\\data\\other"), ownTypePath));
	QCOMPARE(ownTypePath.GetPath(), QString("c:\\data\\other"));
	QVERIFY(!representationController.GetDataModelFromRepresentation(representation("D:/Refused"), ownTypePath));
	QCOMPARE(ownTypePath.GetPath(), QString("c:\\data\\other"));
}


void CServerSettingsTest::testSchedulerController_RefusalReported()
{
	icomp::TSimComponentWrap<imtserverapp::CSchedulerParamsRepresentationControllerComp> controller;
	controller.InitComponent();
	const imtserverapp::IJsonRepresentationController& representationController = controller;

	auto representation = [](const QString& startTime, int interval){
		return QJsonObject{{"__typename", "SchedulerParam"}, {"startTime", startTime}, {"interval", interval}};
	};
	const QDateTime sixOClock = QDateTime::fromString("01-01-2000 06:00", "dd-MM-yyyy HH:mm");

	imtapp::CSchedulerParams plainSchedule;
	QVERIFY(representationController.GetDataModelFromRepresentation(representation("01-01-2000 06:00", 604800), plainSchedule));
	QCOMPARE(plainSchedule.GetStartTime(), sixOClock);
	QCOMPARE(plainSchedule.GetInterval(), 604800);

	// The start time and the interval together; a refused schedule changes nothing
	imod::TModelWrap<CCheckedSchedule> checkedSchedule;
	QVERIFY(representationController.GetDataModelFromRepresentation(representation("01-01-2000 06:00", 86400), checkedSchedule));
	QCOMPARE(checkedSchedule.GetInterval(), 86400);
	QVERIFY(!representationController.GetDataModelFromRepresentation(representation("", 3600), checkedSchedule));
	QCOMPARE(checkedSchedule.GetStartTime(), sixOClock);
	QCOMPARE(checkedSchedule.GetInterval(), 86400);

	// CopyFrom() refuses every source: the schedule is set, a schedule not taken is refused and no half of it kept
	imod::TModelWrap<COwnTypeSchedule> ownTypeSchedule;
	QVERIFY(representationController.GetDataModelFromRepresentation(representation("01-01-2000 06:00", 3600), ownTypeSchedule));
	QCOMPARE(ownTypeSchedule.GetStartTime(), sixOClock);
	QCOMPARE(ownTypeSchedule.GetInterval(), 3600);
	QVERIFY(!representationController.GetDataModelFromRepresentation(representation("01-01-2000 07:00", 604800), ownTypeSchedule));
	QCOMPARE(ownTypeSchedule.GetStartTime(), sixOClock);
	QCOMPARE(ownTypeSchedule.GetInterval(), 3600);
}


void CServerSettingsTest::testEnableableController_RefusalReported()
{
	icomp::TSimComponentWrap<imtserverapp::CEnableableParamRepresentationControllerComp> controller;
	controller.InitComponent();
	const imtserverapp::IJsonRepresentationController& representationController = controller;

	const QJsonObject enabled{{"__typename", "EnableableParam"}, {"value", true}};
	const QJsonObject disabled{{"__typename", "EnableableParam"}, {"value", false}};

	iprm::CEnableableParam param;
	QVERIFY(representationController.GetDataModelFromRepresentation(disabled, param));
	QVERIFY(!param.IsEnabled());
	QVERIFY(representationController.GetDataModelFromRepresentation(enabled, param));
	QVERIFY(param.IsEnabled());

	// A missing value is refused already by the check, with the reason (e.g. for the import of a configurator)
	const imtserverapp::IJsonRepresentationValidator& validator = controller;
	const QJsonObject missing{{"__typename", "EnableableParam"}};
	QString errorMessage;
	QVERIFY(!validator.CheckRepresentation(missing, param, errorMessage));
	QCOMPARE(errorMessage, QStringLiteral("The value is missing"));
	QVERIFY(!representationController.GetDataModelFromRepresentation(missing, param));
	QVERIFY(param.IsEnabled());

	// The refusal of a change is reported; the unchanged state of a fixed model is not a refusal
	CFixedEnableable fixedParam;
	const bool isFixedEnabled = fixedParam.IsEnabled();
	QVERIFY(representationController.GetDataModelFromRepresentation(isFixedEnabled ? enabled : disabled, fixedParam));
	QVERIFY(!representationController.GetDataModelFromRepresentation(isFixedEnabled ? disabled : enabled, fixedParam));
	QCOMPARE(fixedParam.IsEnabled(), isFixedEnabled);
}


void CServerSettingsTest::testSelectionController_RefusalReported()
{
	icomp::TSimComponentWrap<imtserverapp::CSelectionParamRepresentationControllerComp> controller;
	controller.InitComponent();
	const imtserverapp::IJsonRepresentationController& representationController = controller;

	iprm::COptionsManager options;
	options.InsertOption("SSL/TLS", "ssl");
	options.InsertOption("STARTTLS", "startTls");
	options.InsertOption("None", "none");
	options.SetOptionEnabled(2, false);

	auto representation = [&representationController](const iprm::CSelectionParam& param, int index){
		QJsonObject retVal;
		if (representationController.GetRepresentationFromDataModel(param, retVal)){
			retVal["selectedIndex"] = index;
		}

		return retVal;
	};

	iprm::CSelectionParam param;
	param.SetSelectionConstraints(&options);
	QVERIFY(param.SetSelectedOptionIndex(0));

	QVERIFY(representationController.GetDataModelFromRepresentation(representation(param, 1), param));
	QCOMPARE(param.GetSelectedOptionIndex(), 1);

	// A disabled option is refused by the model
	QVERIFY(!representationController.GetDataModelFromRepresentation(representation(param, 2), param));
	QCOMPARE(param.GetSelectedOptionIndex(), 1);

	// The unchanged selection of a fixed model is not a refusal, a change is refused
	CFixedSelection fixedParam;
	fixedParam.SetSelectionConstraints(&options);
	QVERIFY(fixedParam.iprm::CSelectionParam::SetSelectedOptionIndex(1));
	QVERIFY(representationController.GetDataModelFromRepresentation(representation(fixedParam, 1), fixedParam));
	QVERIFY(!representationController.GetDataModelFromRepresentation(representation(fixedParam, 0), fixedParam));
	QCOMPARE(fixedParam.GetSelectedOptionIndex(), 1);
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


void CServerSettingsTest::testAudit_ChangeWhileNotRunningReported()
{
	QTemporaryDir folder;
	QVERIFY(folder.isValid());
	const QString settingsFilePath = folder.filePath("Settings.xml");
	const QString stateFilePath = imtauth::CSettingsAuditComp::GetStateFilePath(settingsFilePath);
	QCOMPARE(stateFilePath, folder.filePath("Settings.audit.json"));

	{
		// The first run: no state yet, no event
		CFixture fixture(true, true, 10000, false, settingsFilePath);
		QVERIFY(fixture.auditLog->m_events.isEmpty());
		QVERIFY(QFile::exists(stateFilePath));

		// A change while running is reported and kept in the state
		fixture.note->SetText("second");
		QCOMPARE(int(fixture.auditLog->m_events.size()), 1);
	}

	// The state holds digests, never a value
	QFile stateFile(stateFilePath);
	QVERIFY(stateFile.open(QIODevice::ReadOnly));
	const QByteArray stateContent = stateFile.readAll();
	stateFile.close();
	QVERIFY(!stateContent.contains("second"));
	QVERIFY(!stateContent.contains("smtp.example.com"));
	QVERIFY(!stateContent.contains(s_secret.toUtf8()));

	{
		// The next run starts with the note "first": changed while the application did not run
		CFixture fixture(true, true, 10000, false, settingsFilePath);
		QCOMPARE(int(fixture.auditLog->m_events.size()), 1);
		const imtauth::ISecurityAuditLog::Event& event = fixture.auditLog->m_events.first();
		QCOMPARE(event.eventId, imtauth::SecurityAuditEvents::s_configurationChanged);
		QCOMPARE(event.outcome, imtauth::ISecurityAuditLog::O_SUCCESS);
		QVERIFY(event.actorId.isEmpty());
		QCOMPARE(event.subjectId, QByteArray("Server settings"));
		QVERIFY2(event.details.startsWith("Changed while the application did not run: ") && event.details.contains("Sessions") && !event.details.contains("Smtp"), qPrintable(event.details));
	}

	{
		// Nothing changed since then: no event
		CFixture fixture(true, true, 10000, false, settingsFilePath);
		QVERIFY(fixture.auditLog->m_events.isEmpty());
	}
}


void CServerSettingsTest::testAudit_UnreadableStateReported()
{
	QTemporaryDir folder;
	QVERIFY(folder.isValid());
	const QString settingsFilePath = folder.filePath("Settings.xml");
	const QString stateFilePath = imtauth::CSettingsAuditComp::GetStateFilePath(settingsFilePath);

	QFile stateFile(stateFilePath);
	QVERIFY(stateFile.open(QIODevice::WriteOnly));
	stateFile.write("no state");
	stateFile.close();

	{
		CFixture fixture(true, true, 10000, false, settingsFilePath);
		QCOMPARE(int(fixture.auditLog->m_events.size()), 1);
		const imtauth::ISecurityAuditLog::Event& event = fixture.auditLog->m_events.first();
		QCOMPARE(event.eventId, imtauth::SecurityAuditEvents::s_configurationChanged);
		QCOMPARE(event.outcome, imtauth::ISecurityAuditLog::O_FAILURE);
		QVERIFY2(event.details.contains("not known"), qPrintable(event.details));
	}

	// The state is written again
	{
		CFixture fixture(true, true, 10000, false, settingsFilePath);
		QVERIFY(fixture.auditLog->m_events.isEmpty());
	}
}


void CServerSettingsTest::testAudit_ReportedChangeKeptInState()
{
	QTemporaryDir folder;
	QVERIFY(folder.isValid());
	const QString settingsFilePath = folder.filePath("Settings.xml");

	{
		CFixture fixture(true, true, 10000, false, settingsFilePath);

		// A change by the controller: its own event, and the state follows it
		QString errorMessage;
		QVERIFY2(fixture.Set("Sessions", QJsonArray{Parameter("SessionLifetime", IntegerData(7200))}, &fixture.superuser, errorMessage), qPrintable(errorMessage));
		QCOMPARE(int(fixture.auditLog->m_events.size()), 1);
		QCOMPARE(fixture.auditLog->m_events.first().actorId, QByteArray("su"));

		// Back to the value of the start, as the next run has it
		QVERIFY2(fixture.Set("Sessions", QJsonArray{Parameter("SessionLifetime", IntegerData(3600))}, &fixture.superuser, errorMessage), qPrintable(errorMessage));
	}

	{
		CFixture fixture(true, true, 10000, false, settingsFilePath);
		QVERIFY(fixture.auditLog->m_events.isEmpty());
	}
}


void CServerSettingsTest::testCommandLine_ExportStoresNothing()
{
	CFixture fixture;
	CCommandLineFixture commandLine(fixture);

	// Changed by the service after the configurator has read the file
	QVERIFY(WriteTestFile(commandLine.settingsFilePath, "changed by the service"));

	int exitCode = -1;
	QVERIFY(commandLine.Handle("--settings-export", exitCode));
	QCOMPARE(exitCode, 0);

	const QJsonObject result = commandLine.ReadResult();
	QVERIFY(result.value("successful").toBool());
	QVERIFY(!result.value("settings").toObject().isEmpty());
	QCOMPARE(ReadTestFile(commandLine.settingsFilePath), QByteArray("changed by the service"));
}


void CServerSettingsTest::testCommandLine_ImportWritesSettingsFile()
{
	CFixture fixture;
	CCommandLineFixture commandLine(fixture);

	// Without a settings file, then over the one written
	const QStringList notes = {"second", "third"};
	for (const QString& note : notes){
		QVERIFY(commandLine.WriteNote(note));

		int exitCode = -1;
		QVERIFY(commandLine.Handle("--settings-import", exitCode));
		const QJsonObject result = commandLine.ReadResult();
		QVERIFY2(result.value("successful").toBool(), qPrintable(result.value("message").toString()));
		QCOMPARE(exitCode, 0);
		QCOMPARE(fixture.note->GetText(), note);
		QVERIFY(ReadTestFile(commandLine.settingsFilePath).contains(note.toUtf8()));
	}

	// Neither a temporary file nor the lock is left
	QCOMPARE(QFileInfo(commandLine.settingsFilePath).dir().entryList(QDir::Files), QStringList("Settings.xml"));
}


void CServerSettingsTest::testCommandLine_ImportReportsUnwrittenFile()
{
	CFixture fixture;
	CCommandLineFixture commandLine(fixture);
	QVERIFY(WriteTestFile(commandLine.settingsFilePath, "of the service"));

	int exitCode = -1;
	{
		// As ifile::CAutoPersistenceComp of the service
		QLockFile lockFile(commandLine.settingsFilePath + ".lock");
		QVERIFY(lockFile.tryLock());

		QVERIFY(commandLine.WriteNote("second"));
		QVERIFY(commandLine.Handle("--settings-import", exitCode));
	}

	QCOMPARE(exitCode, 1);
	QJsonObject result = commandLine.ReadResult();
	QVERIFY(!result.value("successful").toBool());
	QVERIFY2(result.value("message").toString().contains("is locked by another program"), qPrintable(result.value("message").toString()));
	QCOMPARE(ReadTestFile(commandLine.settingsFilePath), QByteArray("of the service"));

	// The settings are as before the import
	QCOMPARE(fixture.note->GetText(), QString("first"));

	// The file cannot be replaced: a folder has its name
	QVERIFY(QFile::remove(commandLine.settingsFilePath));
	QVERIFY(QDir().mkpath(commandLine.settingsFilePath));
	QVERIFY(commandLine.WriteNote("second"));
	QVERIFY(commandLine.Handle("--settings-import", exitCode));
	QCOMPARE(exitCode, 1);
	result = commandLine.ReadResult();
	QVERIFY(!result.value("successful").toBool());
	QVERIFY2(result.value("message").toString().contains("unable to write"), qPrintable(result.value("message").toString()));
	QCOMPARE(fixture.note->GetText(), QString("first"));
}


void CServerSettingsTest::testCommandLine_ImportWithoutPersistence()
{
	CFixture fixture;
	CCommandLineFixture commandLine(fixture, false);

	// The persistence of the application stores the settings when it exits
	QVERIFY(commandLine.WriteNote("second"));
	int exitCode = -1;
	QVERIFY(commandLine.Handle("--settings-import", exitCode));
	QCOMPARE(exitCode, 0);
	QCOMPARE(fixture.note->GetText(), QString("second"));
	QVERIFY(!QFile::exists(commandLine.settingsFilePath));

	// Nothing to store after a refused value
	QVERIFY(commandLine.WriteParameter("SessionLifetime", IntegerData(5)));
	QVERIFY(commandLine.Handle("--settings-import", exitCode));
	QCOMPARE(exitCode, 1);
	QCOMPARE(fixture.Lifetime(), 3600);
}


I_ADD_TEST(CServerSettingsTest);

