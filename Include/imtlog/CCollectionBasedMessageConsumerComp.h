// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QList>
#include <QtCore/QMutex>
#include <QtCore/QThread>
#include <QtCore/QWaitCondition>

// ACF includes
#include <ilog/CLogCompBase.h>
#include <ilog/TLoggerCompWrap.h>
#include <ibase/TRuntimeStatusHanderCompWrap.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>


namespace imtlog
{


/**
	Log that keeps its messages in a collection, usually in a database.

	The messages are written by a thread of the component: a database waits for the disk now and then, sometimes for seconds, and the
	messages come in the main thread of the application (see ilog::CLogCompBase), which serves the connections of a server meanwhile.
	The order of the messages is kept. At the shutdown of the system all of them are written before the component goes on, and the
	messages of the shutdown itself are written at once.
*/
class CCollectionBasedMessageConsumerComp:
			public ibase::TRuntimeStatusHanderCompWrap<ilog::CLogCompBase>
{
public:
	typedef ibase::TRuntimeStatusHanderCompWrap<ilog::CLogCompBase> BaseClass;

	I_BEGIN_COMPONENT(CCollectionBasedMessageConsumerComp);
		I_ASSIGN(m_messageCollectionCompPtr, "MessageCollection", "Message collection", true, "MessageCollection");
	I_END_COMPONENT;

	CCollectionBasedMessageConsumerComp();
	virtual ~CCollectionBasedMessageConsumerComp();

protected:
	// reimplemented (ibase::TRuntimeStatusHanderCompWrap)
	virtual void OnSystemStarted() override;
	virtual void OnSystemShutdown() override;

	// reimplemented (ilog::CLogCompBase)
	virtual void WriteMessageToLog(const MessagePtr& messagePtr) override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentDestroyed() override;

private:
	/**
		Body of the writing thread. It ends when it is stopped and nothing is left to write.
	*/
	void WriteMessages();

	/**
		Write what is left and end the writing thread.
	*/
	void StopWriting();

	void InsertMessage(const MessagePtr& messagePtr);

private:
	I_REF(imtbase::IObjectCollection, m_messageCollectionCompPtr);

	std::unique_ptr<QThread> m_writingThreadPtr;

	// Protects the members below
	QMutex m_messagesMutex;
	QWaitCondition m_messagesCondition;

	// The messages that are not written yet, also those that come before the system is started
	QList<MessagePtr> m_messages;

	// The messages go to the writing thread. Not after it was stopped, then they are written at once
	bool m_isQueued;
	bool m_isStopRequested;
};


} // namespace imtlog


