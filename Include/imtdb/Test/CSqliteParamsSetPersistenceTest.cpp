// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CSqliteParamsSetPersistenceTest.h"


// STL includes
#include <thread>

// Qt includes
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

// ACF includes
#include <icomp/TModelCompWrap.h>
#include <icomp/TSimComponentWrap.h>
#include <ifile/CAutoPersistenceComp.h>
#include <ifile/CFileNameParamComp.h>
#include <ilog/IMessageConsumer.h>
#include <imod/CMultiModelDispatcherBase.h>
#include <imod/TModelWrap.h>
#include <iprm/CComposedParamsSetComp.h>
#include <iprm/CEnableableParam.h>
#include <iprm/CParamsSet.h>
#include <iprm/CTextParam.h>
#include <iprm/CTextParamComp.h>

// ImtCore includes
#include <imtdb/CSqliteParamsSetPersistenceComp.h>
#include <imtdb/TStoredParamType.h>

// Test includes
#include "CTestParams.h"


namespace
{


typedef imod::TModelWrap<iprm::CTextParam> TextParam;
typedef imod::TModelWrap<iprm::CEnableableParam> EnableableParam;
typedef imod::TModelWrap<iprm::CParamsSet> ParamsSet;


/// A mail server: a part of the settings that several sets can use
struct Mail
{
	explicit Mail(const QString& defaultHost = "localhost")
	{
		host.SetText(defaultHost);
		isEnabled.SetEnabled(false);

		paramsSet.SetEditableParameter("Host", &host);
		paramsSet.SetEditableParameter("IsEnabled", &isEnabled);
	}

	TextParam host;
	EnableableParam isEnabled;
	ParamsSet paramsSet;
};


/// Parameter that Text values of three versions exist of: version 2 has another name, version 3 the length too
class CVersionedTextType: public imtdb::TStoredParamType<iprm::ITextParam>
{
public:
	CVersionedTextType(int version, const QString& schemaDirectory)
		:TStoredParamType("Versioned", version, schemaDirectory)
	{
	}

	// reimplemented (imtdb::IStoredParamType)
	virtual bool MigrateValue(QByteArray& typeId, int& version, QJsonObject& value) const override
	{
		if (typeId != GetTypeId()){
			return false;
		}

		if (version == 1){
			value = QJsonObject({{"content", value.value("text")}});
		}
		else if (version == 2){
			value.insert("length", value.value("content").toString().size());
		}
		else{
			return false;
		}

		++version;

		return true;
	}

protected:
	virtual void ReadParam(const iprm::ITextParam& param, QJsonObject& value) const override
	{
		value.insert(GetVersion() == 1 ? "text" : "content", param.GetText());
		if (GetVersion() == 3){
			value.insert("length", param.GetText().size());
		}
	}

	virtual bool WriteParam(iprm::ITextParam& param, const QJsonObject& value, QString& /*errorMessage*/) const override
	{
		param.SetText(value.value(GetVersion() == 1 ? "text" : "content").toString());

		return true;
	}
};


/// The value of version 2 is written as version 1: somebody forgot to increase the version
class CWrongTextType: public CVersionedTextType
{
public:
	explicit CWrongTextType(const QString& schemaDirectory)
		:CVersionedTextType(1, schemaDirectory)
	{
	}

protected:
	virtual void ReadParam(const iprm::ITextParam& param, QJsonObject& value) const override
	{
		value.insert("content", param.GetText());
	}
};


/// Directory with the schemas of CVersionedTextType
class CSchemas
{
public:
	CSchemas()
	{
		const QByteArrayList schemas = {
					R"({"type": "object", "properties": {"text": {"type": "string"}}, "required": ["text"], "additionalProperties": false})",
					R"({"type": "object", "properties": {"content": {"type": "string"}}, "required": ["content"], "additionalProperties": false})",
					R"({"type": "object", "properties": {"content": {"type": "string"}, "length": {"type": "integer"}}, "required": ["content", "length"], "additionalProperties": false})"};
		for (int index = 0; index < schemas.size(); ++index){
			QFile file(m_directory.filePath(QStringLiteral("Versioned.%1.json").arg(index + 1)));
			if (file.open(QIODevice::WriteOnly)){
				file.write(schemas[index]);
			}
		}
	}

	imtdb::CStoredParamTypes::TypePtr CreateType(int version) const
	{
		return std::make_shared<CVersionedTextType>(version, m_directory.path());
	}

