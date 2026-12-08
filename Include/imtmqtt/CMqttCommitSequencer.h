// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QByteArray>

// ImtCore includes
#include <imtmqtt/IMqttSessionStore.h>


namespace imtmqtt
{


/**
	Ordered group commit of the durable changes of the broker.

	The broker submits each change while it holds its registry lock, so the order of the tickets is the order of the
	in-memory changes and of their session snapshots. The commit runs outside the registry lock: the first thread that
	waits for an uncommitted ticket becomes the leader and commits the pending changes in ticket order with one
	IMqttSessionStore::CommitChanges() call; the other threads wait. A ticket is committed only together with all
	smaller tickets, so the durable state is always a prefix of the in-memory history. After a failed commit no further
	ticket is committed until Reset().

	Rules for the caller:
	- every submitted ticket is waited for by its submitter, otherwise its change may stay pending;
	- GetNextTicket() predicts the ticket of the next Submit() only while the caller holds the lock under which all
	  submissions happen (the registry lock of the broker).

	The sequencer never calls back into the broker, so a thread may wait while it holds the registry lock.
*/
class CMqttCommitSequencer
{
public:
	CMqttCommitSequencer();
	~CMqttCommitSequencer();

	/**
		Set the store and clear the pending changes and the failure. Call it only while no thread submits or waits.
	*/
	void Reset(IMqttSessionStore* storePtr);

	quint64 GetNextTicket() const;

	/**
		Append a change. \return Its ticket.
	*/
	quint64 Submit(const IMqttSessionStore::Change& change);

	/**
		Take a ticket without a change, to keep a ticket predicted with GetNextTicket(). It is committed as soon as all
		smaller tickets are, without a store call.
	*/
	quint64 SubmitEmpty();

	/**
		Wait until the ticket is committed. If no other thread commits, the calling thread commits as the leader.
		\param eventIdPtr	Receives the result of a CK_INCOMING_EVENT change: the event ID or empty if the store refused it.
		\return False if the ticket or a smaller ticket failed to commit.
	*/
	bool Wait(quint64 ticket, QByteArray* eventIdPtr = nullptr);

	/**
		Largest ticket that is committed. A queued message with a larger ticket must not be sent yet.
	*/
	quint64 GetCommittedTicket() const;

	bool IsFailed() const;

private:
	struct Data;
	std::unique_ptr<Data> m_dataPtr;
};


} // namespace imtmqtt


