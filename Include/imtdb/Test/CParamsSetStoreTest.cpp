// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CParamsSetStoreTest.h"


// Qt includes
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QTemporaryDir>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

// ACF includes
#include <imod/CMultiModelDispatcherBase.h>
#include <imod/TModelWrap.h>
#include <iprm/CEnableableParam.h>
#include <iprm/CParamsSet.h>
#include <iprm/CTextParam.h>

// ACF-Solutions includes
#include <imeas/CSimpleNumericValue.h>

// ImtCore includes
#include <imtdb/CParamsSetStore.h>
#include <imtdb/IDatabaseEngine.h>
#include <imtdb/TStoredParamType.h>

// Test includes
#include "CEngines.h"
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


imtdb::StoredParamTypes GetVersionedTypes(int version, const QTemporaryDir& directory)
{
	const QByteArrayList schemas = {
				R"({"type": "object", "properties": {"text": {"type": "string"}}, "required": ["text"], "additionalProperties": false})",
				R"({"type": "object", "properties": {"content": {"type": "string"}}, "required": ["content"], "additionalProperties": false})",
				R"({"type": "object", "properties": {"content": {"type": "string"}, "length": {"type": "integer"}}, "required": ["content", "length"], "additionalProperties": false})"};
	for (int index = 0; index < schemas.size(); ++index){
		QFile file(directory.filePath(QStringLiteral("Versioned.%1.json").arg(index + 1)));
		if (!file.open(QIODevice::WriteOnly) || (file.write(schemas[index]) != schemas[index].size())){
			return imtdb::StoredParamTypes();
		}
	}

	return {std::make_shared<CVersionedTextType>(version, directory.path())};
}


bool Save(
			const imtdb::IDatabaseEngine& engine,
			const imtdb::CParamsSetStore::ParamsSetInfos& paramsSets,
			const imtdb::StoredParamTypes& types = imtdb::StoredParamTypes(),
			QStringList* problemsPtr = nullptr)
{
	QStringList problems;
	imtdb::CParamsSetStore store(engine, paramsSets, types);
	const bool retVal = store.EnsureTables(problems) && store.Load(problems) && store.Save(problems);
	if (problemsPtr != nullptr){
		*problemsPtr = problems;

		return retVal;
	}

	return retVal && problems.isEmpty();
}


/// Write the values that the parameters have now, whatever is stored: a program that changes all of them
bool SaveAll(
			const imtdb::IDatabaseEngine& engine,
			const imtdb::CParamsSetStore::ParamsSetInfos& paramsSets,
			const imtdb::StoredParamTypes& types = imtdb::StoredParamTypes())
{
	QStringList problems;
	imtdb::CParamsSetStore store(engine, paramsSets, types);

	return store.EnsureTables(problems) && store.Save(problems) && problems.isEmpty();
}


bool Load(
			const imtdb::IDatabaseEngine& engine,
			const imtdb::CParamsSetStore::ParamsSetInfos& paramsSets,
			const imtdb::StoredParamTypes& types = imtdb::StoredParamTypes(),
			QStringList* problemsPtr = nullptr)
{
	QStringList problems;
	imtdb::CParamsSetStore store(engine, paramsSets, types);
	const bool retVal = store.EnsureTables(problems) && store.Load(problems);
	if (problemsPtr != nullptr){
		*problemsPtr = problems;

		return retVal;
	}

	return retVal && problems.isEmpty();
}


/// The first value of a query, a list of the rows separated by ','
QString Query(const imtdb::IDatabaseEngine& engine, const QByteArray& query)
{
	QSqlError error;
	QSqlQuery result = engine.ExecSqlQuery(query, &error);
	if (error.type() != QSqlError::NoError){
		return error.text();
	}

	QStringList values;
	while (result.next()){
		values << result.value(0).toString();
	}

	return values.join(',');
}


/// All links as "<parent> <parameter> <kind>", without the parents that have a UUID
QString GetLinks(const imtdb::IDatabaseEngine& engine)
{
	return Query(engine, R"(SELECT CASE WHEN length("ParentId") = 36 THEN '*' ELSE "ParentId" END || ' ' || "ParameterId" || ' ' || "Kind" FROM "ParameterLinks" ORDER BY 1)");
}


} // anonymous namespace


