// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// First: the keywords of Qt are macros
#include <imtbeast/NetworkTypes.h>

// STL includes
#include <algorithm>
#include <deque>
#include <mutex>
#include <memory>

// Qt includes
#include <QtNetwork/QHostAddress>

// ImtCore includes
#include <imtbeast/CConnectionRegistration.h>
#include <imtbeast/CNetworkContext.h>
#include <imtbeast/IWebSocketConnection.h>


namespace imtbeast
{


/**
	A WebSocket connection: it reads the messages for its session and sends the messages of its queue one after another.
	\tparam	Stream	The socket, with or without TLS.
*/
template <class Stream>
class TWebSocketConnection:
			public IWebSocketConnection,
			public std::enable_shared_from_this<TWebSocketConnection<Stream>>
{
public:
	typedef http::request<http::empty_body> Request;

	TWebSocketConnection(
				CNetworkContext& networkContext,
				ConnectionRegistrationPtr&& registrationPtr,
				std::shared_ptr<ssl::context> tlsContextPtr,
				Stream&& stream,
				const QHostAddress& remoteAddress)
		:m_handler(networkContext.GetHandler()),
		m_settings(networkContext.GetSettings()),
		m_connectionId(registrationPtr->GetId()),
		m_registrationPtr(std::move(registrationPtr)),
		m_tlsContextPtr(std::move(tlsContextPtr)),
		m_stream(std::move(stream)),
		m_executor(m_stream.get_executor()),
		m_pingTimer(m_executor)
	{
		m_handshake.remoteAddress = remoteAddress;
	}

	~TWebSocketConnection() override
	{
		// The network is stopped before the connection has ended
		NotifyClosed();
	}

	/** Called in the strand. */
	void Run(Request&& request)
	{
		m_request = std::move(request);
		m_handshake.target = ToByteArray(m_request.target());
		m_handshake.forwardedFor = GetForwardedFor();
		m_handshake.subprotocol = SelectSubprotocol();

		websocket::stream_base::timeout timeout;
		timeout.handshake_timeout = s_handshakeTimeout;
		timeout.idle_timeout = s_webSocketIdleTimeout;
		timeout.keep_alive_pings = true;
		m_stream.set_option(timeout);
		// Checked while a compressed message is unpacked, too
		m_stream.read_message_max(std::size_t(m_settings.maxMessageSize));
		SetCompression();

		const std::string subprotocol = m_handshake.subprotocol.toStdString();
		if (!subprotocol.empty()){
			m_stream.set_option(websocket::stream_base::decorator([subprotocol](websocket::response_type& response){
				response.set(http::field::sec_websocket_protocol, subprotocol);
			}));
		}

		m_stream.async_accept(m_request, [self = this->shared_from_this()](error_code error){
			self->OnAccepted(error);
		});
	}

	// reimplemented (IWebSocketConnection)
	void Send(const QByteArray& message) override
	{
		Enqueue(message, false);
	}

	void ResumeReading() override
	{
		asio::post(m_executor, [self = this->shared_from_this()](){
			if (self->m_isReadingPaused && !self->m_isClosed){
				self->m_isReadingPaused = false;
				self->Read();
			}
		});
	}

	// reimplemented (IConnection)
	void Close() override
	{
		asio::post(m_executor, [self = this->shared_from_this()](){
			{
				std::lock_guard<std::mutex> lock(self->m_sendMutex);
				self->m_isQueueClosed = true;
			}
			self->m_isCloseRequested = true;
			if (!self->m_isWriting){
				self->SendClose();
			}
		});
	}

	void Abort() override
	{
		asio::post(m_executor, [self = this->shared_from_this()](){
			self->Finish();
		});
	}

private:
	// Compression of the WebSocket messages. A window of 2 KB takes 16 KB for each client, the biggest one 136 KB, and answers up to 20 KB
	// become nearly as small with it (measured with the answers of Puma and ProLife)
	static constexpr int s_compressionWindowBits = 11;
	static constexpr int s_maxCompressionWindowBits = 15;
	static constexpr int s_compressionLevel = 6;

	// Beast reads into the free room of a buffer: a small one makes a system call for every 512 bytes
	static constexpr qsizetype s_readSize = 64 * 1024;

	static constexpr std::chrono::seconds s_handshakeTimeout{10};
	static constexpr std::chrono::seconds s_webSocketIdleTimeout{300};

	// All methods below are called in the strand

	void SetCompression()
	{
		if (!m_settings.isCompressionEnabled){
			return;
		}

		websocket::permessage_deflate options;
		options.server_enable = true;
		options.compLevel = s_compressionLevel;
		options.server_max_window_bits = s_compressionWindowBits;
		// The window of the client can be limited only if it has offered that (RFC 7692, section 7.1.2.2), Firefox does not
		const bool isWindowLimitOffered = (m_request[http::field::sec_websocket_extensions].find("client_max_window_bits") != beast::string_view::npos);
		options.client_max_window_bits = isWindowLimitOffered ? s_compressionWindowBits : s_maxCompressionWindowBits;
		// Every message is compressed alone: the size of one message tells nothing about the others
		options.server_no_context_takeover = true;
		options.client_no_context_takeover = true;
		m_stream.set_option(options);
	}

	/** All fields as one list, as imthttp::CHttpRequest makes it. A proxy can add its address in a field of its own, after that of the client. */
	QByteArray GetForwardedFor() const
	{
		QByteArray retVal;
		const auto range = m_request.equal_range("X-Forwarded-For");
		for (auto iter = range.first; iter != range.second; ++iter){
			const QByteArray value = ToByteArray(iter->value());
			if (!retVal.isEmpty() && !value.isEmpty()){
				retVal += ", ";
			}
			retVal += value;
		}

		return retVal;
	}

	QString SelectSubprotocol() const
	{
		const QStringList offeredProtocols = QString::fromLatin1(ToByteArray(m_request[http::field::sec_websocket_protocol])).split(QLatin1Char(','));
		for (const QString& offeredProtocol : offeredProtocols){
			const QString subprotocol = offeredProtocol.trimmed();
			if (m_settings.webSocketSubprotocols.contains(subprotocol)){
				return subprotocol;
			}
		}

		return {};
	}

	void OnAccepted(error_code error)
	{
		// The head of the request is not needed any more
		m_request = {};

		if (error || m_isClosed){
			Finish();

			return;
		}

		m_isOpen = true;
		m_stream.text(true);

		m_sessionPtr = m_handler.OpenWebSocket(m_connectionId, m_handshake);
		if (!m_sessionPtr || m_isCloseRequested){
			SendClose();

			return;
		}

		StartPing();
		Read();
	}

	void Read()
	{
		m_stream.async_read(m_readBuffer, [self = this->shared_from_this()](error_code error, std::size_t /*size*/){
			self->OnRead(error);
		});
	}

	void OnRead(error_code error)
	{
		if (error || m_isClosed){
			Finish();

			return;
		}

		bool isReadingContinued = true;
		if (m_stream.got_text()){
			const asio::const_buffer data = m_readBuffer.cdata();
			isReadingContinued = m_sessionPtr->OnMessage(QByteArray(static_cast<const char*>(data.data()), qsizetype(data.size())));
		}

		m_readBuffer.consume(m_readBuffer.size());
		if (m_readBuffer.capacity() > std::size_t(s_readSize)){
			// One big message does not hold its memory while the connection lives
			m_readBuffer.shrink_to_fit();
		}

		if (isReadingContinued){
			Read();
		}
		else{
			m_isReadingPaused = true;
		}
	}

	// Called also by publishers. Only the first message schedules a write on the strand.
	void Enqueue(const QByteArray& message, bool isPing)
	{
		std::lock_guard<std::mutex> lock(m_sendMutex);
		if (m_isQueueClosed || (isPing && !m_sendQueue.empty())){
			return;
		}

		// The front is reserved for the writer. Allow one large message behind it.
		const qint64 size = std::max<qint64>(1, message.size());
		if ((m_sendQueue.size() > 1) && (m_waitingSize + size > m_settings.sendQueueLimit)){
			m_isQueueClosed = true;
			asio::post(m_executor, [self = this->shared_from_this()](){
				self->m_handler.OnWarning(QStringLiteral("The send queue for %1 is full, disconnecting").arg(self->m_handshake.remoteAddress.toString()));
				self->Finish();
			});

			return;
		}

		m_sendQueue.push_back(message);
		if (m_sendQueue.size() == 1){
			asio::post(m_executor, [self = this->shared_from_this()](){ self->WriteNext(); });
		}
		else{
			m_waitingSize += size;
		}
	}

	void WriteNext()
	{
		if (m_isClosed || m_isCloseSent || !m_isOpen){
			return;
		}

		{
			std::lock_guard<std::mutex> lock(m_sendMutex);
			m_writeData = m_sendQueue.front();
		}

		m_isWriting = true;
		m_stream.async_write(asio::buffer(m_writeData.constData(), std::size_t(m_writeData.size())), [self = this->shared_from_this()](error_code error, std::size_t /*size*/){
			self->OnWritten(error);
		});
	}

	void OnWritten(error_code error)
	{
		m_isWriting = false;
		m_writeData.clear();

		if (error || m_isClosed){
			Finish();

			return;
		}

		bool hasNext;
		{
			std::lock_guard<std::mutex> lock(m_sendMutex);
			m_sendQueue.pop_front();
			hasNext = !m_sendQueue.empty();
			if (hasNext){
				m_waitingSize -= std::max<qint64>(1, m_sendQueue.front().size());
			}
		}

		if (hasNext){
			WriteNext();
		}
		else if (m_isCloseRequested){
			SendClose();
		}
	}

	void SendClose()
	{
		if (m_isClosed || m_isCloseSent){
			return;
		}

		if (!m_isOpen){
			Finish();

			return;
		}

		m_isCloseSent = true;
		m_stream.async_close(websocket::close_code::going_away, [self = this->shared_from_this()](error_code /*error*/){
			self->Finish();
		});
	}

	void StartPing()
	{
		if (m_settings.webSocketPingMs <= 0){
			return;
		}

		m_pingTimer.expires_after(std::chrono::milliseconds(m_settings.webSocketPingMs));
		m_pingTimer.async_wait([self = this->shared_from_this()](error_code error){
			if (error || self->m_isClosed){
				return;
			}

			self->Enqueue((self->m_handshake.subprotocol == QLatin1String("graphql-transport-ws"))
						? QByteArrayLiteral(R"({"type": "ping"})")
						: QByteArrayLiteral(R"({"type": "ka"})"), true);

			self->StartPing();
		});
	}

	void Finish()
	{
		if (m_isClosed){
			return;
		}

		m_isClosed = true;

		m_pingTimer.cancel();
		{
			std::lock_guard<std::mutex> lock(m_sendMutex);
			m_isQueueClosed = true;
			m_sendQueue.clear();
		}

		// The operations in progress end with an error
		beast::get_lowest_layer(m_stream).close();

		NotifyClosed();
	}

	void NotifyClosed()
	{
		if (m_sessionPtr){
			const WebSocketSessionPtr sessionPtr = std::move(m_sessionPtr);
			m_sessionPtr.reset();

			sessionPtr->OnClosed();
		}
	}

private:
	INetworkHandler& m_handler;
	const NetworkSettings& m_settings;
	const ConnectionId m_connectionId;
	ConnectionRegistrationPtr m_registrationPtr;
	std::shared_ptr<ssl::context> m_tlsContextPtr;

	websocket::stream<Stream> m_stream;
	const asio::any_io_executor m_executor;
	asio::steady_timer m_pingTimer;
	beast::flat_buffer m_readBuffer;
	Request m_request;
	WebSocketHandshake m_handshake;
	WebSocketSessionPtr m_sessionPtr;

	QByteArray m_writeData;

	// Shared with Send(), including before the first write runs.
	std::mutex m_sendMutex;
	bool m_isQueueClosed = false;
	std::deque<QByteArray> m_sendQueue;
	/** Without the message that is being sent. */
	qint64 m_waitingSize = 0;

	bool m_isOpen = false;
	bool m_isWriting = false;
	bool m_isReadingPaused = false;
	bool m_isCloseRequested = false;
	bool m_isCloseSent = false;
	bool m_isClosed = false;
};


} // namespace imtbeast


