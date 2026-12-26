// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CObjectChangeTest.h"


// ACF includes
#include <istd/TSingleFactory.h>
#include <iser/CArchiveTag.h>
#include <iser/CJsonMemReadArchive.h>
#include <iser/CJsonMemWriteArchive.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>
#include <iser/CXmlStringReadArchive.h>
#include <iser/CXmlStringWriteArchive.h>
#include <iattr/TAttribute.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CCompositeDifference.h>
#include <imtbase/CObjectChange.h>
#include <imtbase/CObjectChangeFactory.h>
#include <imtbase/CObjectCollection.h>
#include <imtbase/CRevisionObjectLink.h>
#include <imtbase/IRevisionController.h>


namespace
{


/**
	Difference of two numbers, a type that only the product knows.
*/
class CNumberDifference: virtual public imtbase::IObjectDifference
{
public:
	explicit CNumberDifference(double delta = 0)
		:m_delta(delta)
	{
	}

	double GetDelta() const { return m_delta; }

	static QByteArray GetTypeName() { return QByteArrayLiteral("NumberDifference"); }

	// reimplemented (imtbase::IObjectDifference)
	virtual bool HasDifferences() const override { return m_delta != 0; }

	// reimplemented (iser::IObject)
	virtual QByteArray GetFactoryId() const override { return GetTypeName(); }

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override
	{
		static const iser::CArchiveTag deltaTag("Delta", "Delta", iser::CArchiveTag::TT_LEAF);

		return archive.TagAndProcess(deltaTag, m_delta);
	}

private:
	double m_delta;
};


/**
	Value with binary data, a type that only the product knows.
*/
class CBinaryValue: virtual public iser::IObject
{
public:
	explicit CBinaryValue(const QByteArray& data = QByteArray())
		:m_data(data)
	{
	}

	const QByteArray& GetData() const { return m_data; }

	static QByteArray GetTypeName() { return QByteArrayLiteral("BinaryValue"); }

	// reimplemented (iser::IObject)
	virtual QByteArray GetFactoryId() const override { return GetTypeName(); }

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override
	{
		static const iser::CArchiveTag dataTag("Data", "Data", iser::CArchiveTag::TT_LEAF);

		return archive.TagAndProcess(dataTag, m_data);
	}

	// reimplemented (istd::IChangeable)
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode /*mode*/) const override
	{
		return istd::IChangeableUniquePtr(new CBinaryValue(m_data));
	}

private:
	QByteArray m_data;
};


/**
	Value whose data cannot be read.
*/
class CUnreadableValue: public CBinaryValue
{
public:
	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& /*archive*/) override { return false; }
};


/**
	Value without factory ID: a reader could not create it again.
*/
class CAnonymousValue: virtual public iser::IObject
{
public:
	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& /*archive*/) override { return true; }
};


/**
	Another implementation of the interface, to check that copying does not depend on the class.
*/
class CFixedChange: virtual public imtbase::IObjectChange
{
public:
	explicit CFixedChange(const iser::IObject* newValuePtr)
		:m_newValuePtr(newValuePtr)
	{
	}

	// reimplemented (imtbase::IObjectChange)
	virtual QByteArray GetChangeTypeId() const override { return "Set"; }
	virtual QByteArray GetKey() const override { return "Mask"; }
	virtual QString GetKeyName() const override { return QStringLiteral("Mask"); }
	virtual const iser::IObject* GetOldValue() const override { return nullptr; }
	virtual const iser::IObject* GetNewValue() const override { return m_newValuePtr; }
	virtual const imtbase::IObjectDifference* GetDifference() const override { return nullptr; }

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& /*archive*/) override { return false; }

private:
	const iser::IObject* m_newValuePtr;
};


/**
	Change that counts the finished change notifications.
*/
class CCountingChange: public imtbase::CObjectChange
{
public:
	int notificationCount = 0;

protected:
	// reimplemented (istd::IChangeable)
	virtual void OnEndChanges(const ChangeSet& changeSet) override
	{
		CObjectChange::OnEndChanges(changeSet);

		++notificationCount;
	}
};


