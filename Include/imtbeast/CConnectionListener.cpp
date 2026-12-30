// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
// First: the keywords of Qt are macros
#include <imtbeast/NetworkTypes.h>

#include <imtbeast/CConnectionListener.h>


// STL includes
#include <future>

// ImtCore includes
#include <imtbeast/CNetworkContext.h>


namespace imtbeast
{


// public methods

CConnectionListener::CConnectionListener(CNetworkContext& networkContext)
	:m_networkContext(networkContext),
	m_strand(asio::make_strand(networkContext.GetIoContext())),
	m_acceptor(m_strand),
	m_retryTimer(m_strand)
{
}


bool CConnectionListener::Open(const QHostAddress& address, quint16 port, QString& errorMessage)
{
	const bool isAny = (address == QHostAddress(QHostAddress::Any));

	error_code error;
	tcp::endpoint endpoint(tcp::v6(), port);
	if (!isAny){
		endpoint = tcp::endpoint(asio::ip::make_address(address.toString().toStdString(), error), port);
	}

	if (!error){
		m_acceptor.open(endpoint.protocol(), error);
		if (error && isAny){
			// The system has no IPv6
			endpoint = tcp::endpoint(tcp::v4(), port);
			m_acceptor.open(endpoint.protocol(), error);
		}
	}

	if (!error && isAny && endpoint.address().is_v6()){
		m_acceptor.set_option(asio::ip::v6_only(false), error);
	}

	if (!error){
#ifdef Q_OS_WIN
		// SO_REUSEADDR of Windows lets two programs listen on one port
		m_acceptor.set_option(asio::detail::socket_option::boolean<SOL_SOCKET, SO_EXCLUSIVEADDRUSE>(true), error);
#else
		m_acceptor.set_option(asio::socket_base::reuse_address(true), error);
#endif
	}

	if (!error){
		m_acceptor.bind(endpoint, error);
	}

	if (!error){
		m_acceptor.listen(asio::socket_base::max_listen_connections, error);
	}

	if (!error){
		m_port = m_acceptor.local_endpoint(error).port();
	}

	if (error){
		errorMessage = QString::fromLocal8Bit(error.message().c_str());
	}

	return !error;
}


void CConnectionListener::Accept()
{
	asio::post(m_strand, [self = this->shared_from_this()](){
		self->AcceptNext();
	});
}


void CConnectionListener::Close()
{
	const auto promisePtr = std::make_shared<std::promise<void>>();
	std::future<void> future = promisePtr->get_future();
	asio::post(m_strand, [self = this->shared_from_this(), promisePtr](){
		error_code error;
		self->m_retryTimer.cancel();
		self->m_acceptor.close(error);
		promisePtr->set_value();
	});
	future.wait();
}


quint16 CConnectionListener::GetPort() const
{
	return m_port;
}


// private methods

void CConnectionListener::AcceptNext()
{
	Q_ASSERT(m_strand.running_in_this_thread());

	if (!m_acceptor.is_open()){
		return;
	}

	// The strand in the call is that of the new connection, the handler comes in the strand of the acceptor
	m_acceptor.async_accept(asio::make_strand(m_networkContext.GetIoContext()), [self = this->shared_from_this()](error_code error, tcp::socket socket){
		if (!self->m_acceptor.is_open()){
			return;
		}

		if (error){
			// For example no more handles: the next connection is tried a little later, not in a busy loop
			self->m_retryTimer.expires_after(s_acceptRetryTimeout);
			self->m_retryTimer.async_wait([self](error_code timerError){
				if (!timerError && self->m_acceptor.is_open()){
					self->AcceptNext();
				}
			});

			return;
		}

		try{
			self->m_networkContext.OnAccepted(std::move(socket));
		}
		catch (const std::exception& exception){
			// Only this client is lost, the port goes on
			self->m_networkContext.GetHandler().OnWarning(QStringLiteral("A connection could not be created: %1").arg(QString::fromLocal8Bit(exception.what())));
		}

		self->AcceptNext();
	});
}


} // namespace imtbeast


