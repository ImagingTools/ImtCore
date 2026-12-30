// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtlog/CCollectionBasedMessageConsumerComp.h>


namespace imtlog
{


CCollectionBasedMessageConsumerComp::CCollectionBasedMessageConsumerComp()
	:m_isQueued(true),
	m_isStopRequested(false)
{
}


CCollectionBasedMessageConsumerComp::~CCollectionBasedMessageConsumerComp()
{
	StopWriting();
}


// protected methods

// reimplemented (ibase::TRuntimeStatusHanderCompWrap)

void CCollectionBasedMessageConsumerComp::OnSystemStarted()
{
	BaseClass::OnSystemStarted();

	if (!m_messageCollectionCompPtr.IsValid()){
		Q_ASSERT(false);

		return;
	}

	if (m_writingThreadPtr == nullptr){
		{
			QMutexLocker locker(&m_messagesMutex);

			m_isQueued = true;
			m_isStopRequested = false;
		}

		m_writingThreadPtr.reset(QThread::create([this](){ WriteMessages(); }));
		m_writingThreadPtr->setObjectName(QStringLiteral("LogWriter"));
		m_writingThreadPtr->start();
	}
}


void CCollectionBasedMessageConsumerComp::OnSystemShutdown()
{
	StopWriting();

	BaseClass::OnSystemShutdown();
}


// reimplemented (ilog::CLogCompBase)

void CCollectionBasedMessageConsumerComp::WriteMessageToLog(const MessagePtr& messagePtr)
{
	{
		QMutexLocker locker(&m_messagesMutex);

		if (m_isQueued){
			m_messages.append(messagePtr);
			m_messagesCondition.wakeOne();

			return;
		}
	}

	InsertMessage(messagePtr);
}


// reimplemented (icomp::CComponentBase)

void CCollectionBasedMessageConsumerComp::OnComponentDestroyed()
{
	// While the component still has its references
	StopWriting();

	BaseClass::OnComponentDestroyed();
}


// private methods

void CCollectionBasedMessageConsumerComp::WriteMessages()
{
	QMutexLocker locker(&m_messagesMutex);

	while (true){
		while (m_messages.isEmpty() && !m_isStopRequested){
			m_messagesCondition.wait(&m_messagesMutex);
		}

		if (m_messages.isEmpty()){
			// The next message is written at once, it cannot overtake one of the queue
			m_isQueued = false;

			return;
		}

		const MessagePtr messagePtr = m_messages.takeFirst();

		// Nobody who logs waits for the collection
		locker.unlock();
		InsertMessage(messagePtr);
		locker.relock();
	}
}


void CCollectionBasedMessageConsumerComp::StopWriting()
{
	if (m_writingThreadPtr == nullptr){
		return;
	}

	{
		QMutexLocker locker(&m_messagesMutex);

		m_isStopRequested = true;
		m_messagesCondition.wakeOne();
	}

	m_writingThreadPtr->wait();
	m_writingThreadPtr.reset();
}


void CCollectionBasedMessageConsumerComp::InsertMessage(const MessagePtr& messagePtr)
{
	if (m_messageCollectionCompPtr.IsValid()){
		m_messageCollectionCompPtr->InsertNewObject("MessageInfo", "", "", messagePtr.GetPtr());
	}
}


} // namespace imtlog


