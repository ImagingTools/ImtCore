// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Tests of imtdb::SqlLiteral() and imtdb::SqlValueList(): the IDs that go into the SQL statements of the delegates.
*/
class CSqlLiteralTest: public QObject
{
	Q_OBJECT
private slots:
	void LiteralTest_data();
	void LiteralTest();
	void ValueListTest();
	void ValueListOfNoValuesIsEmptyTest();
};


