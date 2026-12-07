// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>
#include <vector>

// Qt includes
#include <QtCore/QAtomicInt>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QSslConfiguration>
#include <QtNetwork/QTcpServer>

// ACF includes
#include <ilog/CLoggerBase.h>


namespace imtmqtt
{


class IMqttConnectionFactory;
class CMqttWorkerThread;


/**
	Listening socket of the broker.
	It accepts the connections in the thread where it was started and gives each one to the worker thread with the fewest
	sockets (CMqttWorkerThread). A connection over the limit of the connections is closed at once, without reading it.
	TLS is on when a TLS configuration is set before Start().
*/
class CMqttListener: public QTcpServer, public ilog::CLoggerBase
{
	Q_OBJECT
public:
	/**
		\param connectionFactory	Factory of the connections; it must live longer than the listener.
		\param threadCount			Number of the worker threads, at least 1.
		\param maxConnections		Largest number of the open connections, 0 - no limit.
		\param handshakeTimeoutMs	Time limit of the TLS handshake in milliseconds.
	*/
	CMqttListener(
				IMqttConnectionFactory& connectionFactory,
				int threadCount,
				int maxConnections,
				int handshakeTimeoutMs,
				QObject* parentPtr = nullptr);
	~CMqttListener() override;

	/**
		Set the configuration of the TLS server side. A null configuration turns TLS off.
		It takes effect for the connections accepted after the call.
	*/
	void SetSslConfiguration(const QSslConfiguration& sslConfiguration);
	bool IsTlsEnabled() const;

	/**
		Start the worker threads and listen.
		\return False if the port cannot be listened; the error is logged and the worker threads are stopped.
	*/
	bool Start(const QHostAddress& address, quint16 port);

	/**
		Stop listening, close all connections and stop the worker threads. The method waits until the threads end.
	*/
	void Stop();

	/**
		Get the number of the open connections of all worker threads.
	*/
	int GetConnectionCount() const;

protected:
	// reimplemented (QTcpServer)
	virtual void incomingConnection(qintptr socketDescriptor) override;

private:
	IMqttConnectionFactory& m_connectionFactory;
	const int m_threadCount;
	const int m_maxConnections;
	const int m_handshakeTimeoutMs;
	QSslConfiguration m_sslConfiguration;
	std::vector<std::unique_ptr<CMqttWorkerThread>> m_workerThreads;
	QAtomicInt m_connectionCounter;
};


} // namespace imtmqtt

