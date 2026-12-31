// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtNetwork/QHostAddress>


namespace imtbeast
{


/**
	What the client told in its request for a WebSocket connection. It does not change while the connection lives.
*/
struct WebSocketHandshake
{
	QHostAddress remoteAddress;
	QByteArray target;
	QByteArray forwardedFor;
	QString subprotocol;
};


} // namespace imtbeast