	imtdb::CStoredParamTypes::TypePtr CreateWrongType() const
	{
		return std::make_shared<CWrongTextType>(m_directory.path());
	}

private:
	QTemporaryDir m_directory;
};


/// A type as a component
class CStoredParamTypeComp: public icomp::CComponentBase, virtual public imtdb::IStoredParamType
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CStoredParamTypeComp);
		I_REGISTER_INTERFACE(imtdb::IStoredParamType);
	I_END_COMPONENT;

	imtdb::CStoredParamTypes::TypePtr typePtr;

	// reimplemented (imtdb::IStoredParamType)
	virtual QByteArray GetTypeId() const override { return typePtr->GetTypeId(); }
	virtual int GetVersion() const override { return typePtr->GetVersion(); }
	virtual const imtbase::CJsonSchema* GetSchema(int version) const override { return typePtr->GetSchema(version); }
	virtual bool IsParamSupported(const iser::ISerializable& param) const override { return typePtr->IsParamSupported(param); }
	virtual bool GetValue(const iser::ISerializable& param, QJsonObject& value) const override { return typePtr->GetValue(param, value); }
	virtual bool SetValue(iser::ISerializable& param, const QJsonObject& value, QString& errorMessage) const override { return typePtr->SetValue(param, value, errorMessage); }
	virtual bool MigrateValue(QByteArray& typeId, int& version, QJsonObject& value) const override { return typePtr->MigrateValue(typeId, version, value); }
	virtual QString GetLostContent(const iser::ISerializable& param) const override { return typePtr->GetLostContent(param); }
};


/// The warnings and errors of the persistence
class CTestLogComp: public icomp::CComponentBase, virtual public ilog::IMessageConsumer
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestLogComp);
		I_REGISTER_INTERFACE(ilog::IMessageConsumer);
	I_END_COMPONENT;

	QStringList problems;

	// reimplemented (ilog::IMessageConsumer)
	virtual bool IsMessageSupported(int /*messageCategory*/, int /*messageId*/, const istd::IInformationProvider* /*messagePtr*/) const override
	{
		return true;
	}

	virtual void AddMessage(const MessagePtr& messagePtr) override
	{
		if (messagePtr->GetInformationCategory() >= istd::IInformationProvider::IC_WARNING){
			problems << messagePtr->GetInformationDescription();
		}
	}
};


/// The persistence of one version of a program
class CPersistence
{
public:
	explicit CPersistence(
				const imtdb::CStoredParamTypes::TypePtr& typePtr = imtdb::CStoredParamTypes::TypePtr(),
				const QString& movedFrom = QString(),
				const QString& movedTo = QString())
	{
		m_persistence->SetRef("Log", m_log);

		if (typePtr != nullptr){
			m_type->typePtr = typePtr;
			m_type->InitComponent();
			m_persistence->InsertMultiRef("ParameterTypes", m_type);
		}

		if (!movedFrom.isEmpty()){
			m_persistence->InsertMultiAttr("MovedFrom", movedFrom);
			m_persistence->InsertMultiAttr("MovedTo", movedTo);
		}

		m_log->InitComponent();
		m_persistence->InitComponent();
	}

	bool Save(const istd::IChangeable& data, const QString& filePath) const
	{
		return GetInterface().SaveToFile(data, filePath) == ifile::IFilePersistence::OS_OK;
	}

	bool Load(istd::IChangeable& data, const QString& filePath) const
	{
		return GetInterface().LoadFromFile(data, filePath) == ifile::IFilePersistence::OS_OK;
	}

	const ifile::IFilePersistence& GetInterface() const
	{
		return m_persistence.GetImpl();
	}

	icomp::IComponentSharedPtr GetComponent() const
	{
		return m_persistence;
	}

	const QStringList& GetProblems() const
	{
		return m_log.GetImpl().problems;
	}

private:
	icomp::TSimSharedComponentPtr<CTestLogComp> m_log;
	icomp::TSimSharedComponentPtr<CStoredParamTypeComp> m_type;
	icomp::TSimSharedComponentPtr<imtdb::CSqliteParamsSetPersistenceComp> m_persistence;
};


/// File in a temporary directory
class CTestFile
{
public:
	QString GetPath() const
	{
		return m_directory.filePath("Settings.db");
	}

	/// The first column of a query as a list separated by ',', or the error
	QString Query(const QString& statement) const
	{
		QStringList values;
		{
			QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", "Test");
			database.setDatabaseName(GetPath());
			if (!database.open()){
				values << database.lastError().text();
			}

			QSqlQuery query(database);
			if (!query.exec(statement)){
				values << query.lastError().text();
			}

			while (query.next()){
				values << query.value(0).toString();
			}
		}
		QSqlDatabase::removeDatabase("Test");

		return values.join(',');
	}

	/// All parameters as "<ID> <type> <version> <value>"
	QString GetRows() const
	{
		return Query(R"(SELECT "Id" || ' ' || "TypeId" || ' ' || "TypeVersion" || ifnull(' ' || "Value", '') FROM "Parameters" ORDER BY "Id")");
	}

	/// All links as "<parent> <parameter> <child> <kind>"
	QString GetLinks() const
	{
		return Query(R"(SELECT "ParentId" || ' ' || "ParameterId" || ' ' || "ChildId" || ' ' || "Kind" FROM "ParameterLinks" ORDER BY "ParentId", "ParameterId")");
	}

private:
	QTemporaryDir m_directory;
};


/// Counts the notifications of a model
class CObserver: public imod::CMultiModelDispatcherBase
{
public:
	explicit CObserver(imod::IModel& model)
	{
		RegisterModel(&model);

		count = 0;
	}

	~CObserver()
	{
		UnregisterAllModels();
	}

