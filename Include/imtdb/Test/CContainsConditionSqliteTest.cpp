// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CContainsConditionSqliteTest.h"


// Qt includes
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtdb/imtdb.h>


void CContainsConditionSqliteTest::initTestCase()
{
	m_connectionName = QStringLiteral("CContainsConditionSqliteTest");

	QSqlDatabase database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
	database.setDatabaseName(QStringLiteral(":memory:"));
	QVERIFY2(database.open(), qPrintable(database.lastError().text()));

	QSqlQuery query(database);
	QVERIFY(query.exec(QStringLiteral(R"(CREATE TABLE "Items" ("Id" TEXT PRIMARY KEY, "Name" TEXT))")));

	const QList<QPair<QString, QString>> rows = {
		{QStringLiteral("c1"), QStringLiteral("Supply of parts")},
		{QStringLiteral("c2"), QStringLiteral("Service_Level 100%")},
		{QStringLiteral("c3"), QStringLiteral("It's the other one")},
		{QStringLiteral("c4"), QStringLiteral("a!b")},
		{QStringLiteral("c5"), QString()},
		{QStringLiteral("c6"), QStringLiteral("Smith; Jones Ltd")}};
	for (const QPair<QString, QString>& row : rows){
		QVERIFY(query.prepare(QStringLiteral(R"(INSERT INTO "Items" ("Id", "Name") VALUES (?, ?))")));
		query.addBindValue(row.first);
		query.addBindValue(row.second.isNull() ? QVariant() : QVariant(row.second));
		QVERIFY2(query.exec(), qPrintable(query.lastError().text()));
	}
}


void CContainsConditionSqliteTest::cleanupTestCase()
{
	{
		QSqlDatabase database = QSqlDatabase::database(m_connectionName, false);
		database.close();
	}

	QSqlDatabase::removeDatabase(m_connectionName);
}


void CContainsConditionSqliteTest::ContainsTest_data()
{
	QTest::addColumn<QString>("text");
	QTest::addColumn<QStringList>("ids");

	QTest::newRow("part of a word, another case") << QStringLiteral("SUPPLY") << QStringList{QStringLiteral("c1")};
	QTest::newRow("several rows") << QStringLiteral("s") << QStringList{QStringLiteral("c1"), QStringLiteral("c2"), QStringLiteral("c3"), QStringLiteral("c6")};
	QTest::newRow("underscore as it is") << QStringLiteral("_level") << QStringList{QStringLiteral("c2")};
	QTest::newRow("underscore is no wildcard") << QStringLiteral("s_p") << QStringList();
	QTest::newRow("percent as it is") << QStringLiteral("100%") << QStringList{QStringLiteral("c2")};
	QTest::newRow("percent is no wildcard") << QStringLiteral("%") << QStringList{QStringLiteral("c2")};
	QTest::newRow("the escape character") << QStringLiteral("a!b") << QStringList{QStringLiteral("c4")};
	QTest::newRow("a quote") << QStringLiteral("it's") << QStringList{QStringLiteral("c3")};
	QTest::newRow("a quote and a statement") << QStringLiteral("x'; DROP TABLE \"Items\"; --") << QStringList();
	QTest::newRow("a semicolon") << QStringLiteral("Smith; J") << QStringList{QStringLiteral("c6")};
	QTest::newRow("nothing found") << QStringLiteral("no such") << QStringList();
}


void CContainsConditionSqliteTest::ContainsTest()
{
	QFETCH(QString, text);
	QFETCH(QStringList, ids);

	// The providers run the condition as it is given, without restoring anything
	const QString condition = imtdb::CreateContainsIgnoringCaseCondition(QStringLiteral(R"("Name")"), text);

	QSqlQuery query(QSqlDatabase::database(m_connectionName));
	QVERIFY2(query.exec(QStringLiteral(R"(SELECT "Id" FROM "Items" WHERE %1 ORDER BY "Id")").arg(condition)), qPrintable(query.lastError().text() + " " + condition));

	QStringList foundIds;
	while (query.next()){
		foundIds << query.value(0).toString();
	}

	QCOMPARE(foundIds, ids);

	// The table is still there
	QVERIFY(query.exec(QStringLiteral(R"(SELECT COUNT(*) FROM "Items")")));
	QVERIFY(query.next());
	QCOMPARE(query.value(0).toInt(), 6);
}


I_ADD_TEST(CContainsConditionSqliteTest);


