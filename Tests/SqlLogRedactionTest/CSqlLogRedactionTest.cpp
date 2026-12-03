// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CSqlLogRedactionTest.h"


// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtdb/imtdb.h>


void CSqlLogRedactionTest::testShortLiteralsStay()
{
	const QString query = QStringLiteral(R"(SELECT * FROM "Users" WHERE "DocumentId" = '1b4e28ba-2fa1-11d2-883f-0016d3cca427' AND "State" = 'Active';)");

	QCOMPARE(imtdb::RedactSqlForLog(query), query);
}


void CSqlLogRedactionTest::testDocumentLiteralIsRedacted()
{
	const QString document = QStringLiteral(R"({"Id":"alice","Mail":"alice@test.local","PasswordHash":"0123456789abcdef0123456789abcdef"})");
	const QString query = QStringLiteral(R"(INSERT INTO "Users"("DocumentId", "Document") VALUES('1b4e28ba-2fa1-11d2-883f-0016d3cca427', '%1');)").arg(document);

	const QString redacted = imtdb::RedactSqlForLog(query);
	QVERIFY(!redacted.contains(QStringLiteral("alice")));
	QVERIFY(!redacted.contains(QStringLiteral("0123456789abcdef")));
	QVERIFY(redacted.contains(QStringLiteral("'<redacted: %1 chars>'").arg(document.length())));
	QVERIFY(redacted.contains(QStringLiteral("'1b4e28ba-2fa1-11d2-883f-0016d3cca427'")));
	QVERIFY(redacted.startsWith(QStringLiteral(R"(INSERT INTO "Users"("DocumentId", "Document") VALUES()")));
}


void CSqlLogRedactionTest::testPasswordHashesAreRedacted()
{
	// Short enough to stay by length: an MD5 hash and a PHC value
	const QString query = QStringLiteral(R"(UPDATE "Users" SET "Document" = REPLACE("Document", '"0123456789abcdef0123456789abcdef"', '$pbkdf2-sha256$i=1$c2Fs$aA');)");

	const QString redacted = imtdb::RedactSqlForLog(query);
	QVERIFY(!redacted.contains(QStringLiteral("0123456789abcdef")));
	QVERIFY(!redacted.contains(QStringLiteral("pbkdf2")));

	const QString bareMd5 = QStringLiteral(R"(SELECT 1 WHERE "PasswordHash" = '0123456789ABCDEF0123456789ABCDEF';)");
	QVERIFY(!imtdb::RedactSqlForLog(bareMd5).contains(QStringLiteral("0123456789ABCDEF")));
}


void CSqlLogRedactionTest::testEscapedQuotesAndIdentifiers()
{
	// A doubled quote stays inside the literal; a quote in an identifier starts no literal
	const QString secret = QStringLiteral("O''Reilly wrote a long text that is personal data and must not be logged");
	const QString query = QStringLiteral(R"(SELECT "it's" FROM "T" WHERE "Name" = '%1' AND "Kind" = 'A';)").arg(secret);

	const QString redacted = imtdb::RedactSqlForLog(query);
	QVERIFY(!redacted.contains(QStringLiteral("Reilly")));
	QVERIFY(redacted.contains(QStringLiteral(R"(SELECT "it's" FROM "T")")));
	QVERIFY(redacted.contains(QStringLiteral("'A';")));

	// An unterminated literal is redacted too
	QVERIFY(!imtdb::RedactSqlForLog(QStringLiteral("SELECT '") + QString(50, 'x')).contains(QStringLiteral("xxxx")));
}


I_ADD_TEST(CSqlLogRedactionTest);