	int count = 0;

protected:
	virtual void OnModelChanged(int /*modelId*/, const istd::IChangeable::ChangeSet& /*changeSet*/) override
	{
		++count;
	}
};


/// A program that keeps its settings with the automatic persistence of ACF
class CAutoPersistenceProgram
{
public:
	explicit CAutoPersistenceProgram(const QString& filePath)
	{
		m_name->SetStringAttr("DefaultText", "Default");
		m_name->InitComponent();

		m_settings->InsertMultiRef("Parameters", m_name);
		m_settings->InsertMultiAttr("ParametersId", QByteArray("Name"));
		m_settings->InitComponent();

		m_filePath->SetStringAttr("DefaultPath", filePath);
		m_filePath->SetIntAttr("PathType", ifile::IFileNameParam::PT_FILE);
		m_filePath->InitComponent();

		m_autoPersistence->SetRef("Object", m_settings);
		m_autoPersistence->SetRef("FileLoader", m_persistence.GetComponent());
		m_autoPersistence->SetRef("FilePath", m_filePath);
		m_autoPersistence->SetBoolAttr("StoreOnBegin", true);
		m_autoPersistence->SetBoolAttr("StoreOnChange", true);
		m_autoPersistence->InitComponent();
	}

	iprm::ITextParam& GetName()
	{
		return m_name.GetImpl();
	}

	const QStringList& GetProblems() const
	{
		return m_persistence.GetProblems();
	}

private:
	CPersistence m_persistence;
	icomp::TSimSharedComponentPtr<icomp::TModelCompWrap<iprm::CTextParamComp>> m_name;
	icomp::TSimSharedComponentPtr<icomp::TModelCompWrap<iprm::CComposedParamsSetComp>> m_settings;
	icomp::TSimSharedComponentPtr<ifile::CFileNameParamComp> m_filePath;
	icomp::TSimSharedComponentPtr<ifile::CAutoPersistenceComp> m_autoPersistence;
};


} // anonymous namespace


// private slots

void CSqliteParamsSetPersistenceTest::ParametersAreRestoredTest()
{
	const CTestFile file;
	const CPersistence persistence;

	TextParam storedName;
	storedName.SetText("Server 1");
	Mail storedMail("mail.example.com");
	storedMail.isEnabled.SetEnabled(true);
	ParamsSet storedSettings;
	storedSettings.SetEditableParameter("Name", &storedName);
	storedSettings.SetEditableParameter("Mail", &storedMail.paramsSet);
	QVERIFY(persistence.Save(storedSettings, file.GetPath()));

	TextParam name;
	Mail mail;
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	settings.SetEditableParameter("Mail", &mail.paramsSet);
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(name.GetText(), QString("Server 1"));
	QCOMPARE(mail.host.GetText(), QString("mail.example.com"));
	QVERIFY(mail.isEnabled.IsEnabled());

	QCOMPARE(persistence.GetProblems(), QStringList());
}


void CSqliteParamsSetPersistenceTest::EveryParameterHasRowWithVersionTest()
{
	const CTestFile file;
	const CPersistence persistence;

	Mail mail("mail.example.com");
	ParamsSet settings;
	settings.SetEditableParameter("Mail", &mail.paramsSet);
	QVERIFY(persistence.Save(settings, file.GetPath()));

	QCOMPARE(
				file.GetRows(),
				QString(R"(/ ParamsSet 1,/Mail ParamsSet 1,/Mail/Host Text 1 {"text":"mail.example.com"},/Mail/IsEnabled Enableable 1 {"isEnabled":false})"));
	QCOMPARE(
				file.GetLinks(),
				QString("/ Mail /Mail Composition,/Mail Host /Mail/Host Composition,/Mail IsEnabled /Mail/IsEnabled Composition"));
}


void CSqliteParamsSetPersistenceTest::FileHasOnlySavedSetTest()
{
	const CTestFile file;
	const CPersistence persistence;

	TextParam name;
	name.SetText("Server 1");
	Mail mail;
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	settings.SetEditableParameter("Mail", &mail.paramsSet);
	QVERIFY(persistence.Save(settings, file.GetPath()));

	name.SetText("Server 2");
	ParamsSet smallSettings;
	smallSettings.SetEditableParameter("Name", &name);
	QVERIFY(persistence.Save(smallSettings, file.GetPath()));

	QCOMPARE(file.GetRows(), QString(R"(/ ParamsSet 1,/Name Text 1 {"text":"Server 2"})"));
	QCOMPARE(file.GetLinks(), QString("/ Name /Name Composition"));
}


void CSqliteParamsSetPersistenceTest::OneComponentSavesSeveralSetsTest()
{
	const CTestFile firstFile;
	const CTestFile secondFile;
	const CPersistence persistence;

	Mail firstMail("first.example.com");
	Mail secondMail("second.example.com");
	QVERIFY(persistence.Save(firstMail.paramsSet, firstFile.GetPath()));
	QVERIFY(persistence.Save(secondMail.paramsSet, secondFile.GetPath()));

	// The component does not know anything of the previous calls: only the file and the set decide
	Mail mail;
	QVERIFY(persistence.Load(mail.paramsSet, firstFile.GetPath()));
	QCOMPARE(mail.host.GetText(), QString("first.example.com"));
	QVERIFY(persistence.Load(mail.paramsSet, secondFile.GetPath()));
	QCOMPARE(mail.host.GetText(), QString("second.example.com"));
	QVERIFY(persistence.Save(mail.paramsSet, firstFile.GetPath()));
	QCOMPARE(firstFile.GetRows(), secondFile.GetRows());
}


