// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QReadWriteLock>

#if QT_VERSION >= 0x060400
#include <QtNetwork/QSslServer>
#endif
#include <QtNetwork/QSslConfiguration>

// ImtCore  includes
#include <imtrest/CTcpServerComp.h>
#include <imtrest/IResponseDispatcher.h>
#include <imtrest/CSocketThread.h>


namespace imtrest
{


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

	imtrest::IRequestServlet* GetRequestServlet();
	imtrest::IProtocolEngine* GetProtocolEngine();
	imtrest::IWebSocketUpgradeHandler* GetWebSocketUpgradeHandler();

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

	// reimplemented (imtrest::IResponseDispatcher)
	virtual bool SendResponse(const QByteArray& requestId, ConstResponsePtr& response) const override;
	virtual bool SendRequest(const QByteArray& requestId, ConstRequestPtr& request) const override;

Q_SIGNALS:
	void NewThreadConnection(const IRequest* request, const QByteArray& subCommandId);

public Q_SLOTS:
	void Disconnected(QByteArray requestId);

	/**
		Stop the threads of the connections and wait for them. It can be called again, then it does nothing. The connections that wait
		for a thread are closed, and so are the new ones: the server serves nothing after it.
	*/
	void ShutdownServer();

protected:
	void AddSocketDescriptor(qintptr socketDescriptor);
	qintptr PopSocketDescriptor();

	// reimplemented (QTcpServer)
	virtual void incomingConnection(qintptr socketDescriptor) override;

protected:
	QList<QPointer<CSocketThread>> m_threadSocketList;
	CTcpServerComp& m_rootServer;
	mutable QList<qintptr> m_descriptorList;
	mutable QMutex m_descriptorListMutex;
	mutable QReadWriteLock m_threadSocketListGuard;
	bool m_isActive;
	bool m_isSecureConnection;
	QSslConfiguration m_sslConfiguration;
};


} // namespace imtrest


