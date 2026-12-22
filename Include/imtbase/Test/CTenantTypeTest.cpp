// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CTenantTypeTest.h"


// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/TenantType.h>


// private slots

void CTenantTypeTest::KnownKindsGoThereAndBackTest_data()
{
	QTest::addColumn<int>("tenantType");
	QTest::addColumn<int>("storedValue");
	QTest::addColumn<QString>("name");

	QTest::newRow("organization") << int(imtbase::TT_ORGANIZATION) << 0 << QStringLiteral("Organization");
	QTest::newRow("user") << int(imtbase::TT_USER) << 1 << QStringLiteral("User");
	QTest::newRow("system") << int(imtbase::TT_SYSTEM) << 2 << QStringLiteral("System");
}


void CTenantTypeTest::KnownKindsGoThereAndBackTest()
{
	QFETCH(int, tenantType);
	QFETCH(int, storedValue);
	QFETCH(QString, name);

	QString readName;
	QVERIFY(imtbase::TenantTypeToString(imtbase::TenantType(tenantType), readName));
	QCOMPARE(readName, name);

	// A value other than the expected one shows that the output is written
	imtbase::TenantType fromName = tenantType == imtbase::TT_USER ? imtbase::TT_SYSTEM : imtbase::TT_USER;
	QVERIFY(imtbase::TenantTypeFromString(name, fromName));
	QCOMPARE(int(fromName), tenantType);

	imtbase::TenantType fromValue = tenantType == imtbase::TT_USER ? imtbase::TT_SYSTEM : imtbase::TT_USER;
	QVERIFY(imtbase::TenantTypeFromInt(storedValue, fromValue));
	QCOMPARE(int(fromValue), tenantType);
}


void CTenantTypeTest::UnknownKindIsRefusedTest()
{
	QString name = QStringLiteral("unchanged");
	QVERIFY(!imtbase::TenantTypeToString(imtbase::TenantType(7), name));
	QCOMPARE(name, QStringLiteral("unchanged"));

	imtbase::TenantType tenantType = imtbase::TT_USER;
	QVERIFY(!imtbase::TenantTypeFromInt(7, tenantType));
	QVERIFY(!imtbase::TenantTypeFromInt(-1, tenantType));
	QVERIFY(!imtbase::TenantTypeFromString(QStringLiteral("Planet"), tenantType));
	QCOMPARE(tenantType, imtbase::TT_USER);
}


I_ADD_TEST(CTenantTypeTest);