void CSqliteParamsSetPersistenceTest::SetIsSavedInOtherThreadTest()
{
	const CTestFile file;
	const CPersistence persistence;

	// So does the automatic persistence with a store interval
	Mail storedMail("mail.example.com");
	bool isSaved = false;
	std::thread thread([&](){
		isSaved = persistence.Save(storedMail.paramsSet, file.GetPath());
	});
	thread.join();
	QVERIFY(isSaved);

	Mail mail;
	QVERIFY(persistence.Load(mail.paramsSet, file.GetPath()));
	QCOMPARE(mail.host.GetText(), QString("mail.example.com"));
}


void CSqliteParamsSetPersistenceTest::ObserverGetsOneNotificationTest()
{
	const CTestFile file;
	const CPersistence persistence;

	Mail storedMail("mail.example.com");
	storedMail.isEnabled.SetEnabled(true);
	QVERIFY(persistence.Save(storedMail.paramsSet, file.GetPath()));

	Mail mail;
	const CObserver observer(mail.paramsSet);
	QVERIFY(persistence.Load(mail.paramsSet, file.GetPath()));
	QCOMPARE(observer.count, 1);

	// Nothing is changed
	QVERIFY(persistence.Load(mail.paramsSet, file.GetPath()));
	QCOMPARE(observer.count, 1);

	QVERIFY(persistence.Save(mail.paramsSet, file.GetPath()));
	QCOMPARE(observer.count, 1);
}


void CSqliteParamsSetPersistenceTest::SettingsAreKeptByAutoPersistenceTest()
{
	const CTestFile file;

	{
		// The first start: the defaults are stored, then the change
		CAutoPersistenceProgram program(file.GetPath());
		QCOMPARE(program.GetName().GetText(), QString("Default"));
		QCOMPARE(file.GetRows(), QString(R"(/ ParamsSet 1,/Name Text 1 {"text":"Default"})"));

		program.GetName().SetText("Server 1");
		QCOMPARE(file.GetRows(), QString(R"(/ ParamsSet 1,/Name Text 1 {"text":"Server 1"})"));

		// The file did not exist
		QCOMPARE(program.GetProblems().size(), 1);
	}

	CAutoPersistenceProgram program(file.GetPath());
	QCOMPARE(program.GetName().GetText(), QString("Server 1"));
	QCOMPARE(program.GetProblems(), QStringList());
}


void CSqliteParamsSetPersistenceTest::NewParameterKeepsDefaultTest()
{
	const CTestFile file;
	const CPersistence persistence;

	TextParam storedName;
	storedName.SetText("Server 1");
	ParamsSet storedSettings;
	storedSettings.SetEditableParameter("Name", &storedName);
	QVERIFY(persistence.Save(storedSettings, file.GetPath()));

	// The new parameter is found first, the old one after it
	Mail mail("default.example.com");
	TextParam name;
	ParamsSet settings;
	settings.SetEditableParameter("Mail", &mail.paramsSet);
	settings.SetEditableParameter("Name", &name);
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(name.GetText(), QString("Server 1"));
	QCOMPARE(mail.host.GetText(), QString("default.example.com"));
	QCOMPARE(persistence.GetProblems(), QStringList());
}


void CSqliteParamsSetPersistenceTest::RemovedParameterIsIgnoredTest()
{
	const CTestFile file;
	const CPersistence persistence;

	Mail storedMail("mail.example.com");
	TextParam storedName;
	storedName.SetText("Server 1");
	ParamsSet storedSettings;
	storedSettings.SetEditableParameter("Mail", &storedMail.paramsSet);
	storedSettings.SetEditableParameter("Name", &storedName);
	QVERIFY(persistence.Save(storedSettings, file.GetPath()));

	TextParam name;
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(name.GetText(), QString("Server 1"));
	QCOMPARE(persistence.GetProblems(), QStringList());
}


void CSqliteParamsSetPersistenceTest::OldValueIsMigratedTest()
{
	const CTestFile file;
	const CSchemas schemas;

	TextParam name;
	name.SetText("Server 1");
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	QVERIFY(CPersistence(schemas.CreateType(1)).Save(settings, file.GetPath()));

	// The loading does not change the file, the next saving does
	const CPersistence persistence(schemas.CreateType(2));
	name.SetText("");
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(name.GetText(), QString("Server 1"));
	QCOMPARE(file.GetRows(), QString(R"(/ ParamsSet 1,/Name Versioned 1 {"text":"Server 1"})"));

	QVERIFY(persistence.Save(settings, file.GetPath()));
	QCOMPARE(file.GetRows(), QString(R"(/ ParamsSet 1,/Name Versioned 2 {"content":"Server 1"})"));
	QCOMPARE(persistence.GetProblems(), QStringList());
}