/**
	Revision controller that has one text for every revision of every object.
*/
class CTestRevisionController: virtual public imtbase::IRevisionController
{
public:
	// reimplemented (imtbase::IRevisionController)
	virtual RevisionInfoList GetRevisionInfoList(const imtbase::IObjectCollection&, const imtbase::ICollectionInfo::Id&) const override { return RevisionInfoList(); }
	virtual int BackupRevision(const imtbase::IObjectCollection&, const imtbase::ICollectionInfo::Id&, const QString&) const override { return -1; }
	virtual bool RestoreRevision(imtbase::IObjectCollection&, const imtbase::ICollectionInfo::Id&, int) const override { return false; }
	virtual bool ExportRevision(const imtbase::IObjectCollection&, const imtbase::ICollectionInfo::Id&, int, const QString&) const override { return false; }
	virtual bool DeleteRevision(imtbase::IObjectCollection&, const imtbase::ICollectionInfo::Id&, int) const override { return false; }
	virtual bool GetRevisionData(
				const imtbase::IObjectCollection& /*collection*/,
				const imtbase::ICollectionInfo::Id& objectId,
				int revision,
				istd::IChangeableSharedPtr& dataPtr,
				idoc::MetaInfoPtr& /*dataMetaInfoPtr*/) const override
	{
		dataPtr = istd::IChangeableSharedPtr(new iattr::CStringAttribute(QString("%1@%2").arg(QString(objectId)).arg(revision)));

		return true;
	}
};


class CTestCollection: public imtbase::CObjectCollection
{
public:
	// reimplemented (imtbase::IObjectCollection)
	virtual const imtbase::IRevisionController* GetRevisionController() const override { return &m_revisionController; }

private:
	CTestRevisionController m_revisionController;
};


/**
	Factory of a product that knows its own types.
*/
class CProductFactory: public imtbase::CObjectChangeFactory
{
public:
	CProductFactory()
	{
		RegisterFactory<istd::TSingleFactory<iser::IObject, CNumberDifference>>(CNumberDifference::GetTypeName());
		RegisterFactory<istd::TSingleFactory<iser::IObject, CBinaryValue>>(CBinaryValue::GetTypeName());
	}
};


iser::IObjectUniquePtr CreateNumber(double value)
{
	return iser::IObjectUniquePtr(new iattr::CRealAttribute(value));
}


void FillNumberChange(imtbase::CObjectChange& change)
{
	change.SetChangeTypeId("Change");
	change.SetKey("Threshold");
	change.SetKeyName(QStringLiteral("Schwelle \u00e4\"\\"));
	change.SetOldValue(CreateNumber(10));
	change.SetNewValue(CreateNumber(12.5));
	change.SetDifference(imtbase::IObjectDifferenceUniquePtr(new CNumberDifference(2.5)));
}


double GetNumber(const iser::IObject* objectPtr)
{
	const iattr::CRealAttribute* numberPtr = dynamic_cast<const iattr::CRealAttribute*>(objectPtr);

	return (numberPtr != nullptr) ? numberPtr->GetValue() : -1;
}


double GetDelta(const imtbase::IObjectChange& change)
{
	const CNumberDifference* differencePtr = dynamic_cast<const CNumberDifference*>(change.GetDifference());

	return (differencePtr != nullptr) ? differencePtr->GetDelta() : -1;
}


void CheckNumberChange(const imtbase::IObjectChange& change)
{
	QCOMPARE(change.GetChangeTypeId(), QByteArray("Change"));
	QCOMPARE(change.GetKey(), QByteArray("Threshold"));
	QCOMPARE(change.GetKeyName(), QStringLiteral("Schwelle \u00e4\"\\"));
	QCOMPARE(GetNumber(change.GetOldValue()), 10.0);
	QCOMPARE(GetNumber(change.GetNewValue()), 12.5);
	QCOMPARE(GetDelta(change), 2.5);
}


QByteArray ToJson(iser::ISerializable& object)
{
	iser::CJsonMemWriteArchive archive;
	if (!object.Serialize(archive)){
		return QByteArray();
	}

	return archive.GetData();
}


bool FromJson(const QByteArray& json, iser::ISerializable& object)
{
	iser::CJsonMemReadArchive archive(json);

	return object.Serialize(archive);
}


} // namespace


// private slots

