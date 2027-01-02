// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttListener.h>
#include <imtmqtt/CMqttWorkerThread.h>
#include <imtmqtt/IMqttConnectionFactory.h>
#include <QtNetwork/QTcpSocket>
#include <algorithm>

namespace imtmqtt
{

CMqttListener::CMqttListener(IMqttConnectionFactory& connectionFactory, int threadCount,
		int maxConnections, int handshakeTimeoutMs, QObject* parentPtr)
	: QTcpServer(parentPtr), m_connectionFactory(connectionFactory),
	  m_threadCount(std::max(1, threadCount)), m_maxConnections(maxConnections),
	  m_handshakeTimeoutMs(handshakeTimeoutMs), m_connectionCounter(0)
{
}

CMqttListener::~CMqttListener()
{
	Stop();
}

void CMqttListener::SetSslConfiguration(const QSslConfiguration& sslConfiguration)
{
	m_sslConfiguration = sslConfiguration;
}

bool CMqttListener::IsTlsEnabled() const
{
	return !m_sslConfiguration.isNull();
}

bool CMqttListener::Start(const QHostAddress& address, quint16 port)
{
	if(isListening()){
		return false;
	}
	Stop();
	for(int i = 0; i < m_threadCount; ++i){
		auto worker = std::make_unique<CMqttWorkerThread>(m_connectionFactory, m_handshakeTimeoutMs, m_connectionCounter);
		if(!worker->Start()){
			Stop();
			return false;
		}
		m_workerThreads.emplace_back(std::move(worker));
	}
	if(!listen(address, port)){
		SendErrorMessage(0, QStringLiteral("Cannot start MQTT listener: %1").arg(errorString()));
		Stop();
		return false;
	}
	return true;
}

void CMqttListener::Stop()
{
	close();
	for(auto& worker : m_workerThreads){
		worker->Stop();
	}
	m_workerThreads.clear();
}

int CMqttListener::GetConnectionCount() const
{
	return m_connectionCounter.loadRelaxed();
}

void CMqttListener::incomingConnection(qintptr socketDescriptor)
{
	if(m_workerThreads.empty() || (m_maxConnections > 0 && GetConnectionCount() >= m_maxConnections)){
		QTcpSocket socket;
		if(socket.setSocketDescriptor(socketDescriptor)){
			socket.abort();
		}
		return;
	}
	auto best = std::min_element(m_workerThreads.begin(), m_workerThreads.end(),
		[](const auto& a, const auto& b){ return a->GetSocketCount() < b->GetSocketCount(); });
	(*best)->AddSocket(socketDescriptor, m_sslConfiguration);
}

} // namespace imtmqtt