void CParamsSetStoreTest::ParametersAreRestoredTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	{
		TextParam name;
		Mail mail;
		ParamsSet settings;
		settings.SetEditableParameter("Name", &name);
		settings.SetEditableParameter("Mail", &mail.paramsSet);

		name.SetText("Server 1");
		mail.host.SetText("mail.example.com");
		mail.isEnabled.SetEnabled(true);

		QVERIFY(Save(engine, {{"Settings", &settings}}));
	}

	TextParam name;
	Mail mail;
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	settings.SetEditableParameter("Mail", &mail.paramsSet);

	QVERIFY(Load(engine, {{"Settings", &settings}}));
	QCOMPARE(name.GetText(), QString("Server 1"));
	QCOMPARE(mail.host.GetText(), QString("mail.example.com"));
	QVERIFY(mail.isEnabled.IsEnabled());

	// Another set does not see them
	name.SetText("Other");
	QVERIFY(Load(engine, {{"OtherSettings", &settings}}));
	QCOMPARE(name.GetText(), QString("Other"));
}


void CParamsSetStoreTest::EveryParameterHasRowWithVersionTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	Mail mail("mail.example.com");
	ParamsSet settings;
	settings.SetEditableParameter("Mail", &mail.paramsSet);

	QVERIFY(Save(engine, {{"Settings", &settings}}));

	QCOMPARE(
				Query(engine, R"(SELECT "TypeId" || ' ' || "TypeVersion" || ' ' || ifnull("Value", '-') FROM "Parameters" ORDER BY "TypeId", "Id" = 'Settings')"),
				QString(R"(Enableable 1 {"isEnabled":false},ParamsSet 1 -,ParamsSet 1 -,Text 1 {"text":"mail.example.com"})"));
	QCOMPARE(GetLinks(engine), QString("* Host Composition,* IsEnabled Composition,Settings Mail Composition"));
}


void CParamsSetStoreTest::ObserverGetsOneNotificationTest()
{
	class CObserver: public imod::CMultiModelDispatcherBase
	{
	public:
		int count = 0;

	protected:
		virtual void OnModelChanged(int /*modelId*/, const istd::IChangeable::ChangeSet& /*changeSet*/) override
		{
			++count;
		}
	};

	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	Mail storedMail("mail.example.com");
	storedMail.isEnabled.SetEnabled(true);
	QVERIFY(Save(engine, {{"Mail", &storedMail.paramsSet}}));

	Mail mail;
	CObserver observer;
	QVERIFY(observer.RegisterModel(&mail.paramsSet));

	QVERIFY(Load(engine, {{"Mail", &mail.paramsSet}}));
	QCOMPARE(observer.count, 1);

	// Nothing is changed
	QVERIFY(Load(engine, {{"Mail", &mail.paramsSet}}));
	QCOMPARE(observer.count, 1);

	observer.UnregisterAllModels();
}


void CParamsSetStoreTest::NewParameterKeepsDefaultTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	TextParam name;
	name.SetText("Server 1");
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	QVERIFY(Save(engine, {{"Settings", &settings}}));

	// The new parameter is found first, the old one after it
	Mail mail("default.example.com");
	TextParam newName;
	ParamsSet newSettings;
	newSettings.SetEditableParameter("Mail", &mail.paramsSet);
	newSettings.SetEditableParameter("Name", &newName);

	QVERIFY(Save(engine, {{"Settings", &newSettings}}));
	QCOMPARE(newName.GetText(), QString("Server 1"));
	QCOMPARE(mail.host.GetText(), QString("default.example.com"));
	QCOMPARE(GetLinks(engine), QString("* Host Composition,* IsEnabled Composition,Settings Mail Composition,Settings Name Composition"));
}


void CParamsSetStoreTest::RemovedParameterKeepsRowTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	TextParam name;
	name.SetText("Server 1");
	TextParam comment;
	comment.SetText("Comment 1");
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	settings.SetEditableParameter("Comment", &comment);
	QVERIFY(Save(engine, {{"Settings", &settings}}));

	ParamsSet smallSettings;
	smallSettings.SetEditableParameter("Name", &name);
	name.SetText("Server 2");
	QVERIFY(SaveAll(engine, {{"Settings", &smallSettings}}));

	// The older program is started again
	comment.SetText("");
	QVERIFY(Load(engine, {{"Settings", &settings}}));
	QCOMPARE(name.GetText(), QString("Server 2"));
	QCOMPARE(comment.GetText(), QString("Comment 1"));
}


