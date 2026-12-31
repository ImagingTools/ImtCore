// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
// First: the keywords of Qt are macros
#include <imtbeast/NetworkTypes.h>

#include <imtbeast/CNetworkServer.h>


// STL includes
#include <algorithm>
#include <array>
#include <mutex>

// ImtCore includes
#include <imtbeast/CConnectionListener.h>
#include <imtbeast/CNetworkContext.h>
#include <imtbeast/IWebSocketConnection.h>


namespace imtbeast
{


// private struct CNetworkServer::Impl

struct CNetworkServer::Impl
{
	Impl(INetworkHandler& handler, const NetworkSettings& settings)
		:networkContext(handler, settings)
	{
	}

	CNetworkContext networkContext;

	std::mutex listenersMutex;
	typedef std::array<std::shared_ptr<CConnectionListener>, PR_COUNT> Listeners;
	Listeners listeners;
	bool isAccepting = false;
};


// public methods

CNetworkServer::CNetworkServer(INetworkHandler& handler, const NetworkSettings& settings)
	:m_implPtr(std::make_unique<Impl>(handler, settings))
{
}


CNetworkServer::~CNetworkServer()
{
	Stop();
}


bool CNetworkServer::Listen(const QHostAddress& address, quint16 mainPort, quint16 webSocketPort, QString& errorMessage)
{
	Impl::Listeners previous;
	{
		std::lock_guard<std::mutex> lock(m_implPtr->listenersMutex);
		if (m_implPtr->networkContext.IsStopping()){
			errorMessage = QStringLiteral("The server is stopped");

			return false;
		}

		// Both ports speak both protocols. Reuse a binding even if the roles have been exchanged.
		Impl::Listeners next;
		const auto prepare = [&](PortRole role, quint16 port){
			for (const auto& listener : m_implPtr->listeners){
				if (listener && listener->GetPort() == port){
					next[role] = listener;

					return true;
				}
			}

			next[role] = std::make_shared<CConnectionListener>(m_implPtr->networkContext);

			return next[role]->Open(address, port, errorMessage);
		};

		// Reserve the explicit port before the OS chooses a free main port.
		if (webSocketPort && (webSocketPort != mainPort) && !prepare(PR_WEBSOCKET, webSocketPort)){
			return false;
		}
		if (!prepare(PR_MAIN, mainPort)){
			return false;
		}

		previous.swap(m_implPtr->listeners);
		m_implPtr->listeners.swap(next);
		for (const auto& listener : m_implPtr->listeners){
			if (!listener){
				continue;
			}

			auto found = std::find(previous.begin(), previous.end(), listener);
			if (found != previous.end()){
				found->reset();
			}
			else if (m_implPtr->isAccepting){
				listener->Accept();
			}
		}
	}

	for (const auto& listener : previous){
		if (listener){
			listener->Close();
		}
	}

	return true;
}


void CNetworkServer::StartAccepting()
{
	std::lock_guard<std::mutex> lock(m_implPtr->listenersMutex);

	if (m_implPtr->isAccepting){
		return;
	}

	m_implPtr->isAccepting = true;
	for (const std::shared_ptr<CConnectionListener>& listenerPtr : m_implPtr->listeners){
		if (listenerPtr){
			listenerPtr->Accept();
		}
	}
}


void CNetworkServer::StopListening(PortRole role)
{
	std::shared_ptr<CConnectionListener> listenerPtr;
	{
		std::lock_guard<std::mutex> lock(m_implPtr->listenersMutex);

		listenerPtr.swap(m_implPtr->listeners[role]);
	}

	if (listenerPtr){
		listenerPtr->Close();
	}
}


bool CNetworkServer::IsListening(PortRole role) const
{
	std::lock_guard<std::mutex> lock(m_implPtr->listenersMutex);

	return m_implPtr->listeners[role] != nullptr;
}


quint16 CNetworkServer::GetPort(PortRole role) const
{
	std::lock_guard<std::mutex> lock(m_implPtr->listenersMutex);

	return m_implPtr->listeners[role] ? m_implPtr->listeners[role]->GetPort() : quint16(0);
}


bool CNetworkServer::SetTls(const TlsSettings* settingsPtr, QString& errorMessage)
{
	std::shared_ptr<ssl::context> contextPtr;
	if (settingsPtr != nullptr){
		contextPtr = std::make_shared<ssl::context>(ssl::context::tls_server);

		error_code error;
		contextPtr->set_options(ssl::context::default_workarounds | ssl::context::no_compression, error);
		if (!error && (SSL_CTX_set_min_proto_version(contextPtr->native_handle(), settingsPtr->isTls13Required ? TLS1_3_VERSION : TLS1_2_VERSION) != 1)){
			errorMessage = QStringLiteral("The version of TLS cannot be set");

			return false;
		}

		if (!error){
			contextPtr->use_certificate_chain(asio::buffer(settingsPtr->certificateChain.constData(), std::size_t(settingsPtr->certificateChain.size())), error);
		}

		if (!error){
			contextPtr->use_private_key(asio::buffer(settingsPtr->privateKey.constData(), std::size_t(settingsPtr->privateKey.size())), ssl::context::pem, error);
		}

		if (!error && (SSL_CTX_check_private_key(contextPtr->native_handle()) != 1)){
			errorMessage = QStringLiteral("The private key does not belong to the certificate");

			return false;
		}

		if (!error && !settingsPtr->clientAuthorities.isEmpty()){
			contextPtr->add_certificate_authority(asio::buffer(settingsPtr->clientAuthorities.constData(), std::size_t(settingsPtr->clientAuthorities.size())), error);
			if (!error){
				contextPtr->set_verify_mode(ssl::verify_peer | ssl::verify_fail_if_no_peer_cert, error);
			}

			// Without a name OpenSSL refuses the sessions that are continued if the clients are checked. The sessions of older settings are not
			// taken: their tickets have the keys of another context
			static constexpr unsigned char s_sessionContextId[] = "imtbeast";
			if (!error && (SSL_CTX_set_session_id_context(contextPtr->native_handle(), s_sessionContextId, sizeof(s_sessionContextId) - 1) != 1)){
				errorMessage = QStringLiteral("The ID of the TLS sessions cannot be set");

				return false;
			}
		}

		if (error){
			errorMessage = QString::fromLocal8Bit(error.message().c_str());

			return false;
		}
	}

	m_implPtr->networkContext.SetTlsContext(contextPtr);

	return true;
}


void CNetworkServer::Stop()
{
	m_implPtr->networkContext.PrepareStop();

	StopListening(PR_MAIN);
	StopListening(PR_WEBSOCKET);

	m_implPtr->networkContext.Stop();
}


bool CNetworkServer::Send(ConnectionId connectionId, const QByteArray& message) const
{
	const auto connectionPtr = std::dynamic_pointer_cast<IWebSocketConnection>(m_implPtr->networkContext.FindConnection(connectionId));
	if (!connectionPtr){
		return false;
	}

	connectionPtr->Send(message);

	return true;
}


void CNetworkServer::ResumeReading(ConnectionId connectionId) const
{
	const auto connectionPtr = std::dynamic_pointer_cast<IWebSocketConnection>(m_implPtr->networkContext.FindConnection(connectionId));
	if (connectionPtr){
		connectionPtr->ResumeReading();
	}
}


bool CNetworkServer::SendResponse(const QByteArray& requestId, const imthttp::ConstResponsePtr& responsePtr) const
{
	if (!responsePtr.IsValid()){
		return false;
	}

	WaitingRequest request;
	if (!m_implPtr->networkContext.TakeWaitingRequest(requestId, request)){
		return false;
	}

	request.connectionPtr->SendResponse(responsePtr, request.options);

	return true;
}


bool CNetworkServer::FailRequest(const QByteArray& requestId) const
{
	WaitingRequest request;
	if (!m_implPtr->networkContext.TakeWaitingRequest(requestId, request)){
		return false;
	}

	request.connectionPtr->FailRequest();

	return true;
}


bool CNetworkServer::HasWaitingRequest(const QByteArray& requestId) const
{
	return m_implPtr->networkContext.HasWaitingRequest(requestId);
}


int CNetworkServer::GetConnectionCount() const
{
	return m_implPtr->networkContext.GetConnectionCount();
}


} // namespace imtbeast


