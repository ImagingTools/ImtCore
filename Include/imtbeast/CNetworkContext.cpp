// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
// First: the keywords of Qt are macros
#include <imtbeast/NetworkTypes.h>

#include <imtbeast/CNetworkContext.h>


// STL includes
#include <algorithm>
#include <stdexcept>

// Qt includes
#include <QtCore/QDebug>

// ImtCore includes
#include <imtbeast/THttpConnection.h>


namespace imtbeast
{


namespace
{


constexpr std::chrono::seconds s_gracefulStopTimeout(2);
constexpr std::chrono::seconds s_forcedStopTimeout(5);


QHostAddress ToHostAddress(const tcp::socket& socket)
{
	error_code error;
	const tcp::endpoint endpoint = socket.remote_endpoint(error);
	if (error){
		return {};
	}

	// A socket for IPv4 and IPv6 gives the addresses of IPv4 as mapped ones
	const asio::ip::address address = endpoint.address();
	if (address.is_v6() && address.to_v6().is_v4_mapped()){
		return QHostAddress(asio::ip::make_address_v4(asio::ip::v4_mapped, address.to_v6()).to_uint());
	}

	return QHostAddress(QString::fromStdString(address.to_string()));
}


} // namespace


// public methods

CNetworkContext::CNetworkContext(INetworkHandler& handler, const NetworkSettings& settings)
	:m_handler(handler),
	m_settings(settings),
	m_httpPool(settings.httpThreads),
	m_bodyPool(settings.bodyThreads)
{
	m_workGuard.emplace(asio::make_work_guard(m_ioContext));
	try{
		for (int index = 0; index < std::max(1, m_settings.networkThreads); ++index){
			m_threads.emplace_back([this](){ Run(); });
		}
	}
	catch (...){
		// The destructor of this context will not run on a failed construction.
		m_workGuard.reset();
		m_ioContext.stop();
		for (std::thread& thread : m_threads){
			thread.join();
		}
		throw;
	}
}


CNetworkContext::~CNetworkContext()
{
	Stop();
}


INetworkHandler& CNetworkContext::GetHandler() const
{
	return m_handler;
}


const NetworkSettings& CNetworkContext::GetSettings() const
{
	return m_settings;
}


asio::io_context& CNetworkContext::GetIoContext()
{
	return m_ioContext;
}


void CNetworkContext::SetTlsContext(const std::shared_ptr<ssl::context>& tlsContextPtr)
{
	std::lock_guard<std::mutex> lock(m_tlsMutex);

	m_tlsContextPtr = tlsContextPtr;
}


void CNetworkContext::OnAccepted(tcp::socket&& socket)
{
	const ConnectionId connectionId = ++m_lastConnectionId;

	bool isLimitReached = false;
	{
		std::lock_guard<std::mutex> lock(m_connectionsMutex);

		if (m_isStopping){
			// The socket is closed by its destructor
			return;
		}

		isLimitReached = (int(m_connections.size()) >= m_settings.connectionsLimit);
		if (!isLimitReached){
			m_connections[connectionId];
		}
	}

	if (isLimitReached){
		int skippedCount = 0;
		if (m_connectionsLimitWarnings.Accept(skippedCount)){
			m_handler.OnWarning(QStringLiteral("The limit of %1 connections is reached, new ones are closed (%2 more since the last message)")
						.arg(m_settings.connectionsLimit).arg(skippedCount));
		}

		return;
	}

	ConnectionRegistrationPtr registrationPtr = std::make_unique<CConnectionRegistration>(*this, connectionId);
	CConnectionRegistration& registration = *registrationPtr;

	error_code error;
	socket.set_option(tcp::no_delay(true), error);
	// Finds the clients that have vanished without closing the connection while nothing is sent to them
	socket.set_option(asio::socket_base::keep_alive(true), error);

	std::shared_ptr<ssl::context> currentTlsContextPtr;
	{
		std::lock_guard<std::mutex> lock(m_tlsMutex);

		currentTlsContextPtr = m_tlsContextPtr;
	}

	const QHostAddress remoteAddress = ToHostAddress(socket);
	if (currentTlsContextPtr){
		typedef beast::ssl_stream<beast::tcp_stream> Stream;
		ssl::context& tlsContext = *currentTlsContextPtr;
		auto connectionPtr = std::make_shared<THttpConnection<Stream>>(
					*this, std::move(registrationPtr), currentTlsContextPtr, remoteAddress, std::move(socket), tlsContext);
		registration.SetConnection(connectionPtr);
		connectionPtr->Run();
	}
	else{
		auto connectionPtr = std::make_shared<THttpConnection<beast::tcp_stream>>(
					*this, std::move(registrationPtr), nullptr, remoteAddress, std::move(socket));
		registration.SetConnection(connectionPtr);
		connectionPtr->Run();
	}
}


void CNetworkContext::SetConnection(ConnectionId connectionId, const ConnectionPtr& connectionPtr)
{
	std::lock_guard<std::mutex> lock(m_connectionsMutex);

	m_connections[connectionId] = connectionPtr;
}


void CNetworkContext::RemoveConnection(ConnectionId connectionId)
{
	// Notified under the lock: Stop() can destroy this object as soon as the list is empty
	std::lock_guard<std::mutex> lock(m_connectionsMutex);

	m_connections.erase(connectionId);
	m_connectionsCondition.notify_all();
}


ConnectionPtr CNetworkContext::FindConnection(ConnectionId connectionId) const
{
	std::lock_guard<std::mutex> lock(m_connectionsMutex);

	const auto found = m_connections.find(connectionId);

	return (found != m_connections.end()) ? found->second.lock() : ConnectionPtr();
}


int CNetworkContext::GetConnectionCount() const
{
	std::lock_guard<std::mutex> lock(m_connectionsMutex);

	return int(m_connections.size());
}


void CNetworkContext::AddWaitingRequest(const QByteArray& requestId, const WaitingRequest& request)
{
	std::lock_guard<std::mutex> lock(m_waitingRequestsMutex);

	m_waitingRequests.insert(requestId, request);
}


bool CNetworkContext::HasWaitingRequest(const QByteArray& requestId) const
{
	std::lock_guard<std::mutex> lock(m_waitingRequestsMutex);

	return m_waitingRequests.contains(requestId);
}


bool CNetworkContext::TakeWaitingRequest(const QByteArray& requestId, WaitingRequest& request)
{
	std::lock_guard<std::mutex> lock(m_waitingRequestsMutex);

	const auto found = m_waitingRequests.find(requestId);
	if (found == m_waitingRequests.end()){
		return false;
	}

	request = std::move(found.value());
	m_waitingRequests.erase(found);

	return true;
}


void CNetworkContext::ReportFailedHandshake(const QHostAddress& remoteAddress, const error_code& error)
{
	int skippedCount = 0;
	if (m_handshakeWarnings.Accept(skippedCount)){
		m_handler.OnWarning(QStringLiteral("The TLS handshake with %1 has failed: %2 (%3 more since the last message)")
					.arg(remoteAddress.toString(), QString::fromLocal8Bit(error.message().c_str())).arg(skippedCount));
	}
}


void CNetworkContext::PrepareStop()
{
	// Under the lock no connection is added after the list is read
	std::lock_guard<std::mutex> lock(m_connectionsMutex);

	m_isStopping = true;
}


bool CNetworkContext::IsStopping() const
{
	return m_isStopping;
}


void CNetworkContext::Stop()
{
	if (m_threads.empty()){
		return;
	}

	PrepareStop();

	for (const ConnectionPtr& connectionPtr : GetConnections()){
		connectionPtr->Close();
	}

	if (!WaitForConnections(s_gracefulStopTimeout)){
		for (const ConnectionPtr& connectionPtr : GetConnections()){
			connectionPtr->Abort();
		}

		if (!WaitForConnections(s_forcedStopTimeout)){
			m_handler.OnWarning(QStringLiteral("%1 connections are left at the end of the server").arg(GetConnectionCount()));
		}
	}

	// The handler is not called after this, the connections that are left are destroyed with the context
	m_workGuard.reset();
	m_ioContext.stop();
	for (std::thread& thread : m_threads){
		thread.join();
	}
	m_threads.clear();
	// No strand can start another task. Finish tasks that may still post their result to the context.
	m_httpPool.Drain();
	m_bodyPool.Drain();
}


QObject& CNetworkContext::GetReceiver()
{
	return m_httpPool.Next();
}


QObject& CNetworkContext::GetBodyReader()
{
	return m_bodyPool.Next();
}


void CNetworkContext::RunOn(QObject& worker, std::function<void()> function)
{
	QMetaObject::invokeMethod(&worker, [this, function = std::move(function)](){
		try{
			function();
		}
		catch (const std::exception& error){
			m_handler.OnWarning(QStringLiteral("Error in an HTTP worker: %1").arg(QString::fromLocal8Bit(error.what())));
		}
		catch (...){
			m_handler.OnWarning(QStringLiteral("Unknown error in an HTTP worker"));
		}
	}, Qt::QueuedConnection);
}


// private methods

CNetworkContext::Worker::Worker()
{
	auto targetPtr = std::make_unique<QObject>();
	thread.start();
	if (!thread.isRunning()){
		throw std::runtime_error("Cannot start an HTTP worker");
	}

	target = targetPtr.release();
	target->moveToThread(&thread);
	QObject::connect(&thread, &QThread::finished, target, &QObject::deleteLater);
}


CNetworkContext::Worker::~Worker()
{
	QMetaObject::invokeMethod(target, [](){ QThread::currentThread()->quit(); }, Qt::QueuedConnection);
	thread.wait();
}


CNetworkContext::Workers::Workers(int count)
	:m_workers(std::size_t(std::max(count, 1)))
{
}


QObject& CNetworkContext::Workers::Next()
{
	return *m_workers[m_next++ % m_workers.size()].target;
}


void CNetworkContext::Workers::Drain()
{
	for (Worker& worker : m_workers){
		QMetaObject::invokeMethod(worker.target, [](){}, Qt::BlockingQueuedConnection);
	}
}


void CNetworkContext::Run()
{
	while (true){
		try{
			m_ioContext.run();

			return;
		}
		catch (const std::exception& error){
			// One connection must not end the thread of all
			qCritical() << "Error in a thread of the network:" << error.what();
		}
		catch (...){
			qCritical() << "Unknown error in a thread of the network";
		}
	}
}


std::vector<ConnectionPtr> CNetworkContext::GetConnections() const
{
	std::vector<ConnectionPtr> retVal;

	std::lock_guard<std::mutex> lock(m_connectionsMutex);

	retVal.reserve(m_connections.size());
	for (const auto& item : m_connections){
		if (ConnectionPtr connectionPtr = item.second.lock()){
			retVal.push_back(std::move(connectionPtr));
		}
	}

	return retVal;
}


bool CNetworkContext::WaitForConnections(std::chrono::seconds timeout)
{
	std::unique_lock<std::mutex> lock(m_connectionsMutex);

	return m_connectionsCondition.wait_for(lock, timeout, [this](){ return m_connections.empty(); });
}


} // namespace imtbeast