void CParamsSetStoreTest::OldValueIsMigratedTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();
	const QTemporaryDir schemas;

	TextParam name;
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);

	name.SetText("Server 1");
	QVERIFY(Save(engine, {{"Settings", &settings}}, GetVersionedTypes(1, schemas)));

	// Reading does not change the database, the next writing does
	name.SetText("");
	QVERIFY(Load(engine, {{"Settings", &settings}}, GetVersionedTypes(2, schemas)));
	QCOMPARE(name.GetText(), QString("Server 1"));
	QCOMPARE(Query(engine, R"(SELECT "TypeVersion" || "Value" FROM "Parameters" WHERE "TypeId" = 'Versioned')"), QString(R"(1{"text":"Server 1"})"));

	QVERIFY(Save(engine, {{"Settings", &settings}}, GetVersionedTypes(2, schemas)));
	QCOMPARE(Query(engine, R"(SELECT "TypeVersion" || "Value" FROM "Parameters" WHERE "TypeId" = 'Versioned')"), QString(R"(2{"content":"Server 1"})"));
}


void CParamsSetStoreTest::MigrationIsDoneStepByStepTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();
	const QTemporaryDir schemas;

	TextParam name;
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);

	name.SetText("Server 1");
	QVERIFY(Save(engine, {{"Settings", &settings}}, GetVersionedTypes(1, schemas)));

	name.SetText("");
	QVERIFY(Save(engine, {{"Settings", &settings}}, GetVersionedTypes(3, schemas)));
	QCOMPARE(name.GetText(), QString("Server 1"));
	QCOMPARE(Query(engine, R"(SELECT "TypeVersion" || "Value" FROM "Parameters" WHERE "TypeId" = 'Versioned')"), QString(R"(3{"content":"Server 1","length":8})"));
}


void CParamsSetStoreTest::ParameterOfOtherTypeIsMigratedTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	TextParam portText;
	portText.SetText("8080");
	ParamsSet settings;
	settings.SetEditableParameter("Port", &portText);
	QVERIFY(Save(engine, {{"Settings", &settings}}));

	CTestNumberParam port(istd::CRange(0, 65535));
	ParamsSet newSettings;
	newSettings.SetEditableParameter("Port", &port);
	QVERIFY(Save(engine, {{"Settings", &newSettings}}));
	QCOMPARE(port.GetValues()[0], 8080.0);
	QCOMPARE(Query(engine, R"(SELECT "TypeId" || "Value" FROM "Parameters" WHERE "Id" <> 'Settings')"), QString(R"(Number{"values":[8080]})"));
}


void CParamsSetStoreTest::RenamedParameterKeepsValueTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	TextParam host;
	host.SetText("mail.example.com");
	ParamsSet settings;
	settings.SetEditableParameter("MailHost", &host);
	QVERIFY(Save(engine, {{"Settings", &settings}}));

	// The parameter is in a set of its own now and has another name
	for (int start = 0; start < 2; ++start){
		Mail mail;
		ParamsSet newSettings;
		newSettings.SetEditableParameter("Mail", &mail.paramsSet);

		QStringList problems;
		imtdb::CParamsSetStore store(engine, {{"Settings", &newSettings}});
		store.SetMovedParameters({{"Settings/Mail/Host", "Settings/MailHost"}});
		QVERIFY(store.EnsureTables(problems));
		QVERIFY(store.Load(problems));
		QCOMPARE(mail.host.GetText(), start == 0 ? QString("mail.example.com") : QString("new.example.com"));

		mail.host.SetText("new.example.com");
		QVERIFY(store.Save(problems));
		QCOMPARE(problems, QStringList());

		QCOMPARE(Query(engine, R"(SELECT count(*) FROM "Parameters" WHERE "TypeId" = 'Text')"), QString("1"));
	}

	// The older program finds its value too
	QVERIFY(Load(engine, {{"Settings", &settings}}));
	QCOMPARE(host.GetText(), QString("new.example.com"));
}


void CParamsSetStoreTest::MovedSetKeepsValuesTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	Mail mail("mail.example.com");
	mail.isEnabled.SetEnabled(true);
	ParamsSet settings;
	settings.SetEditableParameter("Mail", &mail.paramsSet);
	QVERIFY(Save(engine, {{"Settings", &settings}}));

	Mail newMail;
	ParamsSet notifications;
	notifications.SetEditableParameter("Smtp", &newMail.paramsSet);
	ParamsSet newSettings;
	newSettings.SetEditableParameter("Notifications", &notifications);

	QStringList problems;
	imtdb::CParamsSetStore store(engine, {{"Settings", &newSettings}});
	store.SetMovedParameters({{"Settings/Notifications/Smtp", "Settings/Mail"}});
	QVERIFY(store.Load(problems));
	QVERIFY(store.Save(problems));
	QCOMPARE(problems, QStringList());
	QCOMPARE(newMail.host.GetText(), QString("mail.example.com"));
	QVERIFY(newMail.isEnabled.IsEnabled());
	QCOMPARE(Query(engine, R"(SELECT count(*) FROM "Parameters" WHERE "TypeId" = 'Text')"), QString("1"));
}


