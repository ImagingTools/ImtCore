// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QReadWriteLock>
#include <QtCore/QSet>
#include <QtCore/QThread>

#if QT_VERSION >= 0x060400
#include <QtNetwork/QSslServer>
#endif
#include <QtNetwork/QSslConfiguration>

// ImtCore  includes
#include <imthttp/CTcpServerComp.h>
#include <imthttp/IResponseDispatcher.h>
#include <imthttp/CTcpConnection.h>


namespace imthttp
{


/**
	Server of the connections. The sockets are read and written by a few threads, each of them serves many connections (CTcpConnection).
	The number of the threads does not depend on the number of the clients, it is limited by \c ThreadsLimit of the server component.
*/
class CMultiThreadServer :
#if QT_VERSION >= 0x060400
		public QSslServer,
#else
		public QTcpServer,
#endif
			virtual public ilog::CLoggerBase,
			virtual public IResponseDispatcher
{
	Q_OBJECT
public:
#if QT_VERSION >= 0x060400
	typedef QSslServer BaseClass;
#else
	typedef QTcpServer BaseClass;
#endif
	typedef ilog::CLoggerBase BaseClass2;

	explicit CMultiThreadServer(CTcpServerComp* rootServer);
	virtual ~CMultiThreadServer();

	imthttp::IRequestServlet* GetRequestServlet();
	imthttp::IProtocolEngine* GetProtocolEngine();

	[[nodiscard]] CConnectionTimeoutConfig GetConnectionTimeoutConfig() const;

	/**
		Get the limit of the unsent data of a socket in bytes, see CTcpServerComp::GetWriteHighWatermark().
	*/
	[[nodiscard]] qint64 GetWriteHighWatermark() const;

	[[nodiscard]] bool IsSecureConnection() const;
	void EnableSecureConnection(bool isSecureConnection = true);

	/**
		\brief Sets the sslConfiguration to use for all following incoming connections.
		\warning This method is only for secure connection. Call \c EnableSecureConnection before
		\warning You MUST call this method BEFORE start server!
		\sa QSslServer::setSslConfiguration
		\link https://doc.qt.io/qt-6/qsslserver.html#setSslConfiguration
	 */
	void SetSslConfiguration(const QSslConfiguration& sslConfiguration);

	/**
		Get the SSL configuration of the next connections, see SetSslConfiguration().
	*/
	[[nodiscard]] QSslConfiguration GetSslConfiguration() const;

	/**
		Send the responses with this ID to the connection. It is called in the thread of the connection.
	*/
	void RegisterRequest(const QByteArray& requestId, const CTcpConnection& connection);
	void UnregisterRequest(const QByteArray& requestId, const CTcpConnection& connection);

	/**
		Number of the connections that are served now. It should be called in the thread of the server.
	*/
	[[nodiscard]] int GetConnectionCount() const;

	/**
		Close a connection that is not served: the client is not left waiting for an answer.
	*/
	static void CloseSocketDescriptor(qintptr socketDescriptor);

	// reimplemented (imthttp::IResponseDispatcher)
	virtual bool SendResponse(const QByteArray& requestId, ConstResponsePtr& response) const override;
	virtual bool SendRequest(const QByteArray& requestId, ConstRequestPtr& request) const override;

Q_SIGNALS:
	void NewThreadConnection(const IRequest* request, const QByteArray& subCommandId);

public Q_SLOTS:
	/**
		Close the connections, stop their threads and wait for them. It can be called again, then it does nothing. The new connections
		are closed: the server serves nothing after it.
	*/
	void ShutdownServer();

protected:
	// reimplemented (QTcpServer)
	virtual void incomingConnection(qintptr socketDescriptor) override;

private:
	void StartConnection(qintptr socketDescriptor);
	void OnConnectionFinished(CTcpConnection* connectionPtr);

	/**
		Get the thread for the next connection.
	*/
	QThread* GetNextThread();

private:
	CTcpServerComp& m_rootServer;

	// Used only in the thread of the server
	QList<QThread*> m_threads;
	int m_nextThreadIndex = 0;
	QSet<CTcpConnection*> m_connections;
	// The value of QTcpServer for the time when the server accepts the clients
	const int m_acceptedConnectionsLimit;

	QHash<QByteArray, const CTcpConnection*> m_requestConnections;
	mutable QReadWriteLock m_requestConnectionsLock;

	bool m_isActive;
	bool m_isSecureConnection;
	QSslConfiguration m_sslConfiguration;
};


} // namespace imthttp


