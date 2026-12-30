// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// First: the keywords of Qt are macros
#include <imtbeast/NetworkTypes.h>

// STL includes
#include <memory>

// Qt includes
#include <QtNetwork/QHostAddress>


namespace imtbeast
{


class CNetworkContext;


/**
	Accepts the connections of one port.
*/
class CConnectionListener: public std::enable_shared_from_this<CConnectionListener>
{
public:
	explicit CConnectionListener(CNetworkContext& networkContext);

	/** Called once, before the other methods. */
	bool Open(const QHostAddress& address, quint16 port, QString& errorMessage);

	/** Accept the clients until Close(). */
	void Accept();

	/** Wait until the port is free. */
	void Close();

	quint16 GetPort() const;

private:
	/** Called in the strand. */
	void AcceptNext();

private:
	static constexpr std::chrono::milliseconds s_acceptRetryTimeout{100};

	CNetworkContext& m_networkContext;
	// The acceptor and the timer are used only here after Open(): they must not be used by two threads at the same time
	const asio::strand<asio::io_context::executor_type> m_strand;
	tcp::acceptor m_acceptor;
	asio::steady_timer m_retryTimer;
	quint16 m_port = 0;
};


} // namespace imtbeast


