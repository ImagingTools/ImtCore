// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttWorkerThread.h>
#include <imtmqtt/IMqttConnectionFactory.h>

#include <QtCore/QCoreApplication>
#include <QtCore/QEvent>
#include <QtCore/QElapsedTimer>
#include <QtCore/QVariant>
#include <QtCore/QMutex>
#include <QtCore/QPointer>
#include <QtCore/QSet>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtNetwork/QSslSocket>
#include <QtNetwork/QTcpSocket>
#include <algorithm>

namespace imtmqtt
{
namespace
{

void RejectDescriptor(qintptr descriptor)
{
	QTcpSocket socket;
	if(socket.setSocketDescriptor(descriptor)){
		socket.abort();
	}
}

} // namespace

struct CMqttWorkerThread::Data
{
	Data(IMqttConnectionFactory& factory, int timeout, QAtomicInt& total)
		: connectionFactory(factory), handshakeTimeoutMs(std::max(1, timeout)), totalCount(total)
	{
	}

	IMqttConnectionFactory& connectionFactory;
	const int handshakeTimeoutMs;
	QAtomicInt& totalCount;
	QAtomicInt localCount{0};
	QMutex mutex;
	QThread thread;
	QObject* context = nullptr;
	bool accepting = false;
	QSet<QTcpSocket*> sockets; // accessed only on the worker thread

	void CountDown()
	{
		localCount.fetchAndSubRelaxed(1);
		totalCount.fetchAndSubRelaxed(1);
	}

	void Adopt(qintptr descriptor, const QSslConfiguration& config, qint64 acceptedAt)
	{
		QTcpSocket* socket = config.isNull() ? new QTcpSocket(context) : new QSslSocket(context);
		socket->setProperty("_imtMqttAcceptedAtMs", QVariant::fromValue(acceptedAt));
		sockets.insert(socket);
		QObject::connect(socket, &QObject::destroyed, context, [this, socket](){
			sockets.remove(socket);
			CountDown();
		});
		if(!socket->setSocketDescriptor(descriptor)){
			delete socket;
			return;
		}
		// MQTT control packets are small and acknowledged one by one; Nagle's algorithm
		// combined with delayed ACK of the peer would stall each handshake step.
		socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
		QElapsedTimer clock;
		clock.start();
		const qint64 remaining = qint64(handshakeTimeoutMs) - (clock.msecsSinceReference() - acceptedAt);
		if(remaining <= 0){
			socket->abort();
			delete socket;
			return;
		}
		if(config.isNull()){
			connectionFactory.CreateConnection(socket);
			return;
		}

		auto* tls = static_cast<QSslSocket*>(socket);
		tls->setSslConfiguration(config);
		auto* timer = new QTimer(tls);
		timer->setSingleShot(true);
		timer->setTimerType(Qt::PreciseTimer);
		// Pending handshakes own their socket; after encrypted(), the factory takes over.
		const auto disconnected = QObject::connect(tls, &QTcpSocket::disconnected, tls, &QObject::deleteLater);
		const auto error = QObject::connect(tls, &QTcpSocket::errorOccurred, tls, [tls](QAbstractSocket::SocketError){
			tls->abort();
			tls->deleteLater();
		});
		QObject::connect(timer, &QTimer::timeout, tls, [tls](){
			tls->abort();
			tls->deleteLater();
		});
		QObject::connect(tls, &QSslSocket::encrypted, tls, [this, tls, timer, disconnected, error](){
			if(tls->state() != QAbstractSocket::ConnectedState){
				return;
			}
			timer->stop();
			timer->deleteLater();
			QObject::disconnect(disconnected);
			QObject::disconnect(error);
			connectionFactory.CreateConnection(tls);
		}, Qt::SingleShotConnection);
		timer->start(static_cast<int>(remaining));
		tls->startServerEncryption();
	}