void CParamsSetStoreTest::ParameterIsMovedFromReplacedSetTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	Mail mail("mail.example.com");
	ParamsSet settings;
	settings.SetEditableParameter("Mail", &mail.paramsSet);
	QVERIFY(Save(engine, {{"Settings", &settings}}));

	// The set is one text now, its parameter has another place
	TextParam mailText;
	mailText.SetText("Mail server");
	TextParam mailHost;
	ParamsSet newSettings;
	newSettings.SetEditableParameter("Mail", &mailText);
	newSettings.SetEditableParameter("MailHost", &mailHost);

	QStringList problems;
	imtdb::CParamsSetStore store(engine, {{"Settings", &newSettings}});
	store.SetMovedParameters({{"Settings/MailHost", "Settings/Mail/Host"}});
	QVERIFY(store.Load(problems));
	QCOMPARE(mailHost.GetText(), QString("mail.example.com"));

	// The row of the set is not used for the text until this is changed
	problems.clear();
	mailText.SetText("New mail server");
	QVERIFY(store.Save(problems));
	QCOMPARE(problems, QStringList());
	QCOMPARE(GetLinks(engine), QString("Settings Mail Composition,Settings MailHost Composition"));
	QCOMPARE(
				Query(engine, R"(SELECT "Value" FROM "Parameters" WHERE "TypeId" <> 'ParamsSet' ORDER BY 1)"),
				QString(R"({"text":"New mail server"},{"text":"mail.example.com"})"));
}


void CParamsSetStoreTest::NotUsableValueConcernsOneParameterTest_data()
{
	QTest::addColumn<QByteArray>("change");

	QTest::newRow("not JSON") << QByteArray(R"("Value" = '{')");
	QTest::newRow("not an object") << QByteArray(R"("Value" = '"text"')");
	QTest::newRow("other property") << QByteArray(R"("Value" = '{"txt":"confidential"}')");
	QTest::newRow("newer version") << QByteArray(R"("TypeVersion" = 2)");
	QTest::newRow("unknown type") << QByteArray(R"("TypeId" = 'Unknown')");
	QTest::newRow("type without migration") << QByteArray(R"("TypeId" = 'Enableable', "Value" = '{"isEnabled":true}')");
}


void CParamsSetStoreTest::NotUsableValueConcernsOneParameterTest()
{
	QFETCH(QByteArray, change);

	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	Mail storedMail("mail.example.com");
	storedMail.isEnabled.SetEnabled(true);
	QVERIFY(Save(engine, {{"Mail", &storedMail.paramsSet}}));

	const QByteArray condition = R"( WHERE "Id" = (SELECT "ChildId" FROM "ParameterLinks" WHERE "ParameterId" = 'Host'))";
	const QByteArray rowQuery = R"(SELECT "TypeId" || "TypeVersion" || "Value" FROM "Parameters")" + condition;
	QCOMPARE(Query(engine, R"(UPDATE "Parameters" SET )" + change + condition), QString());
	const QString storedRow = Query(engine, rowQuery);

	// The other parameter is read, this one keeps its default and is reported without its value
	Mail mail("default.example.com");
	QStringList problems;
	imtdb::CParamsSetStore store(engine, {{"Mail", &mail.paramsSet}});
	QVERIFY(store.Load(problems));
	QCOMPARE(problems.size(), 1);
	QVERIFY2(problems.first().startsWith("Mail/Host: ") && !problems.first().contains("confidential"), qPrintable(problems.first()));
	QCOMPARE(mail.host.GetText(), QString("default.example.com"));
	QVERIFY(mail.isEnabled.IsEnabled());

	// The row can be of use for a newer program, it stays until the parameter gets a new value
	mail.isEnabled.SetEnabled(false);
	QVERIFY(store.Save(problems));
	QCOMPARE(Query(engine, rowQuery), storedRow);

	mail.host.SetText("new.example.com");
	QVERIFY(store.Save(problems));
	QCOMPARE(Query(engine, rowQuery), QString(R"(Text1{"text":"new.example.com"})"));
}


