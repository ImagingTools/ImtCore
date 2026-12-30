// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Tests of imtdb::CreateContainsIgnoringCaseCondition(), run on SQLite: the text searches of the lists of the delegates.
*/
class CContainsConditionSqliteTest: public QObject
{
	Q_OBJECT
private slots:
	void initTestCase();
	void cleanupTestCase();
	void ContainsTest_data();
	void ContainsTest();

private:
	QString m_connectionName;
};