void CSqliteParamsSetPersistenceTest::MigrationIsDoneStepByStepTest()
{
	const CTestFile file;
	const CSchemas schemas;

	TextParam name;
	name.SetText("Server 1");
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	QVERIFY(CPersistence(schemas.CreateType(1)).Save(settings, file.GetPath()));

	const CPersistence persistence(schemas.CreateType(3));
	name.SetText("");
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(name.GetText(), QString("Server 1"));
	QCOMPARE(persistence.GetProblems(), QStringList());
}


void CSqliteParamsSetPersistenceTest::ParameterOfOtherTypeIsMigratedTest()
{
	const CTestFile file;
	const CPersistence persistence;

	TextParam portText;
	portText.SetText("8080");
	ParamsSet storedSettings;
	storedSettings.SetEditableParameter("Port", &portText);
	QVERIFY(persistence.Save(storedSettings, file.GetPath()));

	CTestNumberParam port(istd::CRange(0, 65535));
	ParamsSet settings;
	settings.SetEditableParameter("Port", &port);
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(port.GetValues()[0], 8080.0);
	QCOMPARE(persistence.GetProblems(), QStringList());
}


void CSqliteParamsSetPersistenceTest::MovedParameterKeepsValueTest()
{
	const CTestFile file;

	TextParam storedHost;
	storedHost.SetText("mail.example.com");
	ParamsSet storedSettings;
	storedSettings.SetEditableParameter("MailHost", &storedHost);
	QVERIFY(CPersistence().Save(storedSettings, file.GetPath()));

	// The parameter is in a set of its own now and has another ID
	const CPersistence persistence(imtdb::CStoredParamTypes::TypePtr(), "/MailHost", "/Mail/Host");
	Mail mail;
	ParamsSet settings;
	settings.SetEditableParameter("Mail", &mail.paramsSet);
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(mail.host.GetText(), QString("mail.example.com"));

	// The new place is used as soon as it is stored
	mail.host.SetText("new.example.com");
	QVERIFY(persistence.Save(settings, file.GetPath()));
	mail.host.SetText("");
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(mail.host.GetText(), QString("new.example.com"));
	QCOMPARE(persistence.GetProblems(), QStringList());
}


void CSqliteParamsSetPersistenceTest::MovedSetKeepsValuesTest()
{
	const CTestFile file;

	Mail storedMail("mail.example.com");
	storedMail.isEnabled.SetEnabled(true);
	ParamsSet storedSettings;
	storedSettings.SetEditableParameter("Mail", &storedMail.paramsSet);
	QVERIFY(CPersistence().Save(storedSettings, file.GetPath()));

	Mail mail;
	ParamsSet notifications;
	notifications.SetEditableParameter("Smtp", &mail.paramsSet);
	ParamsSet settings;
	settings.SetEditableParameter("Notifications", &notifications);

	const CPersistence persistence(imtdb::CStoredParamTypes::TypePtr(), "/Mail", "/Notifications/Smtp");
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(mail.host.GetText(), QString("mail.example.com"));
	QVERIFY(mail.isEnabled.IsEnabled());
	QCOMPARE(persistence.GetProblems(), QStringList());
}


void CSqliteParamsSetPersistenceTest::ParameterIsMovedFromReplacedSetTest()
{
	const CTestFile file;

	Mail storedMail("mail.example.com");
	ParamsSet storedSettings;
	storedSettings.SetEditableParameter("Mail", &storedMail.paramsSet);
	QVERIFY(CPersistence().Save(storedSettings, file.GetPath()));

	// The set is one text now, its parameter has another place
	TextParam mailText;
	mailText.SetText("Mail server");
	TextParam mailHost;
	ParamsSet settings;
	settings.SetEditableParameter("Mail", &mailText);
	settings.SetEditableParameter("MailHost", &mailHost);

	const CPersistence persistence(imtdb::CStoredParamTypes::TypePtr(), "/Mail/Host", "/MailHost");
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(mailHost.GetText(), QString("mail.example.com"));
	QCOMPARE(mailText.GetText(), QString("Mail server"));
}


void CSqliteParamsSetPersistenceTest::NotUsableValueConcernsOneParameterTest_data()
{
	QTest::addColumn<QString>("change");

	QTest::newRow("not JSON") << QString(R"("Value" = '{')");
	QTest::newRow("not an object") << QString(R"("Value" = '"text"')");
	QTest::newRow("other property") << QString(R"("Value" = '{"txt":"confidential"}')");
	QTest::newRow("newer version") << QString(R"("TypeVersion" = 2)");
	QTest::newRow("unknown type") << QString(R"("TypeId" = 'Unknown')");
	QTest::newRow("type without migration") << QString(R"("TypeId" = 'Enableable', "Value" = '{"isEnabled":true}')");
}