void CParamsSetStoreTest::ChangeWithoutNewVersionIsNotStoredTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();
	const QTemporaryDir schemas;

	TextParam name;
	name.SetText("Server 1");
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	QVERIFY(Save(engine, {{"Settings", &settings}}, GetVersionedTypes(1, schemas)));

	// The value of version 2 is written as version 1: somebody forgot to increase the version
	class CWrongType: public CVersionedTextType
	{
	public:
		explicit CWrongType(const QString& schemaDirectory): CVersionedTextType(1, schemaDirectory){}

	protected:
		virtual void ReadParam(const iprm::ITextParam& param, QJsonObject& value) const override
		{
			value.insert("content", param.GetText());
		}
	};

	name.SetText("Server 2");
	QStringList problems;
	imtdb::CParamsSetStore store(engine, {{"Settings", &settings}}, {std::make_shared<CWrongType>(schemas.path())});
	QVERIFY(store.Save(problems));
	QCOMPARE(problems.size(), 1);
	QCOMPARE(Query(engine, R"(SELECT "Value" FROM "Parameters" WHERE "TypeId" = 'Versioned')"), QString(R"({"text":"Server 1"})"));
}


void CParamsSetStoreTest::SharedParameterIsOneRowTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	TextParam name;
	name.SetText("Server 1");
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	ParamsSet adminSettings;
	adminSettings.SetEditableParameter("ServerName", &name);

	QVERIFY(Save(engine, {{"Settings", &settings}, {"AdminSettings", &adminSettings}}));
	QCOMPARE(Query(engine, R"(SELECT "Value" FROM "Parameters" WHERE "TypeId" = 'Text')"), QString(R"({"text":"Server 1"})"));
	QCOMPARE(GetLinks(engine), QString("AdminSettings ServerName Aggregation,Settings Name Composition"));

	// Each set alone finds the parameter
	TextParam otherName;
	ParamsSet otherSettings;
	otherSettings.SetEditableParameter("ServerName", &otherName);
	QVERIFY(Load(engine, {{"AdminSettings", &otherSettings}}));
	QCOMPARE(otherName.GetText(), QString("Server 1"));
}


void CParamsSetStoreTest::SharedSetIsOneRowTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	Mail mail("mail.example.com");
	ParamsSet settings;
	settings.SetEditableParameter("Mail", &mail.paramsSet);
	ParamsSet adminSettings;
	adminSettings.SetEditableParameter("Mail", &mail.paramsSet);
	adminSettings.SetEditableParameter("MailHost", &mail.host);

	QVERIFY(Save(engine, {{"Settings", &settings}, {"AdminSettings", &adminSettings}}));
	QCOMPARE(
				GetLinks(engine),
				QString("* Host Composition,* IsEnabled Composition,AdminSettings Mail Aggregation,AdminSettings MailHost Aggregation,Settings Mail Composition"));
	QCOMPARE(Query(engine, R"(SELECT count(*) FROM "Parameters" WHERE "TypeId" = 'Text')"), QString("1"));
}


void CParamsSetStoreTest::SetOfStoreIsNotOwnedByOtherSetTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	Mail mail("mail.example.com");
	ParamsSet settings;
	settings.SetEditableParameter("Mail", &mail.paramsSet);

	const imtdb::CParamsSetStore::ParamsSetInfos paramsSets = {{"Settings", &settings}, {"Mail", &mail.paramsSet}};
	QVERIFY(Save(engine, paramsSets));
	QCOMPARE(GetLinks(engine), QString("Mail Host Composition,Mail IsEnabled Composition,Settings Mail Aggregation"));

	// The set gets another mail server, the one with its own ID stays
	Mail otherMail("other.example.com");
	ParamsSet newSettings;
	newSettings.SetEditableParameter("Mail", &otherMail.paramsSet);
	QVERIFY(SaveAll(engine, {{"Settings", &newSettings}, {"Mail", &mail.paramsSet}}));
	QCOMPARE(
				Query(engine, R"(SELECT "Value" FROM "Parameters" WHERE "TypeId" = 'Text' ORDER BY 1)"),
				QString(R"({"text":"mail.example.com"},{"text":"other.example.com"})"));
}


void CParamsSetStoreTest::SharedParameterIsSplitTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	TextParam name;
	name.SetText("Server 1");
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	ParamsSet adminSettings;
	adminSettings.SetEditableParameter("Name", &name);
	QVERIFY(Save(engine, {{"Settings", &settings}, {"AdminSettings", &adminSettings}}));

	// Both parameters start with the shared value and are independent then
	TextParam firstName;
	TextParam secondName;
	ParamsSet newSettings;
	newSettings.SetEditableParameter("Name", &firstName);
	ParamsSet newAdminSettings;
	newAdminSettings.SetEditableParameter("Name", &secondName);

	const imtdb::CParamsSetStore::ParamsSetInfos paramsSets = {{"Settings", &newSettings}, {"AdminSettings", &newAdminSettings}};
	QStringList problems;
	imtdb::CParamsSetStore store(engine, paramsSets);
	QVERIFY(store.Load(problems));
	QCOMPARE(firstName.GetText(), QString("Server 1"));
	QCOMPARE(secondName.GetText(), QString("Server 1"));

	secondName.SetText("Server 2");
	QVERIFY(store.Save(problems));
	QCOMPARE(problems, QStringList());
	QCOMPARE(GetLinks(engine), QString("AdminSettings Name Composition,Settings Name Composition"));

	secondName.SetText("");
	QVERIFY(Load(engine, paramsSets));
	QCOMPARE(firstName.GetText(), QString("Server 1"));
	QCOMPARE(secondName.GetText(), QString("Server 2"));
}


