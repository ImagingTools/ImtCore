// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// First: the keywords of Qt are macros
#include <imtbeast/NetworkTypes.h>

// STL includes
#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>
#include <vector>

// Qt includes
#include <QtCore/QHash>
#include <QtCore/QThread>
#include <QtNetwork/QHostAddress>

// ImtCore includes
#include <imtbeast/imtbeast.h>
#include <imtbeast/CWarningLimiter.h>
#include <imtbeast/IConnection.h>
#include <imtbeast/INetworkHandler.h>
#include <imtbeast/NetworkSettings.h>
#include <imtbeast/WaitingRequest.h>


namespace imtbeast
{


/**
	What the connections of a server have in common: the threads, the list of the connections and the requests that wait for an answer.
*/
class CNetworkContext
{
public:
	CNetworkContext(INetworkHandler& handler, const NetworkSettings& settings);
	~CNetworkContext();

	INetworkHandler& GetHandler() const;
	const NetworkSettings& GetSettings() const;
	asio::io_context& GetIoContext();

	/**
		Set the encryption of the connections accepted from now on, \c nullptr for none.
	*/
	void SetTlsContext(const std::shared_ptr<ssl::context>& tlsContextPtr);

	/** Make a connection of an accepted socket. */
	void OnAccepted(tcp::socket&& socket);

	void SetConnection(ConnectionId connectionId, const ConnectionPtr& connectionPtr);
	void RemoveConnection(ConnectionId connectionId);
	ConnectionPtr FindConnection(ConnectionId connectionId) const;
	int GetConnectionCount() const;

	void AddWaitingRequest(const QByteArray& requestId, const WaitingRequest& request);
	bool HasWaitingRequest(const QByteArray& requestId) const;
	bool TakeWaitingRequest(const QByteArray& requestId, WaitingRequest& request);

	/** Keep all operations on one request or response on the same Qt event loop. */
	QObject& GetReceiver();
	QObject& GetBodyReader();

	void RunOn(QObject& worker, std::function<void()> function);

	void ReportFailedHandshake(const QHostAddress& remoteAddress, const error_code& error);

	/**
		Accept no connections from now on. The listeners are closed between this call and Stop().
	*/
	void PrepareStop();
	bool IsStopping() const;

	/**
		Close all connections and end the threads.
	*/
	void Stop();

private:
	Q_DISABLE_COPY(CNetworkContext)

	/** Each worker drains its queue before its event loop exits. */
	struct Worker
	{
		Worker();
		~Worker();

		QThread thread;
		QObject* target = nullptr;
	};

	class Workers
	{
	public:
		explicit Workers(int count);
		QObject& Next();
		void Drain();

	private:
		std::vector<Worker> m_workers;
		std::atomic<std::size_t> m_next{0};
	};

	void Run();
	std::vector<ConnectionPtr> GetConnections() const;
	bool WaitForConnections(std::chrono::seconds timeout);

private:
	INetworkHandler& m_handler;
	const NetworkSettings m_settings;

	mutable std::mutex m_connectionsMutex;
	std::condition_variable m_connectionsCondition;
	std::unordered_map<ConnectionId, std::weak_ptr<IConnection>> m_connections;
	std::atomic<ConnectionId> m_lastConnectionId{0};
	std::atomic<bool> m_isStopping{false};

	mutable std::mutex m_waitingRequestsMutex;
	QHash<QByteArray, WaitingRequest> m_waitingRequests;

	std::mutex m_tlsMutex;
	std::shared_ptr<ssl::context> m_tlsContextPtr;

	CWarningLimiter m_handshakeWarnings;
	CWarningLimiter m_connectionsLimitWarnings;

	Workers m_httpPool;
	Workers m_bodyPool;

	// Destroyed first: the operations that are not ended hold connections, which use the members above
	asio::io_context m_ioContext;
	std::optional<asio::executor_work_guard<asio::io_context::executor_type>> m_workGuard;
	std::vector<std::thread> m_threads;
};


} // namespace imtbeast


