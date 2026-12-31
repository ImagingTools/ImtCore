// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QByteArray>


/**
	WebSocket client with compression, which QWebSocket does not have. It waits in its calls, at most 10 seconds.
*/
class CompressingTestClient
{
public:
	/**
		\param	isWindowLimitOffered	\c true to offer as Chrome does, \c false as Firefox does.
	*/
	CompressingTestClient(int port, bool isWindowLimitOffered);
	~CompressingTestClient();

	bool IsConnected() const;

	/** The accepted extension of the answer to the handshake. */
	QByteArray GetExtension() const;

	bool Send(const QByteArray& message);

	/** Get the next message, not the keep-alive of the server. Empty if the connection is closed. */
	QByteArray Receive();

	int GetCloseCode() const;

private:
	struct Impl;

	std::unique_ptr<Impl> m_implPtr;
};