void CParamsSetStoreTest::ParametersAreMergedTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	Mail firstMail("first.example.com");
	Mail secondMail("second.example.com");
	ParamsSet settings;
	settings.SetEditableParameter("Mail", &firstMail.paramsSet);
	ParamsSet adminSettings;
	adminSettings.SetEditableParameter("Mail", &secondMail.paramsSet);
	QVERIFY(Save(engine, {{"Settings", &settings}, {"AdminSettings", &adminSettings}}));
	QCOMPARE(Query(engine, R"(SELECT count(*) FROM "Parameters")"), QString("8"));

	Mail mail;
	ParamsSet newSettings;
	newSettings.SetEditableParameter("Mail", &mail.paramsSet);
	ParamsSet newAdminSettings;
	newAdminSettings.SetEditableParameter("Mail", &mail.paramsSet);
	QVERIFY(Save(engine, {{"Settings", &newSettings}, {"AdminSettings", &newAdminSettings}}));
	QCOMPARE(mail.host.GetText(), QString("first.example.com"));

	// The second mail server is removed with its parameters
	QCOMPARE(Query(engine, R"(SELECT count(*) FROM "Parameters")"), QString("5"));
	QCOMPARE(
				GetLinks(engine),
				QString("* Host Composition,* IsEnabled Composition,AdminSettings Mail Aggregation,Settings Mail Composition"));
}


void CParamsSetStoreTest::OwnerIsRemovedTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	TextParam name;
	name.SetText("Server 1");
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	ParamsSet adminSettings;
	adminSettings.SetEditableParameter("Name", &name);
	QVERIFY(Save(engine, {{"Settings", &settings}, {"AdminSettings", &adminSettings}}));

	// The owner does not have the parameter any more: the other set is the owner now
	TextParam newName;
	ParamsSet newSettings;
	ParamsSet newAdminSettings;
	newAdminSettings.SetEditableParameter("Name", &newName);
	QVERIFY(Save(engine, {{"Settings", &newSettings}, {"AdminSettings", &newAdminSettings}}));
	QCOMPARE(newName.GetText(), QString("Server 1"));
	QCOMPARE(GetLinks(engine), QString("AdminSettings Name Composition,Settings Name Aggregation"));
}


void CParamsSetStoreTest::ReplacedSetIsRemovedWithOwnedParametersTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	Mail mail("mail.example.com");
	ParamsSet settings;
	settings.SetEditableParameter("Mail", &mail.paramsSet);
	ParamsSet adminSettings;
	adminSettings.SetEditableParameter("MailHost", &mail.host);
	QVERIFY(Save(engine, {{"Settings", &settings}, {"AdminSettings", &adminSettings}}));

	// The set is one text now; a part of the old set is still used by the other one
	TextParam mailText;
	mailText.SetText("smtp://mail.example.com");
	ParamsSet newSettings;
	newSettings.SetEditableParameter("Mail", &mailText);
	QVERIFY(SaveAll(engine, {{"Settings", &newSettings}, {"AdminSettings", &adminSettings}}));
	QCOMPARE(GetLinks(engine), QString("AdminSettings MailHost Composition,Settings Mail Composition"));
	QCOMPARE(
				Query(engine, R"(SELECT "Value" FROM "Parameters" WHERE "TypeId" <> 'ParamsSet' ORDER BY 1)"),
				QString(R"({"text":"mail.example.com"},{"text":"smtp://mail.example.com"})"));
}


void CParamsSetStoreTest::SetThatContainsItselfTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	// Without a model: the set would notify itself
	TextParam name;
	name.SetText("Server 1");
	iprm::CParamsSet part;
	iprm::CParamsSet settings;
	part.SetEditableParameter("Name", &name);

	class CPartWithParent: public iprm::CParamsSet
	{
	public:
		explicit CPartWithParent(iprm::IParamsSet& parent): m_parent(parent){}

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

	CPartWithParent partWithParent(settings);
	settings.SetEditableParameter("Name", &name);
	settings.SetEditableParameter("Part", &partWithParent);

	QVERIFY(Save(engine, {{"Settings", &settings}}));
	QCOMPARE(GetLinks(engine), QString("* Parent Aggregation,Settings Name Composition,Settings Part Composition"));

	name.SetText("");
	QVERIFY(Load(engine, {{"Settings", &settings}}));
	QCOMPARE(name.GetText(), QString("Server 1"));
}


void CParamsSetStoreTest::OnlyChangedParametersAreWrittenTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	Mail firstMail("mail.example.com");
	Mail secondMail;
	QStringList problems;
	imtdb::CParamsSetStore firstStore(engine, {{"Mail", &firstMail.paramsSet}});
	imtdb::CParamsSetStore secondStore(engine, {{"Mail", &secondMail.paramsSet}});
	QVERIFY(firstStore.EnsureTables(problems));
	QVERIFY(firstStore.Load(problems));
	QVERIFY(firstStore.Save(problems));
	QVERIFY(secondStore.Load(problems));
	QCOMPARE(secondMail.host.GetText(), QString("mail.example.com"));

	// Each program changes another parameter and has the old value of the other one
	firstMail.host.SetText("new.example.com");
	QVERIFY(firstStore.Save(problems));
	secondMail.isEnabled.SetEnabled(true);
	QVERIFY(secondStore.Save(problems));
	QCOMPARE(problems, QStringList());

	Mail mail;
	QVERIFY(Load(engine, {{"Mail", &mail.paramsSet}}));
	QCOMPARE(mail.host.GetText(), QString("new.example.com"));
	QVERIFY(mail.isEnabled.IsEnabled());
}


