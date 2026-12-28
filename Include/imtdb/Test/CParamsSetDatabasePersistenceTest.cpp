// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CParamsSetDatabasePersistenceTest.h"


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

// ACF includes
#include <iattr/TAttribute.h>
#include <icomp/CRegistryElement.h>
#include <ifile/CCompactXmlFileWriteArchive.h>
#include <ilog/IMessageConsumer.h>
#include <ilog/IMessageContainer.h>
#include <iprm/CEnableableParam.h>
#include <iprm/CParamsSet.h>
#include <iprm/CTextParam.h>

// Test includes
#include <GeneratedFiles/imtdbTest/CSettingsPersistenceTest.h>


namespace
{


/// A program with settings: it runs from the constructor to the destructor
class CProgram
{
public:
	explicit CProgram(const QString& databasePath, const QString& importPath = QString(), double reloadInterval = 0)
		:m_databaseFileName(QFileInfo(databasePath).fileName())
	{
		// The paths of the composition are relative to the working directory
		SetSetting("DatabasePath", QDir::current().relativeFilePath(databasePath));
		SetSetting("ImportPath", importPath.isEmpty() ? QString() : QDir::current().relativeFilePath(importPath));
		SetSetting("ReloadInterval", reloadInterval);

		m_compositionPtr = std::make_unique<CSettingsPersistenceTest>(&m_settingsElement);
	}

	~CProgram()
	{
		m_compositionPtr.reset();

		const QStringList names = QSqlDatabase::connectionNames();
		for (const QString& name : names){
			if (name.startsWith(m_databaseFileName)){
				{
					QSqlDatabase database = QSqlDatabase::database(name, false);
					database.close();
				}

				QSqlDatabase::removeDatabase(name);
			}
		}
	}

	iprm::ITextParam& GetText(const QByteArray& componentId)
	{
		return *m_compositionPtr->GetInterface<iprm::ITextParam>(componentId);
	}

	iprm::IEnableableParam& GetEnableable(const QByteArray& componentId)
	{
		return *m_compositionPtr->GetInterface<iprm::IEnableableParam>(componentId);
	}

	/// Messages of the log that are worse than an information, without the ones of the engine
	QStringList GetProblems()
	{
		QStringList problems;
		const ilog::IMessageContainer* logPtr = m_compositionPtr->GetInterface<ilog::IMessageContainer>("Log");
		const ilog::IMessageContainer::Messages messages = logPtr->GetMessages();
		for (const ilog::IMessageConsumer::MessagePtr& messagePtr : messages){
			if (messagePtr->GetInformationCategory() >= istd::IInformationProvider::IC_WARNING){
				problems << messagePtr->GetInformationDescription();
			}
		}

		return problems;
	}

private:
	template <class Value>
	void SetSetting(const QByteArray& attributeId, const Value& value)
	{
		icomp::IRegistryElement::AttributeInfo* infoPtr = m_settingsElement.InsertAttributeInfo(attributeId, iattr::TAttribute<Value>::GetTypeName());
		infoPtr->attributePtr.SetPtr(new iattr::TAttribute<Value>(value));
	}

private:
	QString m_databaseFileName;
	icomp::CRegistryElement m_settingsElement;
	std::unique_ptr<CSettingsPersistenceTest> m_compositionPtr;
};


/// Access to the database from outside
QString Query(const QString& databasePath, const QString& queryText)
{
	QStringList values;
	{
		QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", "Test");
		database.setDatabaseName(databasePath);
		if (!database.open()){
			values << database.lastError().text();
		}
		else{
			QSqlQuery query(database);
			if (!query.exec(queryText)){
				values << query.lastError().text();
			}

			while (query.next()){
				values << query.value(0).toString();
			}
		}
	}

	QSqlDatabase::removeDatabase("Test");

	return values.join(',');
}


/// File of the previous persistence with the server name "Imported" and the mail host "imported.example.com"
bool WritePreviousFile(const QString& filePath)
{
	iprm::CTextParam serverName;
	serverName.SetText("Imported");
	iprm::CTextParam mailHost;
	mailHost.SetText("imported.example.com");
	iprm::CEnableableParam isMailEnabled;
	isMailEnabled.SetEnabled(true);
	iprm::CTextParam password;

	iprm::CParamsSet mail;
	mail.SetEditableParameter("Host", &mailHost);
	mail.SetEditableParameter("IsEnabled", &isMailEnabled);

	iprm::CParamsSet settings;
	settings.SetEditableParameter("ServerName", &serverName);
	settings.SetEditableParameter("Mail", &mail);
	settings.SetEditableParameter("DatabasePassword", &password);

	ifile::CCompactXmlFileWriteArchive archive(filePath);

	return settings.Serialize(archive);
}


} // anonymous namespace