void CObjectChangeTest::SerializeInAllArchivesTest()
{
	CProductFactory factory;
	imtbase::CObjectChange change;
	FillNumberChange(change);

	imtbase::CObjectChange jsonChange(&factory);
	QVERIFY(FromJson(ToJson(change), jsonChange));
	CheckNumberChange(jsonChange);

	iser::CMemoryWriteArchive memoryWriteArchive;
	QVERIFY(change.Serialize(memoryWriteArchive));
	iser::CMemoryReadArchive memoryReadArchive(memoryWriteArchive);
	imtbase::CObjectChange memoryChange(&factory);
	QVERIFY(memoryChange.Serialize(memoryReadArchive));
	CheckNumberChange(memoryChange);

	iser::CXmlStringWriteArchive xmlWriteArchive;
	QVERIFY(change.Serialize(xmlWriteArchive));
	iser::CXmlStringReadArchive xmlReadArchive(xmlWriteArchive.GetString());
	imtbase::CObjectChange xmlChange(&factory);
	QVERIFY(xmlChange.Serialize(xmlReadArchive));
	CheckNumberChange(xmlChange);
}


void CObjectChangeTest::MissingPartsStayMissingTest()
{
	CProductFactory factory;
	imtbase::CObjectChange change;
	change.SetChangeTypeId("Set");
	change.SetNewValue(CreateNumber(1));

	// The target has all parts before, so the test sees that reading removes them.
	imtbase::CObjectChange readChange(&factory);
	FillNumberChange(readChange);
	QVERIFY(FromJson(ToJson(change), readChange));

	QVERIFY(readChange.GetOldValue() == nullptr);
	QCOMPARE(GetNumber(readChange.GetNewValue()), 1.0);
	QVERIFY(readChange.GetDifference() == nullptr);
}


void CObjectChangeTest::NestedDifferenceTest()
{
	const int depth = 6;

	imtbase::CObjectChange change;
	FillNumberChange(change);

	for (int i = 0; i < depth; ++i){
		imtbase::CCompositeDifference* differencePtr = new imtbase::CCompositeDifference;
		imtbase::IObjectDifferenceUniquePtr differenceUniquePtr(differencePtr);
		QVERIFY(differencePtr->AddChange(change));

		change.ResetData();
		change.SetKey("Level" + QByteArray::number(i));
		change.SetDifference(std::move(differenceUniquePtr));
	}

	CProductFactory factory;
	imtbase::CObjectChange readChange(&factory);
	QVERIFY(FromJson(ToJson(change), readChange));

	const imtbase::IObjectChange* levelPtr = &readChange;
	for (int i = depth - 1; i >= 0; --i){
		QCOMPARE(levelPtr->GetKey(), "Level" + QByteArray::number(i));

		const imtbase::ICompositeDifference* differencePtr = dynamic_cast<const imtbase::ICompositeDifference*>(levelPtr->GetDifference());
		QVERIFY(differencePtr != nullptr);
		QCOMPARE(differencePtr->GetChangesCount(), 1);

		levelPtr = differencePtr->GetChange(0);
	}

	CheckNumberChange(*levelPtr);
}


void CObjectChangeTest::UnknownTypesAreKeptTest()
{
	// All bytes, so the test sees that the data is not treated as text.
	QByteArray data;
	for (int i = 0; i < 256; ++i){
		data.append(char(i));
	}

	imtbase::CObjectChange change;
	change.SetKey("Mask");
	change.SetOldValue(iser::IObjectUniquePtr(new CBinaryValue(data)));
	change.SetNewValue(CreateNumber(3));
	change.SetDifference(imtbase::IObjectDifferenceUniquePtr(new CNumberDifference(2.5)));

	// A reader that does not know the types of the product, and one without factory.
	imtbase::CObjectChangeFactory standardFactory;
	const iser::IObjectFactory* factories[] = {&standardFactory, nullptr};
	for (const iser::IObjectFactory* factoryPtr : factories){
		imtbase::CObjectChange unknownChange(factoryPtr);
		QVERIFY(FromJson(ToJson(change), unknownChange));

		QCOMPARE(unknownChange.GetKey(), QByteArray("Mask"));
		QVERIFY(unknownChange.GetOldValue() != nullptr);
		QCOMPARE(unknownChange.GetOldValue()->GetFactoryId(), CBinaryValue::GetTypeName());
		QVERIFY(dynamic_cast<const CBinaryValue*>(unknownChange.GetOldValue()) == nullptr);
		QVERIFY(unknownChange.GetDifference() != nullptr);
		QCOMPARE(unknownChange.GetDifference()->GetFactoryId(), CNumberDifference::GetTypeName());
		QVERIFY(unknownChange.GetDifference()->HasDifferences());

		// A reader that knows the types gets the data back after the other one stored it again.
		CProductFactory productFactory;
		imtbase::CObjectChange knownChange(&productFactory);
		QVERIFY(FromJson(ToJson(unknownChange), knownChange));

		const CBinaryValue* valuePtr = dynamic_cast<const CBinaryValue*>(knownChange.GetOldValue());
		QVERIFY(valuePtr != nullptr);
		QCOMPARE(valuePtr->GetData(), data);
		QCOMPARE(GetNumber(knownChange.GetNewValue()), 3.0);
		QCOMPARE(GetDelta(knownChange), 2.5);
	}
}