void CParamsSetStoreTest::ChangesOfOtherProgramAreFoundTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	Mail mail;
	QStringList problems;
	imtdb::CParamsSetStore store(engine, {{"Mail", &mail.paramsSet}});
	QVERIFY(store.EnsureTables(problems));
	QVERIFY(store.Load(problems));
	mail.host.SetText("mail.example.com");
	QVERIFY(store.Save(problems));

	// The own change is not one of another program
	bool isChanged = true;
	QVERIFY(store.CheckForChanges(isChanged, problems));
	QVERIFY(!isChanged);

	{
		QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", "OtherProgram");
		database.setDatabaseName(engines.GetConfiguredDatabasePath());
		QVERIFY(database.open());
		QSqlQuery query(database);
		QVERIFY2(query.exec(R"(UPDATE "Parameters" SET "Value" = '{"text":"other.example.com"}' WHERE "TypeId" = 'Text')"), qPrintable(query.lastError().text()));
	}
	QSqlDatabase::removeDatabase("OtherProgram");

	QVERIFY(store.CheckForChanges(isChanged, problems));
	QVERIFY(isChanged);
	QVERIFY(store.Load(problems));
	QCOMPARE(mail.host.GetText(), QString("other.example.com"));

	QVERIFY(store.CheckForChanges(isChanged, problems));
	QVERIFY(!isChanged);
	QCOMPARE(problems, QStringList());
}


void CParamsSetStoreTest::SaveWithoutChangesWritesNothingTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	Mail mail;
	QVERIFY(Save(engine, {{"Mail", &mail.paramsSet}}));

	const QString changes = Query(engine, "SELECT total_changes()");
	QVERIFY(Save(engine, {{"Mail", &mail.paramsSet}}));
	QCOMPARE(Query(engine, "SELECT total_changes()"), changes);
}


void CParamsSetStoreTest::FailedSaveChangesNothingTest()
{
	CEngines engines({{"BusyTimeoutMs", 0}});
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	Mail mail("mail.example.com");
	QStringList problems;
	imtdb::CParamsSetStore store(engine, {{"Mail", &mail.paramsSet}});
	QVERIFY(store.EnsureTables(problems));
	QVERIFY(store.Save(problems));

	mail.host.SetText("new.example.com");

	{
		// Another program writes
		QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", "OtherProgram");
		database.setDatabaseName(engines.GetConfiguredDatabasePath());
		QVERIFY(database.open());
		QSqlQuery query(database);
		QVERIFY(query.exec("BEGIN IMMEDIATE"));

		QVERIFY(!store.Save(problems));
		QVERIFY(!problems.isEmpty());
		QVERIFY(!engine.IsTransactionActive());

		QVERIFY(query.exec("ROLLBACK"));
	}
	QSqlDatabase::removeDatabase("OtherProgram");

	// The change is not forgotten
	QCOMPARE(Query(engine, R"(SELECT "Value" FROM "Parameters" WHERE "TypeId" = 'Text')"), QString(R"({"text":"mail.example.com"})"));
	problems.clear();
	QVERIFY(store.Save(problems));
	QCOMPARE(problems, QStringList());
	QCOMPARE(Query(engine, R"(SELECT "Value" FROM "Parameters" WHERE "TypeId" = 'Text')"), QString(R"({"text":"new.example.com"})"));
}