void CParamsSetDatabasePersistenceTest::SettingsAreRestoredTest()
{
	const QTemporaryDir directory;
	const QString databasePath = directory.filePath("Settings1.db");

	{
		CProgram program(databasePath);
		QCOMPARE(program.GetText("ServerName").GetText(), QString("Server"));

		// The defaults are written at the start, a change is written in the next turn of the event loop
		QCoreApplication::processEvents();
		QCOMPARE(Query(databasePath, R"(SELECT count(*) FROM "Parameters")"), QString("6"));

		program.GetText("ServerName").SetText("Server 1");
		QCoreApplication::processEvents();
		QCOMPARE(Query(databasePath, R"(SELECT count(*) FROM "Parameters" WHERE "Value" LIKE '%Server 1%')"), QString("1"));

		// The last change is written when the program ends
		program.GetEnableable("IsMailEnabled").SetEnabled(true);
	}

	CProgram program(databasePath);
	QCOMPARE(program.GetText("ServerName").GetText(), QString("Server 1"));
	QCOMPARE(program.GetText("MailHost").GetText(), QString("localhost"));
	QVERIFY(program.GetEnableable("IsMailEnabled").IsEnabled());
	QCOMPARE(program.GetProblems(), QStringList());
}


void CParamsSetDatabasePersistenceTest::DirectoryIsCreatedTest()
{
	const QTemporaryDir directory;
	const QString databasePath = directory.filePath("Company/Product/Settings2.db");

	const CProgram program(databasePath);
	QCoreApplication::processEvents();
	QVERIFY(QFile::exists(databasePath));
}


void CParamsSetDatabasePersistenceTest::SetsShareParametersTest()
{
	const QTemporaryDir directory;
	const QString databasePath = directory.filePath("Settings3.db");

	const CProgram program(databasePath);
	QCoreApplication::processEvents();

	QCOMPARE(
				Query(databasePath, R"(SELECT "ParentId" || ' ' || "Kind" FROM "ParameterLinks" WHERE "ParameterId" = 'Mail' ORDER BY 1)"),
				QString("AdminSettings Aggregation,Settings Composition"));
	QCOMPARE(Query(databasePath, R"(SELECT count(DISTINCT "ChildId") FROM "ParameterLinks" WHERE "ParameterId" = 'Mail')"), QString("1"));
}


void CParamsSetDatabasePersistenceTest::ChangesAreWrittenTogetherTest()
{
	const QTemporaryDir directory;
	const QString databasePath = directory.filePath("Settings4.db");

	CProgram program(databasePath);
	QCoreApplication::processEvents();

	// The number of the transactions that changed the file
	QFile file(databasePath);
	QVERIFY(file.open(QIODevice::ReadOnly));
	const auto getChangeCounter = [&file](){
		file.seek(24);

		return file.read(4).toHex().toInt(nullptr, 16);
	};
	const int counter = getChangeCounter();

	program.GetText("ServerName").SetText("Server 1");
	program.GetText("MailHost").SetText("mail.example.com");
	program.GetText("ServerName").SetText("Server 2");
	QCoreApplication::processEvents();

	QCOMPARE(getChangeCounter(), counter + 1);

	QCoreApplication::processEvents();
	QCOMPARE(getChangeCounter(), counter + 1);
}


void CParamsSetDatabasePersistenceTest::ChangeOfOtherProgramIsReadTest()
{
	const QTemporaryDir directory;
	const QString databasePath = directory.filePath("Settings5.db");

	CProgram program(databasePath, QString(), 0.05);
	QCoreApplication::processEvents();

	QCOMPARE(Query(databasePath, R"(UPDATE "Parameters" SET "Value" = '{"text":"Server 2"}' WHERE "Value" = '{"text":"Server"}')"), QString());

	QTRY_COMPARE(program.GetText("ServerName").GetText(), QString("Server 2"));
	QCOMPARE(program.GetProblems(), QStringList());
}