void CObjectChangeTest::UnreadableObjectIsKeptTest()
{
	imtbase::CObjectChange change;
	change.SetOldValue(iser::IObjectUniquePtr(new CBinaryValue("Data")));
	change.SetNewValue(CreateNumber(3));

	imtbase::CObjectChangeFactory factory;
	factory.RegisterFactory<istd::TSingleFactory<iser::IObject, CUnreadableValue>>(CBinaryValue::GetTypeName());

	imtbase::CObjectChange unreadableChange(&factory);
	QVERIFY(FromJson(ToJson(change), unreadableChange));
	QVERIFY(unreadableChange.GetOldValue() != nullptr);
	QVERIFY(dynamic_cast<const CUnreadableValue*>(unreadableChange.GetOldValue()) == nullptr);
	QCOMPARE(GetNumber(unreadableChange.GetNewValue()), 3.0);

	CProductFactory productFactory;
	imtbase::CObjectChange readableChange(&productFactory);
	QVERIFY(FromJson(ToJson(unreadableChange), readableChange));

	const CBinaryValue* valuePtr = dynamic_cast<const CBinaryValue*>(readableChange.GetOldValue());
	QVERIFY(valuePtr != nullptr);
	QCOMPARE(valuePtr->GetData(), QByteArray("Data"));
}


void CObjectChangeTest::ValueWithoutFactoryIdIsNotStoredTest()
{
	imtbase::CObjectChange change;
	change.SetOldValue(iser::IObjectUniquePtr(new CAnonymousValue));

	iser::CJsonMemWriteArchive archive;
	QVERIFY(!change.Serialize(archive));
}


void CObjectChangeTest::FailedReadKeepsDataTest()
{
	CCountingChange change;
	FillNumberChange(change);
	change.notificationCount = 0;

	QVERIFY(!FromJson("{}", change));

	QCOMPARE(change.notificationCount, 0);
	CheckNumberChange(change);
}


void CObjectChangeTest::CopyIsIndependentTest()
{
	imtbase::CObjectChange change;
	FillNumberChange(change);

	istd::IChangeableUniquePtr clonePtr = change.CloneMe();
	const imtbase::IObjectChange* clonedChangePtr = clonePtr.GetPtr<imtbase::IObjectChange>();
	QVERIFY(clonedChangePtr != nullptr);

	change.ResetData();

	CheckNumberChange(*clonedChangePtr);
}


void CObjectChangeTest::CopyFromOtherImplementationTest()
{
	CBinaryValue value("Data");
	CFixedChange source(&value);

	imtbase::CObjectChange change;
	QVERIFY(change.CopyFrom(source));
	QCOMPARE(change.GetChangeTypeId(), QByteArray("Set"));
	QCOMPARE(change.GetKey(), QByteArray("Mask"));
	QVERIFY(change.GetOldValue() == nullptr);
	QVERIFY(change.GetNewValue() != &value);

	const CBinaryValue* copiedValuePtr = dynamic_cast<const CBinaryValue*>(change.GetNewValue());
	QVERIFY(copiedValuePtr != nullptr);
	QCOMPARE(copiedValuePtr->GetData(), QByteArray("Data"));

	// A value that cannot be cloned must not get lost silently.
	CAnonymousValue anonymousValue;
	CFixedChange anonymousSource(&anonymousValue);
	CCountingChange target;
	FillNumberChange(target);
	target.notificationCount = 0;

	QVERIFY(!target.CopyFrom(anonymousSource));
	QCOMPARE(target.notificationCount, 0);
	CheckNumberChange(target);
}


