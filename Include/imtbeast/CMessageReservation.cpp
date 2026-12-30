// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbeast/CMessageReservation.h>


// ImtCore includes
#include <imtbeast/CWebSocketSession.h>


namespace imtbeast
{


// public methods

CMessageReservation::CMessageReservation(const std::weak_ptr<CWebSocketSession>& sessionPtr, qint64 size)
	:m_sessionPtr(sessionPtr),
	m_size(size)
{
}


CMessageReservation::~CMessageReservation()
{
	if (const std::shared_ptr<CWebSocketSession> sessionPtr = m_sessionPtr.lock()){
		sessionPtr->OnReservationReleased(m_size);
	}
}


} // namespace imtbeast


