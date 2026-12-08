// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "COperationDescriptionTest.h"


// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/COperationDescription.h>


namespace
{


/**
	Operation description that counts the finished change notifications.
*/
class CCountingOperationDescription: public imtbase::COperationDescription
{
public:
	int notificationCount = 0;

protected:
	// reimplemented (istd::IChangeable)
	virtual void OnEndChanges(const ChangeSet& changeSet) override
	{
		COperationDescription::OnEndChanges(changeSet);

		++notificationCount;
	}
};


/**
	Another implementation of the interface, to check that copying does not depend on the class.
*/
class CFixedOperationDescription: virtual public imtbase::IOperationDescription
{
public:
	// reimplemented (imtbase::IOperationDescription)
	virtual QByteArray GetOperationTypeId() const override { return "Change"; }
	virtual QByteArray GetKey() const override { return "Threshold"; }
	virtual QString GetKeyName() const override { return QStringLiteral("Threshold"); }
	virtual QByteArray GetOldValue() const override { return "10"; }
	virtual QByteArray GetNewValue() const override { return "12.5"; }

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& /*archive*/) override { return false; }
};


/**
	Changeable object that is no operation description.
*/
class CUnrelatedObject: virtual public istd::IChangeable
{
};


void FillDescription(imtbase::COperationDescription& description)
{
	description.SetOperationTypeId("Change");
	description.SetKey("Name");
	description.SetKeyName(QStringLiteral("Name"));
	description.SetOldValue("Old");
	description.SetNewValue("New");
}


} // namespace


// private slots

void COperationDescriptionTest::ResetDataNotifiesTest()
{
	CCountingOperationDescription description;
	FillDescription(description);
	description.notificationCount = 0;

	QVERIFY(description.ResetData());

	QCOMPARE(description.notificationCount, 1);
	QVERIFY(description.GetOperationTypeId().isEmpty());
	QVERIFY(description.GetKey().isEmpty());
	QVERIFY(description.GetKeyName().isEmpty());
	QVERIFY(description.GetOldValue().isEmpty());
	QVERIFY(description.GetNewValue().isEmpty());
}


void COperationDescriptionTest::CopyFromOtherImplementationTest()
{
	CCountingOperationDescription description;
	CFixedOperationDescription source;

	QVERIFY(description.CopyFrom(source));

	QCOMPARE(description.notificationCount, 1);
	QCOMPARE(description.GetOperationTypeId(), QByteArray("Change"));
	QCOMPARE(description.GetKey(), QByteArray("Threshold"));
	QCOMPARE(description.GetKeyName(), QStringLiteral("Threshold"));
	QCOMPARE(description.GetOldValue(), QByteArray("10"));
	QCOMPARE(description.GetNewValue(), QByteArray("12.5"));
}


void COperationDescriptionTest::CopyFromUnrelatedObjectTest()
{
	CCountingOperationDescription description;
	FillDescription(description);
	description.notificationCount = 0;

	CUnrelatedObject unrelatedObject;

	QVERIFY(!description.CopyFrom(unrelatedObject));

	// A failed copy neither changes the data nor notifies.
	QCOMPARE(description.notificationCount, 0);
	QCOMPARE(description.GetKey(), QByteArray("Name"));
}


I_ADD_TEST(COperationDescriptionTest);