void CObjectChangeTest::CompositeDifferenceTest()
{
	imtbase::CCompositeDifference difference;
	QVERIFY(!difference.HasDifferences());
	QVERIFY(difference.GetChange(0) == nullptr);

	imtbase::CObjectChange change;
	FillNumberChange(change);
	QVERIFY(difference.AddChange(change));
	change.SetKey("Other");
	QVERIFY(difference.AddChange(change));

	QVERIFY(difference.HasDifferences());
	QVERIFY(difference.GetChange(-1) == nullptr);
	QVERIFY(difference.GetChange(2) == nullptr);

	CProductFactory factory;
	imtbase::CCompositeDifference readDifference(&factory);
	QVERIFY(FromJson(ToJson(difference), readDifference));
	QCOMPARE(readDifference.GetChangesCount(), 2);
	CheckNumberChange(*readDifference.GetChange(0));
	QCOMPARE(readDifference.GetChange(1)->GetKey(), QByteArray("Other"));

	// An empty difference is a valid result: the values are equal.
	imtbase::CCompositeDifference emptyDifference;
	QVERIFY(FromJson(ToJson(emptyDifference), readDifference));
	QVERIFY(!readDifference.HasDifferences());
}


void CObjectChangeTest::ResetDataNotifiesTest()
{
	CCountingChange change;
	FillNumberChange(change);
	change.notificationCount = 0;

	QVERIFY(change.ResetData());

	QCOMPARE(change.notificationCount, 1);
	QVERIFY(change.GetChangeTypeId().isEmpty());
	QVERIFY(change.GetKey().isEmpty());
	QVERIFY(change.GetKeyName().isEmpty());
	QVERIFY(change.GetOldValue() == nullptr);
	QVERIFY(change.GetNewValue() == nullptr);
	QVERIFY(change.GetDifference() == nullptr);
}


void CObjectChangeTest::LinkIsStoredAsLinkTest()
{
	const qlonglong revision = Q_INT64_C(5000000000);
	const QByteArrayList valuePath = {"Regions", "Region/1", "Mask"};

	imtbase::CRevisionObjectLink* linkPtr = new imtbase::CRevisionObjectLink;
	iser::IObjectUniquePtr linkUniquePtr(linkPtr);
	linkPtr->SetObjectUuid("Product1");
	linkPtr->SetRevision(revision);
	linkPtr->SetValuePath(valuePath);
	linkPtr->SetLinkedTypeId(CBinaryValue::GetTypeName());

	imtbase::CObjectChange change;
	change.SetOldValue(std::move(linkUniquePtr));

	CTestCollection collection;
	imtbase::CObjectChangeFactory factory(&collection);
	imtbase::CObjectChange readChange(&factory);
	QVERIFY(FromJson(ToJson(change), readChange));

	const imtbase::IRevisionObjectLink* readLinkPtr = dynamic_cast<const imtbase::IRevisionObjectLink*>(readChange.GetOldValue());
	QVERIFY(readLinkPtr != nullptr);
	QCOMPARE(readLinkPtr->GetFactoryId(), imtbase::CRevisionObjectLink::GetTypeName());
	QCOMPARE(readLinkPtr->GetLinkedTypeId(), CBinaryValue::GetTypeName());
	QCOMPARE(readLinkPtr->GetObjectUuid(), QByteArray("Product1"));
	QCOMPARE(readLinkPtr->GetRevision(), revision);
	QCOMPARE(readLinkPtr->GetValuePath(), valuePath);
	QVERIFY(readLinkPtr->GetCollection() == &collection);
}


void CObjectChangeTest::LinkLoadsRevisionTest()
{
	CTestCollection collection;
	imtbase::CRevisionObjectLink link;
	link.SetObjectUuid("Product1");
	link.SetRevision(3);

	imtbase::IObjectCollection::DataPtr objectPtr;
	QVERIFY(!link.GetRevisionObject(objectPtr));

	link.SetCollectionPtr(&collection);
	QVERIFY(link.GetRevisionObject(objectPtr));

	const iattr::CStringAttribute* textPtr = dynamic_cast<const iattr::CStringAttribute*>(objectPtr.GetPtr());
	QVERIFY(textPtr != nullptr);
	QCOMPARE(textPtr->GetValue(), QStringLiteral("Product1@3"));

	istd::IChangeableUniquePtr clonePtr = link.CloneMe();
	QVERIFY(clonePtr.IsValid());
	QVERIFY(link.IsEqual(*clonePtr));

	// Such a revision must not be cut to another one.
	link.SetRevision(Q_INT64_C(4294967299));
	QVERIFY(!link.IsEqual(*clonePtr));
	QVERIFY(!link.GetRevisionObject(objectPtr));
	QVERIFY(!objectPtr.IsValid());
}


I_ADD_TEST(CObjectChangeTest);


