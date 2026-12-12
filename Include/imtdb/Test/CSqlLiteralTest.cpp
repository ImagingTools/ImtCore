// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CSqlLiteralTest.h"


// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtdb/imtdb.h>


// private slots

void CSqlLiteralTest::LiteralTest_data()
{
	QTest::addColumn<QString>("value");
	QTest::addColumn<QString>("literal");

	QTest::newRow("plain") << QStringLiteral("a1") << QStringLiteral("'a1'");
	QTest::newRow("empty is not NULL") << QString() << QStringLiteral("''");
	QTest::newRow("quote") << QStringLiteral("o'brien") << QStringLiteral("'o''brien'");
	QTest::newRow("injection") << QStringLiteral("x') OR ('1'='1") << QStringLiteral("'x'') OR (''1''=''1'");
	QTest::newRow("semicolon kept") << QStringLiteral("a;b") << QStringLiteral("'a;b'");
}


void CSqlLiteralTest::LiteralTest()
{
	QFETCH(QString, value);
	QFETCH(QString, literal);

	QCOMPARE(imtdb::SqlLiteral(value), literal);
}


void CSqlLiteralTest::ValueListTest()
{
	const QByteArrayList ids({QByteArrayLiteral("a"), QByteArrayLiteral("b'c"), QByteArray("d;e")});

	QCOMPARE(imtdb::SqlValueList(ids), QStringLiteral("'a','b''c','d;e'"));
}


void CSqlLiteralTest::ValueListOfNoValuesIsEmptyTest()
{
	QVERIFY(imtdb::SqlValueList(QByteArrayList()).isEmpty());
}


I_ADD_TEST(CSqlLiteralTest);


