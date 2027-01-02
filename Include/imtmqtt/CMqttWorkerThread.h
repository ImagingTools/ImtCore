// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QAtomicInt>
#include <QtCore/QObject>
#include <QtNetwork/QSslConfiguration>

// ACF includes
#include <ilog/CLoggerBase.h>


class QThread;


namespace imtmqtt
{


class IMqttConnectionFactory;


/**
	Thread that serves a part of the connections of the broker.
	The listener gives it the descriptors of the accepted sockets. The worker thread creates the socket in its own thread,
	makes the TLS handshake if TLS is on, and then asks the connection factory to create the connection, which lives in
	the same thread. A socket whose TLS handshake does not end in the handshake time is closed.
	The worker thread counts its open sockets and changes the shared counter of the listener: it adds 1 when it takes a
	descriptor and subtracts 1 when the socket is destroyed.
*/
class CMqttWorkerThread: public QObject, public ilog::CLoggerBase
{
	Q_OBJECT
public:
	/**
		\param connectionFactory	Factory of the connections; it must live longer than the worker thread.
		\param handshakeTimeoutMs	Time limit of the TLS handshake in milliseconds.
		\param connectionCounter	Shared counter of the open connections of the listener.
	*/
	CMqttWorkerThread(
				IMqttConnectionFactory& connectionFactory,
				int handshakeTimeoutMs,
				QAtomicInt& connectionCounter);
	~CMqttWorkerThread() override;

	/**
		Start the thread.
		\return False if the thread is running already.
	*/
	bool Start();

	/**
		Close all sockets of the thread and stop it. The method waits until the thread ends.
		The connections are destroyed in their thread, so they see their sockets close.
	*/
	void Stop();

	bool IsRunning() const;

	/**
		Take an accepted socket. The method can be called from any thread; the socket is created in the worker thread.
		\param sslConfiguration	Configuration of the TLS server side; a null configuration means a plain TCP connection.
	*/
	void AddSocket(qintptr socketDescriptor, const QSslConfiguration& sslConfiguration);

	/**
		Get the number of the open sockets of this thread. It is used to give a new socket to the least loaded thread.
	*/
	int GetSocketCount() const;

private:
	/**
		Implementation data: the thread, the object that lives in it, the counters.
		The implementation may change the private part freely.
	*/
	struct Data;

	std::unique_ptr<Data> m_dataPtr;
};


} // namespace imtmqtt