void CParamsSetDatabasePersistenceTest::PreviousFileIsImportedOnceTest()
{
	const QTemporaryDir directory;
	const QString databasePath = directory.filePath("Settings6.db");
	const QString importPath = directory.filePath("Settings.xml");
	QVERIFY(WritePreviousFile(importPath));

	QFile file(importPath);
	QVERIFY(file.open(QIODevice::ReadOnly));
	const QByteArray previousContent = file.readAll();
	file.close();

	{
		CProgram program(databasePath, importPath);
		QCOMPARE(program.GetText("ServerName").GetText(), QString("Imported"));
		QCOMPARE(program.GetText("MailHost").GetText(), QString("imported.example.com"));
		QVERIFY(program.GetEnableable("IsMailEnabled").IsEnabled());

		QCoreApplication::processEvents();
		program.GetText("ServerName").SetText("Server 1");
	}

	// The database is used now, the file is not changed: the previous version of the program can use it
	CProgram program(databasePath, importPath);
	QCOMPARE(program.GetText("ServerName").GetText(), QString("Server 1"));
	QCOMPARE(program.GetText("MailHost").GetText(), QString("imported.example.com"));

	QVERIFY(file.open(QIODevice::ReadOnly));
	QCOMPARE(file.readAll(), previousContent);
}


void CParamsSetDatabasePersistenceTest::BrokenPreviousFileIsNotReplacedTest()
{
	const QTemporaryDir directory;
	const QString databasePath = directory.filePath("Settings7.db");
	const QString importPath = directory.filePath("Settings.xml");

	QFile file(importPath);
	QVERIFY(file.open(QIODevice::WriteOnly));
	QVERIFY(file.write("<Acf><broken") > 0);
	file.close();

	{
		CProgram program(databasePath, importPath);
		QCoreApplication::processEvents();
		QVERIFY(!program.GetProblems().isEmpty());
	}

	// The defaults were not written, so the repaired file is read at the next start
	QCOMPARE(Query(databasePath, R"(SELECT count(*) FROM "Parameters")"), QString("0"));

	QVERIFY(WritePreviousFile(importPath));
	CProgram program(databasePath, importPath);
	QCOMPARE(program.GetText("ServerName").GetText(), QString("Imported"));
}


void CParamsSetDatabasePersistenceTest::UnreadableDatabaseIsNotOverwrittenTest()
{
	const QTemporaryDir directory;
	const QString databasePath = directory.filePath("Settings8.db");

	QFile file(databasePath);
	QVERIFY(file.open(QIODevice::WriteOnly));
	const QByteArray content(4096, 'x');
	QCOMPARE(file.write(content), content.size());
	file.close();

	{
		CProgram program(databasePath);
		QCoreApplication::processEvents();

		program.GetText("ServerName").SetText("Server 1");
		QCoreApplication::processEvents();
		QVERIFY(!program.GetProblems().isEmpty());
	}

	QVERIFY(file.open(QIODevice::ReadOnly));
	QCOMPARE(file.readAll(), content);
}


void CParamsSetDatabasePersistenceTest::SecretWithoutStoreIsReportedTest()
{
	const QTemporaryDir directory;
	const QString databasePath = directory.filePath("Settings9.db");

	CProgram program(databasePath);
	program.GetText("DatabasePassword").SetText("confidential");
	QCoreApplication::processEvents();

	// Reported once, however often the settings are written
	program.GetText("ServerName").SetText("Server 1");
	QCoreApplication::processEvents();

	const QStringList problems = program.GetProblems();
	QCOMPARE(problems.size(), 1);
	QVERIFY2(problems.first().startsWith("Settings/DatabasePassword: "), qPrintable(problems.first()));
	QVERIFY(!problems.first().contains("confidential"));

	QFile file(databasePath);
	QVERIFY(file.open(QIODevice::ReadOnly));
	QVERIFY(!file.readAll().contains("confidential"));
}


I_ADD_TEST(CParamsSetDatabasePersistenceTest);


