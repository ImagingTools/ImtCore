// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CPendingConfirmationStoreTest.h"


// STL includes
#include <atomic>
#include <thread>
#include <vector>

// Qt includes
#include <QtCore/QDateTime>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CPendingConfirmationStore.h>


void CPendingConfirmationStoreTest::testPut_FindsTheValue()
{
	imtauth::CPendingConfirmationStore store;

	QVariant value;
	QVERIFY(!store.Find("key", value));

	store.Put("key", "group", QStringLiteral("first"), 0);

	QVERIFY(store.Find("key", value));
	QCOMPARE(value.toString(), QStringLiteral("first"));
}


void CPendingConfirmationStoreTest::testPut_ReplacesTheEntryOfTheKey()
{
	imtauth::CPendingConfirmationStore store;
	store.Put("key", "group", QStringLiteral("first"), 0);
	store.Put("key", "group", QStringLiteral("second"), 0);

	QVariant value;
	QVERIFY(store.Find("key", value));
	QCOMPARE(value.toString(), QStringLiteral("second"));

	QVERIFY(store.Remove("key"));
	QVERIFY(!store.Find("key", value));
}


void CPendingConfirmationStoreTest::testPut_ReplacesTheEntryOfTheGroup()
{
	imtauth::CPendingConfirmationStore store;
	store.Put("first", "group", QStringLiteral("a"), 0);
	store.Put("other", "other group", QStringLiteral("b"), 0);
	store.Put("second", "group", QStringLiteral("c"), 0);

	QVariant value;
	QVERIFY(!store.Find("first", value));
	QVERIFY(store.Find("second", value));
	QCOMPARE(value.toString(), QStringLiteral("c"));
	QVERIFY(store.Find("other", value));
	QCOMPARE(value.toString(), QStringLiteral("b"));

	// The replaced key does not take the group away from the entry that replaced it
	QVERIFY(!store.Remove("first"));
	QVERIFY(store.Find("second", value));
}


void CPendingConfirmationStoreTest::testPut_EntriesWithoutAGroupAreIndependent()
{
	imtauth::CPendingConfirmationStore store;
	store.Put("first", QByteArray(), QStringLiteral("a"), 0);
	store.Put("second", QByteArray(), QStringLiteral("b"), 0);

	QVariant value;
	QVERIFY(store.Find("first", value));
	QVERIFY(store.Find("second", value));
}


void CPendingConfirmationStoreTest::testExpiry_ExpiredEntryIsNotFound()
{
	imtauth::CPendingConfirmationStore store;
	const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();

	store.Put("alive", "b", QStringLiteral("y"), nowMs + 60000);
	store.Put("unlimited", "c", QStringLiteral("z"), 0);

	// The last Put: no later one drops the expired entry, so the lookup itself has to refuse it
	store.Put("expired", "a", QStringLiteral("x"), nowMs - 1);

	QVariant value;
	QVERIFY(!store.Find("expired", value));
	QVERIFY(store.Find("alive", value));
	QVERIFY(store.Find("unlimited", value));
}


void CPendingConfirmationStoreTest::testExpiry_ExpiredEntriesAreDroppedByThePut()
{
	imtauth::CPendingConfirmationStore store;
	const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();

	store.Put("soon", "a", QStringLiteral("x"), nowMs + 50);
	QTest::qWait(120);
	store.Put("later", "b", QStringLiteral("y"), nowMs + 60000);

	// The group of the dropped entry is free again
	store.Put("again", "a", QStringLiteral("z"), 0);

	QVariant value;
	QVERIFY(!store.Find("soon", value));
	QVERIFY(store.Find("again", value));
	QVERIFY(store.Find("later", value));
}


void CPendingConfirmationStoreTest::testRemove_RemovesTheEntry()
{
	imtauth::CPendingConfirmationStore store;
	store.Put("key", "group", QStringLiteral("x"), 0);

	QVERIFY(store.Remove("key"));
	QVERIFY(!store.Remove("key"));

	QVariant value;
	QVERIFY(!store.Find("key", value));

	// The group is free again
	store.Put("next", "group", QStringLiteral("y"), 0);
	QVERIFY(store.Find("next", value));
}


void CPendingConfirmationStoreTest::testRemove_ExpectedValueGuardsTheEntry()
{
	imtauth::CPendingConfirmationStore store;
	store.Put("key", "key", QStringLiteral("new"), 0);

	QVERIFY(!store.Remove("key", QStringLiteral("old")));

	QVariant value;
	QVERIFY(store.Find("key", value));

	QVERIFY(store.Remove("key", QStringLiteral("new")));
	QVERIFY(!store.Find("key", value));
}


void CPendingConfirmationStoreTest::testRemoveGroup_RemovesTheEntryOfTheGroup()
{
	imtauth::CPendingConfirmationStore store;
	store.Put("key", "group", QStringLiteral("x"), 0);
	store.Put("other", "other group", QStringLiteral("y"), 0);

	store.RemoveGroup("group");
	store.RemoveGroup("unknown group");

	QVariant value;
	QVERIFY(!store.Find("key", value));
	QVERIFY(store.Find("other", value));
}


void CPendingConfirmationStoreTest::testSeveralThreads_ShareTheEntries()
{
	imtauth::CPendingConfirmationStore store;
	std::atomic<int> missingCount(0);

	// Each worker puts its entries and reads them back while the others do the same
	std::vector<std::thread> workers;
	for (int workerIndex = 0; workerIndex < 4; ++workerIndex){
		workers.push_back(std::thread([&store, &missingCount, workerIndex](){
			for (int i = 0; i < 500; ++i){
				const QByteArray key = QByteArray::number(workerIndex) + '/' + QByteArray::number(i);
				const QByteArray group = QByteArray::number(workerIndex) + "/group/" + QByteArray::number(i % 10);

				store.Put(key, group, QVariant(i), 0);

				QVariant value;
				if (!store.Find(key, value) || value.toInt() != i){
					++missingCount;
				}
			}
		}));
	}

	for (std::thread& worker : workers){
		worker.join();
	}

	QCOMPARE(missingCount.load(), 0);

	// A group keeps its latest entry only: 10 groups of each worker
	int foundCount = 0;
	for (int workerIndex = 0; workerIndex < 4; ++workerIndex){
		for (int i = 0; i < 500; ++i){
			QVariant value;
			if (store.Find(QByteArray::number(workerIndex) + '/' + QByteArray::number(i), value)){
				++foundCount;
			}
		}
	}

	QCOMPARE(foundCount, 40);
}


I_ADD_TEST(CPendingConfirmationStoreTest);