void CSqliteParamsSetPersistenceTest::NotUsableValueConcernsOneParameterTest()
{
	QFETCH(QString, change);

	const CTestFile file;
	const CPersistence persistence;

	Mail storedMail("mail.example.com");
	storedMail.isEnabled.SetEnabled(true);
	QVERIFY(persistence.Save(storedMail.paramsSet, file.GetPath()));
	QCOMPARE(file.Query(R"(UPDATE "Parameters" SET )" + change + R"( WHERE "Id" = '/Host')"), QString());

	// The other parameter is loaded, this one keeps its default and is reported without its value
	Mail mail("default.example.com");
	QVERIFY(persistence.Load(mail.paramsSet, file.GetPath()));
	QCOMPARE(mail.host.GetText(), QString("default.example.com"));
	QVERIFY(mail.isEnabled.IsEnabled());

	QCOMPARE(persistence.GetProblems().size(), 1);
	const QString problem = persistence.GetProblems().first();
	QVERIFY2(problem.contains("/Host: ") && !problem.contains("confidential"), qPrintable(problem));
}


void CSqliteParamsSetPersistenceTest::ChangeWithoutNewVersionIsNotStoredTest()
{
	const CTestFile file;
	const CSchemas schemas;
	const CPersistence persistence(schemas.CreateWrongType());

	TextParam name;
	name.SetText("confidential");
	EnableableParam isEnabled;
	isEnabled.SetEnabled(true);
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	settings.SetEditableParameter("IsEnabled", &isEnabled);
	QVERIFY(persistence.Save(settings, file.GetPath()));

	QCOMPARE(file.GetRows(), QString(R"(/ ParamsSet 1,/IsEnabled Enableable 1 {"isEnabled":true})"));
	QCOMPARE(file.GetLinks(), QString("/ IsEnabled /IsEnabled Composition"));
	QCOMPARE(persistence.GetProblems().size(), 1);
	const QString problem = persistence.GetProblems().first();
	QVERIFY2(problem.contains("/Name: ") && !problem.contains("confidential"), qPrintable(problem));
}


void CSqliteParamsSetPersistenceTest::SharedParameterIsOneRowTest()
{
	const CTestFile file;
	const CPersistence persistence;

	TextParam name;
	name.SetText("Server 1");
	ParamsSet admin;
	admin.SetEditableParameter("ServerName", &name);
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	settings.SetEditableParameter("Admin", &admin);
	QVERIFY(persistence.Save(settings, file.GetPath()));

	// The set 'Admin' is before 'Name', so it owns the parameter
	QCOMPARE(file.GetRows(), QString(R"(/ ParamsSet 1,/Admin ParamsSet 1,/Admin/ServerName Text 1 {"text":"Server 1"})"));
	QCOMPARE(
				file.GetLinks(),
				QString("/ Admin /Admin Composition,/ Name /Admin/ServerName Aggregation,/Admin ServerName /Admin/ServerName Composition"));

	name.SetText("");
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(name.GetText(), QString("Server 1"));
}


void CSqliteParamsSetPersistenceTest::SharedSetIsOneRowTest()
{
	const CTestFile file;
	const CPersistence persistence;

	Mail mail("mail.example.com");
	ParamsSet admin;
	admin.SetEditableParameter("Mail", &mail.paramsSet);
	ParamsSet settings;
	settings.SetEditableParameter("Admin", &admin);
	settings.SetEditableParameter("Mail", &mail.paramsSet);
	settings.SetEditableParameter("MailHost", &mail.host);
	QVERIFY(persistence.Save(settings, file.GetPath()));

	QCOMPARE(
				file.Query(R"(SELECT "Id" FROM "Parameters" ORDER BY 1)"),
				QString("/,/Admin,/Admin/Mail,/Admin/Mail/Host,/Admin/Mail/IsEnabled"));
	QCOMPARE(
				file.Query(R"(SELECT "ParameterId" || ' ' || "ChildId" FROM "ParameterLinks" WHERE "Kind" = 'Aggregation' ORDER BY 1)"),
				QString("Mail /Admin/Mail,MailHost /Admin/Mail/Host"));
}


void CSqliteParamsSetPersistenceTest::SharedParameterIsSplitTest()
{
	const CTestFile file;
	const CPersistence persistence;

	Mail storedMail("mail.example.com");
	ParamsSet storedSettings;
	storedSettings.SetEditableParameter("Info", &storedMail.paramsSet);
	storedSettings.SetEditableParameter("Report", &storedMail.paramsSet);
	QVERIFY(persistence.Save(storedSettings, file.GetPath()));

	// Both sets start with the shared values and are independent then
	Mail info;
	Mail report;
	ParamsSet settings;
	settings.SetEditableParameter("Info", &info.paramsSet);
	settings.SetEditableParameter("Report", &report.paramsSet);
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(info.host.GetText(), QString("mail.example.com"));
	QCOMPARE(report.host.GetText(), QString("mail.example.com"));

	report.host.SetText("report.example.com");
	QVERIFY(persistence.Save(settings, file.GetPath()));
	report.host.SetText("");
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(info.host.GetText(), QString("mail.example.com"));
	QCOMPARE(report.host.GetText(), QString("report.example.com"));
	QCOMPARE(file.Query(R"(SELECT DISTINCT "Kind" FROM "ParameterLinks")"), QString("Composition"));
}


