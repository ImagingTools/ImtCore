// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of imtdb::RedactSqlForLog: statements written to a log do not carry stored documents, credentials or
	personal data in their literals.
*/
class CSqlLogRedactionTest: public QObject
{
	Q_OBJECT

private slots:
	void testShortLiteralsStay();
	void testDocumentLiteralIsRedacted();
	void testPasswordHashesAreRedacted();
	void testEscapedQuotesAndIdentifiers();
};