void CParamsSetStoreTest::SecretIsNotStoredTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	CTestSecretParam storedSecret(true);
	storedSecret.SetText("confidential1");
	CTestSecretParam plainSecret(false);
	plainSecret.SetText("confidential2");
	ParamsSet settings;
	settings.SetEditableParameter("Password", &storedSecret);
	settings.SetEditableParameter("PlainPassword", &plainSecret);
	CTestProtectedParam protectedSecret;
	protectedSecret.SetText("confidential3");
	settings.SetEditableParameter("ProtectedPassword", &protectedSecret);

	QStringList problems;
	imtdb::CParamsSetStore store(engine, {{"Settings", &settings}});
	QVERIFY(store.EnsureTables(problems));
	QVERIFY(store.Save(problems));

	// Only the secrets without a store are a problem
	QCOMPARE(problems.size(), 2);
	QVERIFY2(problems[0].startsWith("Settings/PlainPassword: "), qPrintable(problems[0]));
	QVERIFY2(problems[1].startsWith("Settings/ProtectedPassword: "), qPrintable(problems[1]));
	QVERIFY(!problems.join(' ').contains("confidential"));

	QCOMPARE(Query(engine, R"(SELECT "Id" FROM "Parameters")"), QString("Settings"));
	QCOMPARE(GetLinks(engine), QString());

	// The reading does not touch it either
	QVERIFY(store.Load(problems));
	QCOMPARE(storedSecret.GetText(), QString("confidential1"));
	QCOMPARE(plainSecret.GetText(), QString("confidential2"));
}


void CParamsSetStoreTest::TemporaryParameterIsNotStoredTest()
{
	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	CTestTemporaryParam param;
	param.SetText("Text 1");
	ParamsSet settings;
	settings.SetEditableParameter("Status", &param);

	QVERIFY(Save(engine, {{"Settings", &settings}}));
	QCOMPARE(Query(engine, R"(SELECT "Id" FROM "Parameters")"), QString("Settings"));
}


void CParamsSetStoreTest::ParameterWithoutTypeIsReportedTest()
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

	CEngines engines;
	const imtdb::IDatabaseEngine& engine = *engines.GetConfiguredEngine();

	CUnknownParam param;
	TextParam name;
	ParamsSet settings;
	settings.SetEditableParameter("Name", &name);
	settings.SetEditableParameter("Unknown", &param);

	QStringList problems;
	imtdb::CParamsSetStore store(engine, {{"Settings", &settings}});
	QVERIFY(store.EnsureTables(problems));
	QVERIFY(store.Save(problems));
	QCOMPARE(problems.size(), 1);
	QVERIFY2(problems.first().startsWith("Settings/Unknown: "), qPrintable(problems.first()));
	QCOMPARE(GetLinks(engine), QString("Settings Name Composition"));
}


void CParamsSetStoreTest::OtherDatabaseIsRefusedTest()
{
	class CPostgresEngine: virtual public imtdb::IDatabaseEngine
	{
	public:
		// reimplemented (imtdb::IDatabaseEngine)
		virtual bool BeginTransaction() const override { return false; }
		virtual bool FinishTransaction() const override { return false; }
		virtual bool CancelTransaction() const override { return false; }
		virtual bool IsTransactionActive() const override { return false; }
		virtual QByteArray GetDatabaseDriverId() const override { return "QPSQL"; }
		virtual QSqlQuery ExecSqlQuery(const QByteArray&, QSqlError*, bool) const override { return QSqlQuery(); }
		virtual QSqlQuery ExecSqlQuery(const QByteArray&, const QVariantMap&, QSqlError*, bool) const override { return QSqlQuery(); }
		virtual QSqlQuery ExecSqlQueryFromFile(const QString&, QSqlError*, bool) const override { return QSqlQuery(); }
		virtual QSqlQuery ExecSqlQueryFromFile(const QString&, const QVariantMap&, QSqlError*, bool) const override { return QSqlQuery(); }
	};

	const CPostgresEngine engine;
	ParamsSet settings;
	QStringList problems;
	const imtdb::CParamsSetStore store(engine, {{"Settings", &settings}});
	QVERIFY(!store.EnsureTables(problems));
	QCOMPARE(problems.size(), 1);
}


I_ADD_TEST(CParamsSetStoreTest);