void CSqliteParamsSetPersistenceTest::ParametersAreMergedTest()
{
	const CTestFile file;
	const CPersistence persistence;

	Mail info("info.example.com");
	Mail report("report.example.com");
	ParamsSet storedSettings;
	storedSettings.SetEditableParameter("Info", &info.paramsSet);
	storedSettings.SetEditableParameter("Report", &report.paramsSet);
	QVERIFY(persistence.Save(storedSettings, file.GetPath()));

	Mail mail;
	ParamsSet settings;
	settings.SetEditableParameter("Info", &mail.paramsSet);
	settings.SetEditableParameter("Report", &mail.paramsSet);
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(mail.host.GetText(), QString("info.example.com"));
}


void CSqliteParamsSetPersistenceTest::OwnerIsRemovedTest()
{
	const CTestFile file;
	const CPersistence persistence;

	Mail storedMail("mail.example.com");
	ParamsSet storedSettings;
	storedSettings.SetEditableParameter("Info", &storedMail.paramsSet);
	storedSettings.SetEditableParameter("Report", &storedMail.paramsSet);
	QVERIFY(persistence.Save(storedSettings, file.GetPath()));

	// The set that owned the parameters does not exist any more, the other one is the owner now
	Mail report;
	ParamsSet settings;
	settings.SetEditableParameter("Report", &report.paramsSet);
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(report.host.GetText(), QString("mail.example.com"));

	QVERIFY(persistence.Save(settings, file.GetPath()));
	QCOMPARE(
				file.GetLinks(),
				QString("/ Report /Report Composition,/Report Host /Report/Host Composition,/Report IsEnabled /Report/IsEnabled Composition"));
}


void CSqliteParamsSetPersistenceTest::SetThatContainsItselfTest()
{
	/// Without a model: the set would notify itself
	class CPart: public iprm::CParamsSet
	{
	public:
		explicit CPart(iprm::IParamsSet& parent)
			:m_parent(parent)
		{
		}

		// reimplemented (iprm::IParamsSet)
		virtual Ids GetParamIds(bool /*editableOnly*/) const override
		{
			return {"Parent"};
		}

		virtual iser::ISerializable* GetEditableParameter(const QByteArray& /*id*/) override
		{
			return &m_parent;
		}

	private:
		iprm::IParamsSet& m_parent;
	};

	const CTestFile file;
	const CPersistence persistence;

	TextParam name;
	name.SetText("Server 1");
	iprm::CParamsSet settings;
	CPart part(settings);
	settings.SetEditableParameter("Name", &name);
	settings.SetEditableParameter("Part", &part);
	QVERIFY(persistence.Save(settings, file.GetPath()));
	QCOMPARE(file.GetLinks(), QString("/ Name /Name Composition,/ Part /Part Composition,/Part Parent / Aggregation"));

	name.SetText("");
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(name.GetText(), QString("Server 1"));
}


void CSqliteParamsSetPersistenceTest::MissingFileIsNotLoadedTest()
{
	const CTestFile file;
	const CPersistence persistence;

	Mail mail("default.example.com");
	QVERIFY(!persistence.Load(mail.paramsSet, file.GetPath()));
	QCOMPARE(mail.host.GetText(), QString("default.example.com"));

	// A warning as from the other persistences, and the loading does not create the file
	QCOMPARE(persistence.GetProblems().size(), 1);
	QVERIFY(!QFile::exists(file.GetPath()));
}


void CSqliteParamsSetPersistenceTest::DamagedFileIsNotLoadedTest()
{
	const CTestFile file;
	const CPersistence persistence;

	const QByteArray content = QByteArray("This is not a database. ").repeated(100);
	QFile damagedFile(file.GetPath());
	QVERIFY(damagedFile.open(QIODevice::ReadWrite));
	QCOMPARE(damagedFile.write(content), content.size());
	QVERIFY(damagedFile.flush());

	Mail mail("default.example.com");
	QVERIFY(!persistence.Load(mail.paramsSet, file.GetPath()));
	QCOMPARE(mail.host.GetText(), QString("default.example.com"));
	QCOMPARE(persistence.GetProblems().size(), 1);

	QVERIFY(!persistence.Save(mail.paramsSet, file.GetPath()));
	QCOMPARE(persistence.GetProblems().size(), 2);
	QVERIFY(damagedFile.seek(0));
	QCOMPARE(damagedFile.readAll(), content);
}


void CSqliteParamsSetPersistenceTest::OtherTablesVersionIsNotLoadedTest()
{
	const CTestFile file;
	const CPersistence persistence;

	Mail storedMail("mail.example.com");
	QVERIFY(persistence.Save(storedMail.paramsSet, file.GetPath()));
	QCOMPARE(file.Query("PRAGMA user_version"), QString("1"));
	QCOMPARE(file.Query("PRAGMA user_version = 2"), QString());

	Mail mail("default.example.com");
	QVERIFY(!persistence.Load(mail.paramsSet, file.GetPath()));
	QCOMPARE(mail.host.GetText(), QString("default.example.com"));
	QCOMPARE(persistence.GetProblems().size(), 1);
}


