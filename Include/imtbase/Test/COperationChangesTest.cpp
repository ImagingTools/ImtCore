// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "COperationChangesTest.h"


// Qt includes
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CObjectCollection.h>
#include <imtbase/COperationChanges.h>
#include <imtbase/COperationContext.h>
#include <imtbase/COperationDescription.h>


namespace
{


void AddChange(imtbase::COperationContext& context, const QByteArray& typeId, const QByteArray& key, const QString& keyName, const QByteArray& oldValue, const QByteArray& newValue)
{
	imtbase::COperationDescription change;
	change.SetOperationTypeId(typeId);
	change.SetKey(key);
	change.SetKeyName(keyName);
	change.SetOldValue(oldValue);
	change.SetNewValue(newValue);

	context.GetChangesCollection()->InsertNewObject(imtbase::COperationChanges::s_operationInfoTypeId, QString(), QString(), &change);
}


} // namespace


void COperationChangesTest::testNoChanges()
{
	QVERIFY(!imtbase::COperationChanges::HasChanges(nullptr));
	QVERIFY(imtbase::COperationChanges::ToJson(nullptr).isEmpty());

	imtbase::COperationContext context;
	QVERIFY(!imtbase::COperationChanges::HasChanges(&context));
	QVERIFY(imtbase::COperationChanges::ToJson(&context).isEmpty());
}


void COperationChangesTest::testRoundTrip()
{
	imtbase::COperationContext context;
	AddChange(context, "Changed", "Regions/{left}/Threshold", QStringLiteral("Region \"Left\" / Threshold"), "10", "12");
	AddChange(context, "Added", "Regions/{bottom}", QStringLiteral("Region"), QByteArray(), "Bottom");

	QVERIFY(imtbase::COperationChanges::HasChanges(&context));

	const QByteArray json = imtbase::COperationChanges::ToJson(&context);
	QVERIFY(!json.isEmpty());

	imtbase::CObjectCollection changes;
	QVERIFY(imtbase::COperationChanges::FromJson(json, changes));

	const imtbase::ICollectionInfo::Ids ids = changes.GetElementIds();
	QCOMPARE(ids.count(), 2);

	QList<QByteArray> keys;
	for (const QByteArray& id : ids){
		imtbase::IObjectCollection::DataPtr dataPtr;
		QVERIFY(changes.GetObjectData(id, dataPtr));

		const auto* changePtr = dynamic_cast<const imtbase::IOperationDescription*>(dataPtr.GetPtr());
		QVERIFY(changePtr != nullptr);

		keys.append(changePtr->GetKey());
		if (changePtr->GetKey() == "Regions/{left}/Threshold"){
			QCOMPARE(changePtr->GetOperationTypeId(), QByteArray("Changed"));
			QCOMPARE(changePtr->GetKeyName(), QStringLiteral("Region \"Left\" / Threshold"));
			QCOMPARE(changePtr->GetOldValue(), QByteArray("10"));
			QCOMPARE(changePtr->GetNewValue(), QByteArray("12"));
		}
	}

	QVERIFY(keys.contains("Regions/{left}/Threshold"));
	QVERIFY(keys.contains("Regions/{bottom}"));
}


void COperationChangesTest::testInvalidJson()
{
	imtbase::CObjectCollection changes;
	QVERIFY(!imtbase::COperationChanges::FromJson(QByteArray(), changes));
	QVERIFY(changes.GetElementIds().isEmpty());
}


I_ADD_TEST(COperationChangesTest);


