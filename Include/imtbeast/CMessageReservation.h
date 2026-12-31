// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QtGlobal>


namespace imtbeast
{


class CWebSocketSession;


/**
	The memory a message of a client takes on the server, until this object is destroyed. A query has it until it is answered, because it
	waits for a worker with all its data.
*/
class CMessageReservation
{
public:
	/**
		\param	size	It is counted by the session already.
	*/
	CMessageReservation(const std::weak_ptr<CWebSocketSession>& sessionPtr, qint64 size);
	~CMessageReservation();

private:
	Q_DISABLE_COPY(CMessageReservation)

	const std::weak_ptr<CWebSocketSession> m_sessionPtr;
	const qint64 m_size;
};

typedef std::shared_ptr<CMessageReservation> MessageReservationPtr;


} // namespace imtbeast