void CSqliteParamsSetPersistenceTest::FailedSaveChangesNothingTest()
{
	const CTestFile file;
	const CPersistence persistence;

	Mail mail("mail.example.com");
	QVERIFY(persistence.Save(mail.paramsSet, file.GetPath()));
	const QString storedLinks = file.GetLinks();

	// The links can be removed, then the saving fails: a view cannot be removed as a table
	QCOMPARE(file.Query(R"(ALTER TABLE "Parameters" RENAME TO "OtherParameters")"), QString());
	QCOMPARE(file.Query(R"(CREATE VIEW "Parameters" AS SELECT * FROM "OtherParameters")"), QString());

	const QString storedRows = file.GetRows();
	mail.host.SetText("new.example.com");
	QVERIFY(!persistence.Save(mail.paramsSet, file.GetPath()));
	QCOMPARE(persistence.GetProblems().size(), 1);
	QCOMPARE(file.GetLinks(), storedLinks);
	QCOMPARE(file.GetRows(), storedRows);
}


void CSqliteParamsSetPersistenceTest::OtherObjectIsRefusedTest()
{
	const CTestFile file;
	const CPersistence persistence;

	const ParamsSet settings;
	const TextParam name;
	const QString filePath = file.GetPath();
	QVERIFY(persistence.GetInterface().IsOperationSupported(&settings, &filePath, ifile::IFileTypeInfo::QF_SAVE | ifile::IFileTypeInfo::QF_FILE));
	QVERIFY(!persistence.GetInterface().IsOperationSupported(&name, &filePath, ifile::IFileTypeInfo::QF_SAVE | ifile::IFileTypeInfo::QF_FILE));

	QVERIFY(!persistence.Save(name, filePath));
	QVERIFY(!QFile::exists(filePath));
}


void CSqliteParamsSetPersistenceTest::SecretIsNotStoredTest()
{
	const CTestFile file;
	const CPersistence persistence;

	CTestSecretParam storedSecret(true);
	storedSecret.SetText("confidential1");
	CTestSecretParam plainSecret(false);
	plainSecret.SetText("confidential2");
	CTestProtectedParam protectedSecret;
	protectedSecret.SetText("confidential3");
	ParamsSet settings;
	settings.SetEditableParameter("Password", &storedSecret);
	settings.SetEditableParameter("PlainPassword", &plainSecret);
	settings.SetEditableParameter("ProtectedPassword", &protectedSecret);
	QVERIFY(persistence.Save(settings, file.GetPath()));

	// Only the secrets without a store are a problem
	const QStringList problems = persistence.GetProblems();
	QCOMPARE(problems.size(), 2);
	QVERIFY2(problems[0].contains("/PlainPassword: "), qPrintable(problems[0]));
	QVERIFY2(problems[1].contains("/ProtectedPassword: "), qPrintable(problems[1]));
	QVERIFY(!problems.join(' ').contains("confidential"));

	QCOMPARE(file.GetRows(), QString("/ ParamsSet 1"));
	QCOMPARE(file.GetLinks(), QString());

	QFile savedFile(file.GetPath());
	QVERIFY(savedFile.open(QIODevice::ReadOnly));
	QVERIFY(!savedFile.readAll().contains("confidential"));

	// The loading does not touch them either
	QVERIFY(persistence.Load(settings, file.GetPath()));
	QCOMPARE(storedSecret.GetText(), QString("confidential1"));
	QCOMPARE(plainSecret.GetText(), QString("confidential2"));
}


void CSqliteParamsSetPersistenceTest::TemporaryParameterIsNotStoredTest()
{
	const CTestFile file;
	const CPersistence persistence;

	CTestTemporaryParam param;
	param.SetText("Text 1");
	ParamsSet settings;
	settings.SetEditableParameter("Status", &param);
	QVERIFY(persistence.Save(settings, file.GetPath()));
	QCOMPARE(file.GetRows(), QString("/ ParamsSet 1"));
	QCOMPARE(persistence.GetProblems(), QStringList());
}


void CSqliteParamsSetPersistenceTest::ParameterWithoutTypeIsReportedTest()
{
	class CUnknownParam: public iser::ISerializable
	{
	public:
		// reimplemented (iser::ISerializable)
		virtual bool Serialize(iser::IArchive& /*archive*/) override
		{
			return true;
		}
	};

	const CTestFile file;
	const CPersistence persistence;

	CUnknownParam param;
	TextParam name;
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	settings.SetEditableParameter("Unknown", &param);
	QVERIFY(persistence.Save(settings, file.GetPath()));
	QCOMPARE(persistence.GetProblems().size(), 1);
	QVERIFY2(persistence.GetProblems().first().contains("/Unknown: "), qPrintable(persistence.GetProblems().first()));
	QCOMPARE(file.GetLinks(), QString("/ Name /Name Composition"));
}


I_ADD_TEST(CSqliteParamsSetPersistenceTest);