	void CloseSockets()
	{
		QList<QPointer<QTcpSocket>> snapshot;
		for(auto* socket : sockets){
			snapshot.append(QPointer<QTcpSocket>(socket));
		}
		for(const auto& socket : snapshot){
			if(socket){
				socket->abort();
			}
		}
		// Let connections finish their own disconnect and deferred deletion first.
		QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
		// Any remaining sockets are children of the worker context or of a
		// connection owned by that context. Destroy the owners at thread exit.
		// Deleting a socket directly here would leave a dangling connection pointer.
	}
};

CMqttWorkerThread::CMqttWorkerThread(IMqttConnectionFactory& connectionFactory,
		int handshakeTimeoutMs, QAtomicInt& connectionCounter)
	: m_dataPtr(std::make_unique<Data>(connectionFactory, handshakeTimeoutMs, connectionCounter))
{
}

CMqttWorkerThread::~CMqttWorkerThread()
{
	Stop();
}

bool CMqttWorkerThread::Start()
{
	QMutexLocker locker(&m_dataPtr->mutex);
	if(m_dataPtr->accepting || m_dataPtr->thread.isRunning()){
		return false;
	}
	m_dataPtr->context = new QObject;
	m_dataPtr->context->moveToThread(&m_dataPtr->thread);
	QObject::connect(&m_dataPtr->thread, &QThread::finished, m_dataPtr->context, &QObject::deleteLater);
	m_dataPtr->thread.start();
	m_dataPtr->accepting = true;
	return true;
}

void CMqttWorkerThread::Stop()
{
	QObject* context = nullptr;
	{
		QMutexLocker locker(&m_dataPtr->mutex);
		if(!m_dataPtr->accepting){
			return;
		}
		m_dataPtr->accepting = false;
		context = m_dataPtr->context;
	}
	// Stop is called by the listener thread. Previously queued AddSocket calls
	// have already been posted under the same mutex and execute before this call.
	QMetaObject::invokeMethod(context, [data = m_dataPtr.get()](){ data->CloseSockets(); }, Qt::BlockingQueuedConnection);
	m_dataPtr->thread.quit();
	m_dataPtr->thread.wait();
	// QObject removes its signal connections before destroying children.
	// If a remaining socket was destroyed with the context, its counter
	// callback may not have run. The thread has ended, so reconcile once.
	const int residual = m_dataPtr->localCount.fetchAndStoreRelaxed(0);
	if(residual > 0) m_dataPtr->totalCount.fetchAndSubRelaxed(residual);
	m_dataPtr->sockets.clear();
	QMutexLocker locker(&m_dataPtr->mutex);
	m_dataPtr->context = nullptr;
}

bool CMqttWorkerThread::IsRunning() const
{
	QMutexLocker locker(&m_dataPtr->mutex);
	return m_dataPtr->accepting;
}

void CMqttWorkerThread::AddSocket(qintptr socketDescriptor, const QSslConfiguration& sslConfiguration)
{
	QMutexLocker locker(&m_dataPtr->mutex);
	if(!m_dataPtr->accepting){
		locker.unlock();
		RejectDescriptor(socketDescriptor);
		return;
	}
	QElapsedTimer clock;
	clock.start();
	const qint64 acceptedAt = clock.msecsSinceReference();
	m_dataPtr->localCount.fetchAndAddRelaxed(1);
	m_dataPtr->totalCount.fetchAndAddRelaxed(1);
	if(!QMetaObject::invokeMethod(m_dataPtr->context,
			[data = m_dataPtr.get(), socketDescriptor, sslConfiguration, acceptedAt](){ data->Adopt(socketDescriptor, sslConfiguration, acceptedAt); },
			Qt::QueuedConnection)){
		m_dataPtr->CountDown();
		locker.unlock();
		RejectDescriptor(socketDescriptor);
	}
}

int CMqttWorkerThread::GetSocketCount() const
{
	return m_dataPtr->localCount.loadRelaxed();
}

} // namespace imtmqtt
