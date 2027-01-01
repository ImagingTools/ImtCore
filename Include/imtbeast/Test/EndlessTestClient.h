// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>


/**
	Client that goes on sending after the server has ended its side of the connection, which QTcpSocket does not do. It waits in its calls.
*/
class EndlessTestClient
{
public:
	/**
		Send the request and then blocks without an end, until the server closes the connection.
		\return	Time in milliseconds until that, -1 if the connection is still open after \c limitMs.
	*/
	static int SendUntilClosed(int port, const QByteArray& requestData, int limitMs);
};


