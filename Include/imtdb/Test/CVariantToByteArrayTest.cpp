// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CVariantToByteArrayTest.h"


// Qt includes
#include <QtCore/QUuid>
#include <QtCore/QVariant>

// ImtCore includes
#include <imtdb/imtdb.h>


// private slots

void CVariantToByteArrayTest::NullUuidIsEmptyTest()
{
	// What QPSQL gives for NULL in a uuid column
	const QVariant value(QMetaType::fromType<QUuid>(), nullptr);
	QVERIFY(value.isNull());

	QVERIFY(imtdb::VariantToByteArray(value).isEmpty());
}


void CVariantToByteArrayTest::NullTextIsEmptyTest()
{
	QVERIFY(imtdb::VariantToByteArray(QVariant(QMetaType::fromType<QString>(), nullptr)).isEmpty());
	QVERIFY(imtdb::VariantToByteArray(QVariant()).isEmpty());
}


void CVariantToByteArrayTest::UuidHasNoBracesTest()
{
	const QUuid uuid = QUuid::createUuid();

	QCOMPARE(imtdb::VariantToByteArray(QVariant::fromValue(uuid)), uuid.toByteArray(QUuid::WithoutBraces));
}


void CVariantToByteArrayTest::TextIsKeptTest()
{
	QCOMPARE(imtdb::VariantToByteArray(QVariant(QStringLiteral("ProLife-Test"))), QByteArrayLiteral("ProLife-Test"));
}


I_ADD_TEST(CVariantToByteArrayTest);


