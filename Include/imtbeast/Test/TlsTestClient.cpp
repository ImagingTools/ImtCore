// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
// First: the keywords of Qt are macros
#include <imtbeast/NetworkTypes.h>

// STL includes
#include <chrono>
#include <thread>

#include "TlsTestClient.h"
#include "BeastTestCertificate.h"


using namespace imtbeast;


struct TlsTestClient::Impl
{
	asio::io_context ioContext;
	ssl::context tlsContext{ssl::context::tls_client};
	std::unique_ptr<SSL_SESSION, decltype(&SSL_SESSION_free)> sessionPtr{nullptr, &SSL_SESSION_free};
	bool isSessionContinued = false;
};


TlsTestClient::TlsTestClient(bool hasCertificate, bool isTls13)
	:m_implPtr(std::make_unique<Impl>())
{
	const int version = isTls13 ? TLS1_3_VERSION : TLS1_2_VERSION;
	SSL_CTX_set_min_proto_version(m_implPtr->tlsContext.native_handle(), version);
	SSL_CTX_set_max_proto_version(m_implPtr->tlsContext.native_handle(), version);

	if (hasCertificate){
		const QByteArray& certificate = BeastTestCertificate::s_certificatePem;
		const QByteArray& privateKey = BeastTestCertificate::s_privateKeyPem;
		m_implPtr->tlsContext.use_certificate(asio::buffer(certificate.constData(), std::size_t(certificate.size())), ssl::context::pem);
		m_implPtr->tlsContext.use_private_key(asio::buffer(privateKey.constData(), std::size_t(privateKey.size())), ssl::context::pem);
	}
}


TlsTestClient::~TlsTestClient()
{
}


QByteArray TlsTestClient::Exchange(int port, const QByteArray& data, int bytesPerSecond)
{
	ssl::stream<tcp::socket> stream(m_implPtr->ioContext, m_implPtr->tlsContext);
	SSL* const sslPtr = stream.native_handle();
	if (m_implPtr->sessionPtr){
		SSL_set_session(sslPtr, m_implPtr->sessionPtr.get());
	}

	error_code error;
	stream.next_layer().connect(tcp::endpoint(asio::ip::address_v4::loopback(), quint16(port)), error);
	if (!error){
		stream.handshake(ssl::stream_base::client, error);
	}
	if (error){
		return {};
	}

	m_implPtr->isSessionContinued = (SSL_session_reused(sslPtr) == 1);
	asio::write(stream, asio::buffer(data.constData(), std::size_t(data.size())), error);

	QByteArray retVal;
	const auto startTime = std::chrono::steady_clock::now();
	while (!error){
		if (bytesPerSecond > 0){
			std::this_thread::sleep_until(startTime + std::chrono::milliseconds(qint64(retVal.size()) * 1000 / bytesPerSecond));
		}

		char buffer[4096];
		const std::size_t size = stream.read_some(asio::buffer(buffer), error);
		retVal.append(buffer, qsizetype(size));
	}

	// With TLS 1.3 the ticket comes after the handshake
	m_implPtr->sessionPtr.reset(SSL_get1_session(sslPtr));
	// Otherwise OpenSSL takes the end of the connection for an error and does not continue the session
	SSL_set_shutdown(sslPtr, SSL_SENT_SHUTDOWN | SSL_RECEIVED_SHUTDOWN);

	return retVal;
}


bool TlsTestClient::IsSessionContinued() const
{
	return m_implPtr->isSessionContinued;
}


