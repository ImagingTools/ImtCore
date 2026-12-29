// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CCollectionBasedMessageConsumerTest.h"


// Qt includes
#include <QtCore/QElapsedTimer>
#include <QtCore/QMutex>
#include <QtCore/QSemaphore>
#include <QtCore/QThread>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <ilog/CMessage.h>

// ImtCore includes
#include <imtbase/CObjectCollection.h>
#include <imtlog/CCollectionBasedMessageConsumerComp.h>


namespace
{


/**
	Collection that remembers the texts of the messages. A closed one waits, as a database does for a slow disk.
*/
class CSimMessageCollectionComp:
			public icomp::CComponentBase,
			public imtbase::CObjectCollection
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSimMessageCollectionComp);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
	I_END_COMPONENT;

	void Close()
	{
		m_gate.acquire();
	}

	void Open()
	{
		m_gate.release();
	}

	QStringList GetTexts() const
	{
		QMutexLocker locker(&m_mutex);

		return m_texts;
	}

	QThread* GetLastThread() const
	{
		QMutexLocker locker(&m_mutex);

		return m_lastThreadPtr;
	}

	// reimplemented (imtbase::IObjectCollection)
	Id InsertNewObject(
				const QByteArray& /*typeId*/,
				const QString& /*name*/,
				const QString& /*description*/,
				const istd::IChangeable* defaultValuePtr,
				const Id& /*proposedElementId*/,
				const idoc::IDocumentMetaInfo* /*dataMetaInfoPtr*/,
				const idoc::IDocumentMetaInfo* /*elementMetaInfoPtr*/,
				const imtbase::IOperationContext* /*operationContextPtr*/) override
	{
		m_gate.acquire();
		m_gate.release();

		const auto* messagePtr = dynamic_cast<const istd::IInformationProvider*>(defaultValuePtr);
		QMutexLocker locker(&m_mutex);
		m_texts.append(messagePtr != nullptr ? messagePtr->GetInformationDescription() : QStringLiteral("no message"));
		m_lastThreadPtr = QThread::currentThread();

		return QByteArrayLiteral("id");
	}

private:
	QSemaphore m_gate{1};
	mutable QMutex m_mutex;
	QStringList m_texts;
	QThread* m_lastThreadPtr = nullptr;
};


class CLogComp: public imtlog::CCollectionBasedMessageConsumerComp
{
public:
	typedef imtlog::CCollectionBasedMessageConsumerComp BaseClass;

	I_BEGIN_COMPONENT(CLogComp);
	I_END_COMPONENT;

	using BaseClass::OnSystemStarted;
	using BaseClass::OnSystemShutdown;
};


struct SLog
{
	SLog()
	{
		collection->InitComponent();
		log.reset(new icomp::TSimComponentWrap<CLogComp>);
		log->SetRef("MessageCollection", collection);
		log->InitComponent();
	}

	void Add(const QString& text)
	{
		log->AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_INFO, 0, text, "Test")));
	}

	icomp::TSimSharedComponentPtr<CSimMessageCollectionComp> collection;
	std::unique_ptr<icomp::TSimComponentWrap<CLogComp>> log;
};


QStringList CreateTexts(int count)
{
	QStringList retVal;
	for (int index = 0; index < count; ++index){
		retVal.append(QString::number(index));
	}

	return retVal;
}


} // namespace


// The main thread of a server serves its connections, it must not wait for the disk
void CCollectionBasedMessageConsumerTest::SlowCollectionHoldsNobodyTest()
{
	SLog test;
	test.log->OnSystemStarted();

	test.collection->Close();
	QElapsedTimer timer;
	timer.start();
	// Opened by another thread: a log that waits for the collection fails the test and does not hang it
	const std::unique_ptr<QThread> openerPtr(QThread::create([&test](){
		QThread::msleep(2000);
		test.collection->Open();
	}));
	openerPtr->start();

	const QStringList texts = CreateTexts(100);
	for (const QString& text : texts){
		test.Add(text);
	}
	const qint64 elapsed = timer.elapsed();
	const QStringList textsWhileClosed = test.collection->GetTexts();
	QVERIFY(openerPtr->wait());

	QVERIFY2(elapsed < 1000, qPrintable(QStringLiteral("The caller waited %1 ms").arg(elapsed)));
	QVERIFY(textsWhileClosed.isEmpty());
	QTRY_COMPARE_WITH_TIMEOUT(test.collection->GetTexts(), texts, 5000);
	QVERIFY(test.collection->GetLastThread() != QThread::currentThread());
}


void CCollectionBasedMessageConsumerTest::MessagesBeforeStartAreWrittenFirstTest()
{
	SLog test;
	test.Add("first");
	test.Add("second");
	QTest::qWait(50);
	QVERIFY(test.collection->GetTexts().isEmpty());

	test.log->OnSystemStarted();
	test.Add("third");
	QTRY_COMPARE_WITH_TIMEOUT(test.collection->GetTexts(), QStringList({"first", "second", "third"}), 5000);
}


// Nothing is lost at the end, and what is logged during the shutdown comes after it
void CCollectionBasedMessageConsumerTest::ShutdownWritesEverythingTest()
{
	SLog test;
	test.log->OnSystemStarted();

	QStringList texts = CreateTexts(500);
	for (const QString& text : texts){
		test.Add(text);
	}
	test.log->OnSystemShutdown();
	QCOMPARE(test.collection->GetTexts(), texts);

	test.Add("after");
	texts.append("after");
	QCOMPARE(test.collection->GetTexts(), texts);
	QCOMPARE(test.collection->GetLastThread(), QThread::currentThread());
}


void CCollectionBasedMessageConsumerTest::MessagesOfOtherThreadsAreWrittenTest()
{
	SLog test;
	test.log->OnSystemStarted();

	const int threadCount = 8;
	const int messageCount = 200;
	std::vector<std::unique_ptr<QThread>> threads;
	for (int index = 0; index < threadCount; ++index){
		threads.emplace_back(QThread::create([&test, index](){
			for (int number = 0; number < messageCount; ++number){
				test.Add(QStringLiteral("%1:%2").arg(index).arg(number));
			}
		}));
		threads.back()->start();
	}
	for (const std::unique_ptr<QThread>& threadPtr : threads){
		QVERIFY(threadPtr->wait());
	}

	QTRY_COMPARE_WITH_TIMEOUT(test.collection->GetTexts().size(), threadCount * messageCount, 5000);

	const QStringList texts = test.collection->GetTexts();
	for (int index = 0; index < threadCount; ++index){
		const QStringList ofThread = texts.filter(QRegularExpression(QStringLiteral("^%1:").arg(index)));
		QCOMPARE(ofThread.size(), messageCount);
		for (int number = 0; number < messageCount; ++number){
			QCOMPARE(ofThread[number], QStringLiteral("%1:%2").arg(index).arg(number));
		}
	}
}


void CCollectionBasedMessageConsumerTest::DestroyedWithoutShutdownWritesEverythingTest()
{
	SLog test;
	test.log->OnSystemStarted();

	const QStringList texts = CreateTexts(200);
	for (const QString& text : texts){
		test.Add(text);
	}
	test.log.reset();

	QCOMPARE(test.collection->GetTexts(), texts);
}


I_ADD_TEST(CCollectionBasedMessageConsumerTest);


