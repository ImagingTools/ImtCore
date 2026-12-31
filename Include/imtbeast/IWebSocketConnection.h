// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>

// ImtCore includes
#include <imtbeast/IConnection.h>


namespace imtbeast
{


/**
	A WebSocket connection as the server sees it.
*/
class IWebSocketConnection: public IConnection
{
public:
	virtual void Send(const QByteArray& message) = 0;

	/** Read again after IWebSocketSession::OnMessage() has returned \c false. */
	virtual void ResumeReading() = 0;
};


} // namespace imtbeast


