// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial

// Boost includes, before Qt: its keywords are macros
#include <boost/asio/any_io_executor.hpp>
#include <boost/asio/dispatch.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ip/v6_only.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/ssl/context.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/strand.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/ssl.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/beast/websocket/ssl.hpp>

#include <imtbeast/CNetworkServer.h>


// STL includes
#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <future>
#include <limits>
#include <mutex>
#include <optional>
#include <sstream>
#include <thread>
#include <type_traits>
#include <unordered_map>

// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QDebug>
#include <QtCore/QHash>
#include <QtCore/QThreadPool>

// ImtCore includes
#include <imthttp/CConnectionTimeoutBehavior.h>
#include <imthttp/CHttpRequest.h>
#include <imthttp/CHttpResponse.h>
#include <imthttp/CHttpSender.h>
#include <imthttp/IStreamingResponse.h>


namespace imtbeast
{


namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = boost::beast::http;
namespace ssl = boost::asio::ssl;
namespace websocket = boost::beast::websocket;

using boost::system::error_code;
using tcp = boost::asio::ip::tcp;


namespace
{


constexpr std::uint32_t s_maxHeadSize = 64 * 1024;

// Compression of the WebSocket messages. A window of 2 KB takes 16 KB for each client, the biggest one 136 KB, and answers up to 20 KB
// become nearly as small with it (measured with the answers of Puma and ProLife)
constexpr int s_compressionWindowBits = 11;
constexpr int s_maxCompressionWindowBits = 15;
constexpr int s_compressionLevel = 6;

// Beast reads into the free room of a buffer: a small one makes a system call for every 512 bytes
constexpr qsizetype s_readSize = 64 * 1024;
constexpr qsizetype s_writeSize = 256 * 1024;

constexpr std::chrono::seconds s_handshakeTimeout(10);
constexpr std::chrono::seconds s_lingeringCloseTimeout(5);
constexpr std::chrono::seconds s_webSocketIdleTimeout(300);
constexpr std::chrono::milliseconds s_acceptRetryTimeout(100);
constexpr std::chrono::seconds s_gracefulStopTimeout(2);
constexpr std::chrono::seconds s_forcedStopTimeout(5);


QByteArray ToByteArray(beast::string_view text)
{
	return QByteArray(text.data(), qsizetype(text.size()));
}


QHostAddress ToHostAddress(const tcp::socket& socket)
{
	error_code error;
	const tcp::endpoint endpoint = socket.remote_endpoint(error);
	if (error){
		return {};
	}

	// A socket for IPv4 and IPv6 gives the addresses of IPv4 as mapped ones
	const asio::ip::address address = endpoint.address();
	if (address.is_v6() && address.to_v6().is_v4_mapped()){
		return QHostAddress(asio::ip::make_address_v4(asio::ip::v4_mapped, address.to_v6()).to_uint());
	}

	return QHostAddress(QString::fromStdString(address.to_string()));
}


/**
	A connection as the server sees it. The calls come from any thread, the connection moves them to its strand.
*/
class IConnection
{
public:
	virtual ~IConnection() = default;

	virtual void Send(const QByteArray& /*message*/)
	{
	}

	virtual void ResumeReading()
	{
	}

	virtual void SendResponse(const imthttp::ConstResponsePtr& /*responsePtr*/, const imthttp::CHttpSender::ResponseOptions& /*options*/)
	{
	}

	/** Answer that the request has failed and close. */
	virtual void FailRequest()
	{
	}

	/** End what is being done and close. */
	virtual void Close() = 0;

	/** Close at once. */
	virtual void Abort() = 0;
};

typedef std::shared_ptr<IConnection> ConnectionPtr;


} // namespace


// private class CNetworkServer::Impl

class CNetworkServer::Impl
{
public:
	typedef asio::strand<asio::io_context::executor_type> Strand;

	/**
		The place of a connection in the list of the server. It is passed on when HTTP becomes WebSocket, and leaves the list with the
		last of them.
	*/
	class CRegistration
	{
	public:
		CRegistration(Impl& server, ConnectionId connectionId)
			:m_server(server),
			m_connectionId(connectionId)
		{
		}

		~CRegistration()
		{
			std::lock_guard<std::mutex> lock(m_server.connectionsMutex);

			m_server.connections.erase(m_connectionId);
			m_server.connectionsCondition.notify_all();
		}

		ConnectionId GetId() const
		{
			return m_connectionId;
		}

		void SetConnection(const ConnectionPtr& connectionPtr)
		{
			std::lock_guard<std::mutex> lock(m_server.connectionsMutex);

			m_server.connections[m_connectionId] = connectionPtr;
		}

	private:
		Impl& m_server;
		const ConnectionId m_connectionId;
	};

	typedef std::unique_ptr<CRegistration> RegistrationPtr;

	/** A request that waits for its answer. It keeps the connection alive: nothing is read or written meanwhile. */
	struct WaitingRequest
	{
		ConnectionPtr connectionPtr;
		imthttp::CHttpSender::ResponseOptions options;
	};

	class CListener;

	Impl(INetworkHandler& networkHandler, const NetworkSettings& networkSettings);

	void Run();
	void OnAccepted(tcp::socket&& socket);
	ConnectionPtr FindConnection(ConnectionId connectionId) const;
	std::vector<ConnectionPtr> GetConnections() const;
	bool WaitForConnections(std::chrono::seconds timeout);

	void AddWaitingRequest(const QByteArray& requestId, const WaitingRequest& request);
	bool TakeWaitingRequest(const QByteArray& requestId, WaitingRequest& request);

	/** Do in a thread that may wait. */
	template <class Function>
	void RunBlocking(Function function)
	{
		httpPool.start(std::move(function));
	}

	INetworkHandler& handler;
	const NetworkSettings settings;

	mutable std::mutex connectionsMutex;
	std::condition_variable connectionsCondition;
	std::unordered_map<ConnectionId, std::weak_ptr<IConnection>> connections;
	std::atomic<ConnectionId> lastConnectionId{0};
	std::atomic<bool> isStopping{false};

	std::mutex waitingRequestsMutex;
	QHash<QByteArray, WaitingRequest> waitingRequests;

	mutable std::mutex tlsMutex;
	std::shared_ptr<ssl::context> tlsContextPtr;

	mutable std::mutex listenersMutex;
	std::array<std::shared_ptr<CListener>, PR_COUNT> listeners;
	bool isAccepting = false;

	QThreadPool httpPool;

	// Destroyed first: the operations that are not ended hold connections, which use the members above
	asio::io_context context;
	std::optional<asio::executor_work_guard<asio::io_context::executor_type>> workGuard;
	std::vector<std::thread> threads;
};


// WebSocket connection

namespace
{


template <class Stream>
class TWebSocketConnection:
			public IConnection,
			public std::enable_shared_from_this<TWebSocketConnection<Stream>>
{
public:
	typedef http::request<http::empty_body> Request;

	template <class Server>
	TWebSocketConnection(
				Server& server,
				typename Server::RegistrationPtr&& registrationPtr,
				std::shared_ptr<ssl::context> tlsContextPtr,
				Stream&& stream,
				const QHostAddress& remoteAddress)
		:m_handler(server.handler),
		m_settings(server.settings),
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
		m_handshake.forwardedFor = ToByteArray(m_request["X-Forwarded-For"]);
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

	// reimplemented (IConnection)
	void Send(const QByteArray& message) override
	{
		asio::post(m_executor, [self = this->shared_from_this(), message](){
			self->Enqueue(message);
		});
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

	void Close() override
	{
		asio::post(m_executor, [self = this->shared_from_this()](){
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

	void Enqueue(const QByteArray& message)
	{
		if (!m_isOpen || m_isClosed || m_isCloseRequested){
			return;
		}

		if (!m_sendQueue.empty() && (m_queuedSize + message.size() > m_settings.sendQueueLimit)){
			qWarning() << "WebSocket client" << m_handshake.remoteAddress.toString() << "does not read its data, it is disconnected";

			Finish();

			return;
		}

		m_sendQueue.push_back(message);
		m_queuedSize += message.size();

		if (!m_isWriting){
			WriteNext();
		}
	}

	void WriteNext()
	{
		m_isWriting = true;

		const QByteArray& message = m_sendQueue.front();
		m_stream.async_write(asio::buffer(message.constData(), std::size_t(message.size())), [self = this->shared_from_this()](error_code error, std::size_t /*size*/){
			self->OnWritten(error);
		});
	}

	void OnWritten(error_code error)
	{
		m_isWriting = false;

		if (error || m_isClosed){
			Finish();

			return;
		}

		m_queuedSize -= m_sendQueue.front().size();
		m_sendQueue.pop_front();

		if (!m_sendQueue.empty()){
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

			// The client that does not read gets no more of them
			if (self->m_sendQueue.empty()){
				self->Enqueue((self->m_handshake.subprotocol == QLatin1String("graphql-transport-ws"))
							? QByteArrayLiteral(R"({"type": "ping"})")
							: QByteArrayLiteral(R"({"type": "ka"})"));
			}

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
	std::shared_ptr<void> m_registrationPtr;
	std::shared_ptr<ssl::context> m_tlsContextPtr;

	websocket::stream<Stream> m_stream;
	const asio::any_io_executor m_executor;
	asio::steady_timer m_pingTimer;
	beast::flat_buffer m_readBuffer;
	Request m_request;
	WebSocketHandshake m_handshake;
	WebSocketSessionPtr m_sessionPtr;

	std::deque<QByteArray> m_sendQueue;
	qint64 m_queuedSize = 0;

	bool m_isOpen = false;
	bool m_isWriting = false;
	bool m_isReadingPaused = false;
	bool m_isCloseRequested = false;
	bool m_isCloseSent = false;
	bool m_isClosed = false;
};


// HTTP connection

template <class Stream, class Server>
class THttpConnection:
			public IConnection,
			public std::enable_shared_from_this<THttpConnection<Stream, Server>>
{
public:
	static constexpr bool s_isSecure = !std::is_same<Stream, beast::tcp_stream>::value;

	template <class... StreamArguments>
	THttpConnection(
				Server& server,
				typename Server::RegistrationPtr&& registrationPtr,
				std::shared_ptr<ssl::context> tlsContextPtr,
				const QHostAddress& remoteAddress,
				StreamArguments&&... streamArguments)
		:m_server(server),
		m_registrationPtr(std::move(registrationPtr)),
		m_tlsContextPtr(std::move(tlsContextPtr)),
		m_remoteAddress(remoteAddress),
		m_stream(std::forward<StreamArguments>(streamArguments)...),
		m_executor(m_stream.get_executor()),
		m_processingTimer(m_executor)
	{
	}

	void Run()
	{
		asio::dispatch(m_executor, [self = this->shared_from_this()](){
			if constexpr (s_isSecure){
				self->GetSocketStream().expires_after(s_handshakeTimeout);
				self->m_stream.async_handshake(ssl::stream_base::server, [self](error_code error){
					if (error){
						self->Finish();
					}
					else{
						self->ReadHead();
					}
				});
			}
			else{
				self->ReadHead();
			}
		});
	}

	// reimplemented (IConnection)
	void SendResponse(const imthttp::ConstResponsePtr& responsePtr, const imthttp::CHttpSender::ResponseOptions& options) override
	{
		if (dynamic_cast<const imthttp::IStreamingResponse*>(responsePtr.GetPtr()) != nullptr){
			asio::post(m_executor, [self = this->shared_from_this(), responsePtr, options](){
				self->StartStreaming(responsePtr, options);
			});

			return;
		}

		// Built here, not in the network: the response can be big
		QByteArray data;
		if (dynamic_cast<const imthttp::CHttpResponse*>(responsePtr.GetPtr()) == nullptr){
			data = responsePtr->GetData();
		}
		else if (!imthttp::CHttpSender::BuildResponseData(*responsePtr, data, options)){
			qWarning() << "The response cannot be built, the status code is" << responsePtr->GetStatusCode();

			data = CreateServerError(options.isConnectionClosing);
		}

		asio::post(m_executor, [self = this->shared_from_this(), data](){
			self->WriteResponse(data);
		});
	}

	void FailRequest() override
	{
		asio::post(m_executor, [self = this->shared_from_this()](){
			self->WriteAndClose(CreateServerError(true));
		});
	}

	void Close() override
	{
		asio::post(m_executor, [self = this->shared_from_this()](){
			// A request that is being processed gets its answer first
			self->m_isClosing = true;
			if (self->m_isIdle){
				self->Finish();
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
	enum ParseResult
	{
		PR_INVALID,
		PR_REJECTED,
		PR_INCOMPLETE,
		PR_COMPLETE
	};

	static QByteArray CreateServerError(bool isConnectionClosing)
	{
		return imthttp::CConnectionTimeoutBehavior::CreateHttpInternalServerErrorResponse(QDateTime::currentDateTimeUtc(), isConnectionClosing);
	}

	beast::tcp_stream& GetSocketStream()
	{
		return beast::get_lowest_layer(m_stream);
	}

	// The methods below are called in the strand, except Parse()

	void SetTimeout(int timeoutMs)
	{
		if (timeoutMs > 0){
			GetSocketStream().expires_after(std::chrono::milliseconds(timeoutMs));
		}
		else{
			GetSocketStream().expires_never();
		}
	}

	void ReadHead()
	{
		if (m_isClosing || m_isClosed){
			Finish();

			return;
		}

		m_isIdle = true;

		m_headParser.emplace();
		m_headParser->header_limit(s_maxHeadSize);
		// The policy of the request limits the body, see imthttp::IHttpRequestBodyPolicy
		m_headParser->body_limit(std::numeric_limits<std::uint64_t>::max());

		SetTimeout(m_server.settings.keepAliveMs);
		http::async_read_header(m_stream, m_readBuffer, *m_headParser, [self = this->shared_from_this()](error_code error, std::size_t /*size*/){
			self->OnHeadRead(error);
		});
	}

	void OnHeadRead(error_code error)
	{
		m_isIdle = false;

		if (m_isClosed){
			return;
		}

		if (error){
			const bool isInvalid = (error.category() == make_error_code(http::error::end_of_stream).category())
						&& (error != http::error::end_of_stream)
						&& (error != http::error::partial_message);
			if (isInvalid){
				WriteAndClose(imthttp::CConnectionTimeoutBehavior::CreateHttpBadRequestResponse(QDateTime::currentDateTimeUtc()));
			}
			else{
				Finish();
			}

			return;
		}

		if (websocket::is_upgrade(m_headParser->get())){
			UpgradeToWebSocket();

			return;
		}

		// The request of imthttp decides about its body by the head, as it does in CSocket. It gets only a head that Beast has accepted
		std::ostringstream head;
		head << m_headParser->get().base();
		const std::string headText = head.str();

		const asio::const_buffer rest = m_readBuffer.cdata();
		QByteArray data(headText.data(), qsizetype(headText.size()));
		data.append(static_cast<const char*>(rest.data()), qsizetype(rest.size()));
		m_readBuffer.consume(m_readBuffer.size());
		m_headParser.reset();

		ParseBlocking(data);
	}

	void UpgradeToWebSocket()
	{
		const QByteArray origin = ToByteArray(m_headParser->get()[http::field::origin]);
		if (!m_server.settings.allowedOrigins.isEmpty() && !origin.isEmpty() && !m_server.settings.allowedOrigins.contains(origin)){
			WriteAndClose(QByteArrayLiteral("HTTP/1.1 403 Forbidden\r\nConnection: close\r\nContent-Length: 0\r\n\r\n"));

			return;
		}

		if (m_readBuffer.size() > 0){
			// The client has to wait for the answer to its handshake (RFC 6455, section 4.1)
			WriteAndClose(imthttp::CConnectionTimeoutBehavior::CreateHttpBadRequestResponse(QDateTime::currentDateTimeUtc()));

			return;
		}

		// The timeouts are of the WebSocket stream from now on
		GetSocketStream().expires_never();
		m_isClosed = true;

		typename Server::CRegistration& registration = *m_registrationPtr;
		auto connectionPtr = std::make_shared<TWebSocketConnection<Stream>>(
					m_server,
					std::move(m_registrationPtr),
					std::move(m_tlsContextPtr),
					std::move(m_stream),
					m_remoteAddress);
		registration.SetConnection(connectionPtr);

		connectionPtr->Run(m_headParser->release());

		if (m_server.isStopping){
			// The server could look for the connections to close before this one has replaced the HTTP one
			connectionPtr->Close();
		}
	}

	void ParseBlocking(const QByteArray& data)
	{
		// The policy of the body can ask a disk or a database, the receiver of the body writes to a file
		GetSocketStream().expires_never();
		m_server.RunBlocking([self = this->shared_from_this(), data](){
			QByteArray message;
			QByteArray rest;
			ParseResult result = PR_INVALID;
			try{
				result = self->Parse(data, message, rest);
			}
			catch (const std::exception& error){
				qWarning() << "The request cannot be parsed:" << error.what();
			}

			asio::post(self->m_executor, [self, result, message, rest](){
				self->OnParsed(result, message, rest);
			});
		});
	}

	/** Called in a thread that may wait. The strand does nothing with the request meanwhile. */
	ParseResult Parse(const QByteArray& data, QByteArray& message, QByteArray& rest)
	{
		if (!m_requestPtr.IsValid()){
			m_requestPtr = m_server.handler.CreateHttpRequest();
		}

		auto* requestPtr = dynamic_cast<imthttp::CHttpRequest*>(m_requestPtr.GetPtr());
		if (requestPtr == nullptr){
			message = CreateServerError(true);

			return PR_REJECTED;
		}

		requestPtr->SetRemoteAddress(m_remoteAddress);

		qsizetype consumedCount = 0;
		if (!requestPtr->ExecuteHttpParser(data, nullptr, consumedCount)){
			return PR_INVALID;
		}

		if (requestPtr->TakeHeadAction(message) == imthttp::IRequest::HA_REJECT){
			return PR_REJECTED;
		}

		if (requestPtr->GetState() != imthttp::IRequest::RS_MESSAGE_COMPLETE){
			return PR_INCOMPLETE;
		}

		rest = data.mid(consumedCount);

		return PR_COMPLETE;
	}

	void OnParsed(ParseResult result, const QByteArray& message, const QByteArray& rest)
	{
		if (m_isClosed){
			m_requestPtr.Reset();

			return;
		}

		switch (result){
		case PR_INVALID:
			m_requestPtr.Reset();
			WriteAndClose(imthttp::CConnectionTimeoutBehavior::CreateHttpBadRequestResponse(QDateTime::currentDateTimeUtc()));
			break;

		case PR_REJECTED:
			m_requestPtr.Reset();
			WriteAndClose(message);
			break;

		case PR_INCOMPLETE:
			if (message.isEmpty()){
				ReadBody();
			}
			else{
				// 100 Continue
				Write(message, [](THttpConnection& self){ self.ReadBody(); });
			}
			break;

		case PR_COMPLETE:
			if (!rest.isEmpty()){
				// The beginning of the next request
				const std::size_t size = asio::buffer_copy(m_readBuffer.prepare(std::size_t(rest.size())), asio::buffer(rest.constData(), std::size_t(rest.size())));
				m_readBuffer.commit(size);
			}

			ProcessRequest();
			break;
		}
	}

	void ReadBody()
	{
		if (m_bodyBuffer.isEmpty()){
			m_bodyBuffer.resize(s_readSize);
		}

		SetTimeout(m_server.settings.requestInactivityMs);
		m_stream.async_read_some(asio::buffer(m_bodyBuffer.data(), std::size_t(m_bodyBuffer.size())), [self = this->shared_from_this()](error_code error, std::size_t size){
			if (error || self->m_isClosed){
				self->m_requestPtr.Reset();
				self->Finish();

				return;
			}

			self->ParseBlocking(QByteArray(self->m_bodyBuffer.constData(), qsizetype(size)));
		});
	}

	void ProcessRequest()
	{
		m_bodyBuffer.clear();

		typename Server::WaitingRequest waitingRequest;
		waitingRequest.connectionPtr = this->shared_from_this();
		waitingRequest.options.isConnectionClosing = m_isClosing || !m_requestPtr->IsConnectionPersistent();
		waitingRequest.options.isBodyOmitted = m_requestPtr->IsResponseBodyOmitted();
		waitingRequest.options.isChunkedAllowed = m_requestPtr->IsChunkedResponseAllowed();

		m_isClosing = waitingRequest.options.isConnectionClosing;
		m_requestId = m_requestPtr->GetRequestId();
		m_server.AddWaitingRequest(m_requestId, waitingRequest);

		if (m_server.settings.requestProcessingMs > 0){
			m_processingTimer.expires_after(std::chrono::milliseconds(m_server.settings.requestProcessingMs));
			m_processingTimer.async_wait([self = this->shared_from_this(), requestId = m_requestId](error_code error){
				if (!error){
					self->OnProcessingTimeout(requestId);
				}
			});
		}

		m_server.handler.ProcessHttpRequest(std::move(m_requestPtr));
	}

	void OnProcessingTimeout(const QByteArray& requestId)
	{
		typename Server::WaitingRequest request;
		if (!m_isClosed && m_server.TakeWaitingRequest(requestId, request)){
			WriteAndClose(imthttp::CConnectionTimeoutBehavior::CreateHttpProcessingTimeoutResponse(QDateTime::currentDateTimeUtc()));
		}
	}

	void WriteResponse(const QByteArray& data)
	{
		m_processingTimer.cancel();

		Write(data, [](THttpConnection& self){ self.FinishResponse(); });
	}

	void WriteAndClose(const QByteArray& data)
	{
		m_isClosing = true;

		WriteResponse(data);
	}

	void FinishResponse()
	{
		if (m_isClosing){
			CloseGracefully();
		}
		else{
			ReadHead();
		}
	}

	typedef void (*WrittenHandler)(THttpConnection& self);

	void Write(const QByteArray& data, WrittenHandler handler)
	{
		m_writtenHandler = handler;
		m_writtenSize = 0;
		m_writeData = data;

		WriteSome();
	}

	void WriteSome()
	{
		if (m_isClosed){
			AbortBodySource();

			return;
		}

		if (m_writtenSize >= m_writeData.size()){
			m_writeData.clear();
			m_writtenHandler(*this);

			return;
		}

		// The time is limited without progress only, a big response to a slow client may take long
		SetTimeout(m_server.settings.requestInactivityMs);
		const qsizetype size = std::min(s_writeSize, m_writeData.size() - m_writtenSize);
		m_stream.async_write_some(asio::buffer(m_writeData.constData() + m_writtenSize, std::size_t(size)), [self = this->shared_from_this()](error_code error, std::size_t writtenSize){
			if (error){
				self->Finish();
				self->AbortBodySource();

				return;
			}

			self->m_writtenSize += qsizetype(writtenSize);
			self->WriteSome();
		});
	}

	void StartStreaming(const imthttp::ConstResponsePtr& responsePtr, const imthttp::CHttpSender::ResponseOptions& options)
	{
		m_processingTimer.cancel();

		if (m_isClosed){
			return;
		}

		GetSocketStream().expires_never();
		m_server.RunBlocking([self = this->shared_from_this(), responsePtr, options](){
			const auto* streamingResponsePtr = dynamic_cast<const imthttp::IStreamingResponse*>(responsePtr.GetPtr());

			QByteArray head;
			const qint64 bodySize = streamingResponsePtr->GetBodySize();
			imthttp::CHttpSender::BodyFraming framing = imthttp::CHttpSender::BF_NONE;
			imthttp::IResponseBodySourcePtr sourcePtr;
			bool isStarted = imthttp::CHttpSender::BuildStreamingResponseHead(*responsePtr, bodySize, options, head, framing);
			if (isStarted && (framing != imthttp::CHttpSender::BF_NONE)){
				sourcePtr = streamingResponsePtr->CreateBodySource();
				isStarted = sourcePtr != nullptr;
			}

			asio::post(self->m_executor, [self, isStarted, head, framing, bodySize, sourcePtr = std::shared_ptr<imthttp::IResponseBodySource>(std::move(sourcePtr))](){
				if (!isStarted){
					self->WriteAndClose(CreateServerError(true));

					return;
				}

				self->OnStreamingStarted(head, framing, bodySize, sourcePtr);
			});
		});
	}

	void OnStreamingStarted(
				const QByteArray& head,
				imthttp::CHttpSender::BodyFraming framing,
				qint64 bodySize,
				const std::shared_ptr<imthttp::IResponseBodySource>& sourcePtr)
	{
		if (!sourcePtr){
			// HEAD, 304 and so on
			WriteResponse(head);

			return;
		}

		m_bodySourcePtr = sourcePtr;
		m_bodyFraming = framing;
		m_remainingBodySize = (framing == imthttp::CHttpSender::BF_CONTENT_LENGTH) ? bodySize : -1;
		if (framing == imthttp::CHttpSender::BF_UNTIL_CLOSE){
			m_isClosing = true;
		}

		std::weak_ptr<THttpConnection> connectionPtr = this->weak_from_this();
		m_bodySourcePtr->SetDataAvailableHandler([connectionPtr](){
			if (const std::shared_ptr<THttpConnection> self = connectionPtr.lock()){
				asio::post(self->m_executor, [self](){
					if (self->m_waitingSelfPtr){
						self->m_waitingSelfPtr.reset();
						self->ReadBodySource();
					}
					else{
						self->m_isBodyDataAnnounced = true;
					}
				});
			}
		});

		Write(head, [](THttpConnection& self){ self.ReadBodySource(); });
	}

	void ReadBodySource()
	{
		if (m_remainingBodySize == 0){
			EndStreaming(true);

			return;
		}

		GetSocketStream().expires_never();

		m_isBodyDataAnnounced = false;

		const qint64 maxSize = (m_remainingBodySize > 0) ? std::min<qint64>(s_writeSize, m_remainingBodySize) : qint64(s_writeSize);
		m_server.RunBlocking([self = this->shared_from_this(), sourcePtr = m_bodySourcePtr, maxSize](){
			QByteArray data;
			const imthttp::IResponseBodySource::ReadResult result = sourcePtr->Read(data, maxSize);

			asio::post(self->m_executor, [self, result, data](){
				self->OnBodySourceRead(result, data);
			});
		});
	}

	void OnBodySourceRead(imthttp::IResponseBodySource::ReadResult result, const QByteArray& data)
	{
		if (m_isClosed){
			AbortBodySource();

			return;
		}

		switch (result){
		case imthttp::IResponseBodySource::RR_DATA:
			if ((m_remainingBodySize >= 0) && (data.size() > m_remainingBodySize)){
				EndStreaming(false);

				return;
			}

			if (m_remainingBodySize >= 0){
				m_remainingBodySize -= data.size();
			}

			Write(
						(m_bodyFraming == imthttp::CHttpSender::BF_CHUNKED) ? imthttp::CHttpSender::CreateChunk(data) : data,
						[](THttpConnection& self){ self.ReadBodySource(); });
			break;

		case imthttp::IResponseBodySource::RR_WAIT:
			if (m_isBodyDataAnnounced){
				// The data have come between the reading and this call
				ReadBodySource();
			}
			else{
				m_waitingSelfPtr = this->shared_from_this();
			}
			break;

		case imthttp::IResponseBodySource::RR_END:
			// A known size is not reached
			EndStreaming(m_remainingBodySize < 0);
			break;

		case imthttp::IResponseBodySource::RR_ERROR:
			EndStreaming(false);
			break;
		}
	}

	void EndStreaming(bool isComplete)
	{
		if (!isComplete){
			// The client sees by the broken connection that the response is not complete
			AbortBodySource();
			Finish();

			return;
		}

		m_bodySourcePtr.reset();

		if (m_bodyFraming == imthttp::CHttpSender::BF_CHUNKED){
			Write(imthttp::CHttpSender::CreateLastChunk(), [](THttpConnection& self){ self.FinishResponse(); });
		}
		else{
			FinishResponse();
		}
	}

	void AbortBodySource()
	{
		if (m_bodySourcePtr){
			m_server.RunBlocking([sourcePtr = std::move(m_bodySourcePtr)](){
				sourcePtr->Abort();
			});
			m_bodySourcePtr.reset();
		}
	}

	/** Close so that the client gets the whole response (RFC 9112, section 9.6). */
	void CloseGracefully()
	{
		GetSocketStream().expires_after(s_lingeringCloseTimeout);

		if constexpr (s_isSecure){
			m_stream.async_shutdown([self = this->shared_from_this()](error_code /*error*/){
				self->Finish();
			});
		}
		else{
			error_code error;
			GetSocketStream().socket().shutdown(tcp::socket::shutdown_send, error);
			m_bodyBuffer.resize(4096);
			Drain();
		}
	}

	void Drain()
	{
		m_stream.async_read_some(asio::buffer(m_bodyBuffer.data(), std::size_t(m_bodyBuffer.size())), [self = this->shared_from_this()](error_code error, std::size_t /*size*/){
			if (error || self->m_isClosed){
				self->Finish();
			}
			else{
				self->Drain();
			}
		});
	}

	void Finish()
	{
		if (m_isClosed){
			return;
		}

		m_isClosed = true;
		m_processingTimer.cancel();
		GetSocketStream().close();

		typename Server::WaitingRequest request;
		m_server.TakeWaitingRequest(m_requestId, request);

		if (const std::shared_ptr<THttpConnection> self = std::move(m_waitingSelfPtr)){
			m_waitingSelfPtr.reset();
			AbortBodySource();
		}
	}

private:
	Server& m_server;
	typename Server::RegistrationPtr m_registrationPtr;
	std::shared_ptr<ssl::context> m_tlsContextPtr;
	const QHostAddress m_remoteAddress;

	Stream m_stream;
	// Kept: the stream has none after it is moved to a WebSocket connection
	const asio::any_io_executor m_executor;
	asio::steady_timer m_processingTimer;
	beast::flat_buffer m_readBuffer;
	std::optional<http::request_parser<http::empty_body>> m_headParser;

	imthttp::IRequestUniquePtr m_requestPtr;
	QByteArray m_requestId;
	QByteArray m_bodyBuffer;

	QByteArray m_writeData;
	qsizetype m_writtenSize = 0;
	WrittenHandler m_writtenHandler = nullptr;

	std::shared_ptr<imthttp::IResponseBodySource> m_bodySourcePtr;
	imthttp::CHttpSender::BodyFraming m_bodyFraming = imthttp::CHttpSender::BF_NONE;
	qint64 m_remainingBodySize = -1;
	bool m_isBodyDataAnnounced = false;
	// Set while the source of the body has no data: no operation holds the connection then
	std::shared_ptr<THttpConnection> m_waitingSelfPtr;

	bool m_isIdle = false;
	bool m_isClosing = false;
	bool m_isClosed = false;
};


} // namespace


// private class CNetworkServer::Impl::CListener

class CNetworkServer::Impl::CListener: public std::enable_shared_from_this<CListener>
{
public:
	explicit CListener(Impl& server)
		:m_server(server),
		m_acceptor(asio::make_strand(server.context)),
		m_retryTimer(m_acceptor.get_executor())
	{
	}

	bool Open(const QHostAddress& address, quint16 port, QString& errorMessage)
	{
		const bool isAny = (address == QHostAddress(QHostAddress::Any));

		error_code error;
		tcp::endpoint endpoint(tcp::v6(), port);
		if (!isAny){
			endpoint = tcp::endpoint(asio::ip::make_address(address.toString().toStdString(), error), port);
		}

		if (!error){
			m_acceptor.open(endpoint.protocol(), error);
			if (error && isAny){
				// The system has no IPv6
				endpoint = tcp::endpoint(tcp::v4(), port);
				m_acceptor.open(endpoint.protocol(), error);
			}
		}

		if (!error && isAny && endpoint.address().is_v6()){
			m_acceptor.set_option(asio::ip::v6_only(false), error);
		}

		if (!error){
#ifdef Q_OS_WIN
			// SO_REUSEADDR of Windows lets two programs listen on one port
			m_acceptor.set_option(asio::detail::socket_option::boolean<SOL_SOCKET, SO_EXCLUSIVEADDRUSE>(true), error);
#else
			m_acceptor.set_option(asio::socket_base::reuse_address(true), error);
#endif
		}

		if (!error){
			m_acceptor.bind(endpoint, error);
		}

		if (!error){
			m_acceptor.listen(asio::socket_base::max_listen_connections, error);
		}

		if (!error){
			m_port = m_acceptor.local_endpoint(error).port();
		}

		if (error){
			errorMessage = QString::fromLocal8Bit(error.message().c_str());
		}

		return !error;
	}

	void Accept()
	{
		m_acceptor.async_accept(asio::make_strand(m_server.context), [self = this->shared_from_this()](error_code error, tcp::socket socket){
			if (!self->m_acceptor.is_open()){
				return;
			}

			if (error){
				// For example no more handles: the next connection is tried a little later, not in a busy loop
				self->m_retryTimer.expires_after(s_acceptRetryTimeout);
				self->m_retryTimer.async_wait([self](error_code timerError){
					if (!timerError && self->m_acceptor.is_open()){
						self->Accept();
					}
				});

				return;
			}

			self->m_server.OnAccepted(std::move(socket));
			self->Accept();
		});
	}

	/** Wait until the port is free. */
	void Close()
	{
		const auto promisePtr = std::make_shared<std::promise<void>>();
		std::future<void> future = promisePtr->get_future();
		asio::post(m_acceptor.get_executor(), [self = this->shared_from_this(), promisePtr](){
			error_code error;
			self->m_retryTimer.cancel();
			self->m_acceptor.close(error);
			promisePtr->set_value();
		});
		future.wait();
	}

	quint16 GetPort() const
	{
		return m_port;
	}

private:
	Impl& m_server;
	tcp::acceptor m_acceptor;
	asio::steady_timer m_retryTimer;
	quint16 m_port = 0;
};


CNetworkServer::Impl::Impl(INetworkHandler& networkHandler, const NetworkSettings& networkSettings)
	:handler(networkHandler),
	settings(networkSettings)
{
	// The threads are kept: the requests to other servers have objects for each thread (imtcom::CRequestSender)
	httpPool.setMaxThreadCount(std::max(1, settings.httpThreads));
	httpPool.setExpiryTimeout(-1);

	workGuard.emplace(asio::make_work_guard(context));
	for (int index = 0; index < std::max(1, settings.networkThreads); ++index){
		threads.emplace_back([this](){ Run(); });
	}
}


void CNetworkServer::Impl::Run()
{
	while (true){
		try{
			context.run();

			return;
		}
		catch (const std::exception& error){
			// One connection must not end the thread of all
			qCritical() << "Error in a thread of the network:" << error.what();
		}
		catch (...){
			qCritical() << "Unknown error in a thread of the network";
		}
	}
}


void CNetworkServer::Impl::OnAccepted(tcp::socket&& socket)
{
	const ConnectionId connectionId = ++lastConnectionId;

	{
		std::lock_guard<std::mutex> lock(connectionsMutex);

		if (isStopping || (int(connections.size()) >= settings.connectionsLimit)){
			// The socket is closed by its destructor
			return;
		}

		connections[connectionId];
	}

	RegistrationPtr registrationPtr = std::make_unique<CRegistration>(*this, connectionId);
	CRegistration& registration = *registrationPtr;

	error_code error;
	socket.set_option(tcp::no_delay(true), error);

	std::shared_ptr<ssl::context> currentTlsContextPtr;
	{
		std::lock_guard<std::mutex> lock(tlsMutex);

		currentTlsContextPtr = tlsContextPtr;
	}

	const QHostAddress remoteAddress = ToHostAddress(socket);
	if (currentTlsContextPtr){
		typedef beast::ssl_stream<beast::tcp_stream> Stream;
		ssl::context& tlsContext = *currentTlsContextPtr;
		auto connectionPtr = std::make_shared<THttpConnection<Stream, Impl>>(
					*this, std::move(registrationPtr), currentTlsContextPtr, remoteAddress, std::move(socket), tlsContext);
		registration.SetConnection(connectionPtr);
		connectionPtr->Run();
	}
	else{
		auto connectionPtr = std::make_shared<THttpConnection<beast::tcp_stream, Impl>>(
					*this, std::move(registrationPtr), nullptr, remoteAddress, std::move(socket));
		registration.SetConnection(connectionPtr);
		connectionPtr->Run();
	}
}


ConnectionPtr CNetworkServer::Impl::FindConnection(ConnectionId connectionId) const
{
	std::lock_guard<std::mutex> lock(connectionsMutex);

	const auto found = connections.find(connectionId);

	return (found != connections.end()) ? found->second.lock() : ConnectionPtr();
}


std::vector<ConnectionPtr> CNetworkServer::Impl::GetConnections() const
{
	std::vector<ConnectionPtr> retVal;

	std::lock_guard<std::mutex> lock(connectionsMutex);

	retVal.reserve(connections.size());
	for (const auto& item : connections){
		if (ConnectionPtr connectionPtr = item.second.lock()){
			retVal.push_back(std::move(connectionPtr));
		}
	}

	return retVal;
}


bool CNetworkServer::Impl::WaitForConnections(std::chrono::seconds timeout)
{
	std::unique_lock<std::mutex> lock(connectionsMutex);

	return connectionsCondition.wait_for(lock, timeout, [this](){ return connections.empty(); });
}


void CNetworkServer::Impl::AddWaitingRequest(const QByteArray& requestId, const WaitingRequest& request)
{
	std::lock_guard<std::mutex> lock(waitingRequestsMutex);

	waitingRequests.insert(requestId, request);
}


bool CNetworkServer::Impl::TakeWaitingRequest(const QByteArray& requestId, WaitingRequest& request)
{
	std::lock_guard<std::mutex> lock(waitingRequestsMutex);

	const auto found = waitingRequests.find(requestId);
	if (found == waitingRequests.end()){
		return false;
	}

	request = std::move(found.value());
	waitingRequests.erase(found);

	return true;
}


// public methods

CNetworkServer::CNetworkServer(INetworkHandler& handler, const NetworkSettings& settings)
	:m_implPtr(std::make_unique<Impl>(handler, settings))
{
}


CNetworkServer::~CNetworkServer()
{
	Stop();
}


bool CNetworkServer::Listen(PortRole role, const QHostAddress& address, quint16 port, QString& errorMessage)
{
	if (m_implPtr->isStopping){
		errorMessage = QStringLiteral("The server is stopped");

		return false;
	}

	auto listenerPtr = std::make_shared<Impl::CListener>(*m_implPtr);
	if (!listenerPtr->Open(address, port, errorMessage)){
		return false;
	}

	StopListening(role);

	std::lock_guard<std::mutex> lock(m_implPtr->listenersMutex);

	m_implPtr->listeners[role] = listenerPtr;
	if (m_implPtr->isAccepting){
		listenerPtr->Accept();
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
	for (const std::shared_ptr<Impl::CListener>& listenerPtr : m_implPtr->listeners){
		if (listenerPtr){
			listenerPtr->Accept();
		}
	}
}


void CNetworkServer::StopListening(PortRole role)
{
	std::shared_ptr<Impl::CListener> listenerPtr;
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
		}

		if (error){
			errorMessage = QString::fromLocal8Bit(error.message().c_str());

			return false;
		}
	}

	std::lock_guard<std::mutex> lock(m_implPtr->tlsMutex);

	m_implPtr->tlsContextPtr = contextPtr;

	return true;
}


void CNetworkServer::Stop()
{
	if (m_implPtr->threads.empty()){
		return;
	}

	{
		// Under the lock no connection is added after the list is read
		std::lock_guard<std::mutex> lock(m_implPtr->connectionsMutex);

		m_implPtr->isStopping = true;
	}

	StopListening(PR_MAIN);
	StopListening(PR_WEBSOCKET);

	for (const ConnectionPtr& connectionPtr : m_implPtr->GetConnections()){
		connectionPtr->Close();
	}

	if (!m_implPtr->WaitForConnections(s_gracefulStopTimeout)){
		for (const ConnectionPtr& connectionPtr : m_implPtr->GetConnections()){
			connectionPtr->Abort();
		}

		if (!m_implPtr->WaitForConnections(s_forcedStopTimeout)){
			qWarning() << "Connections are left at the end of the server:" << GetConnectionCount();
		}
	}

	// The handler is not called after this, the connections that are left are destroyed with the context
	m_implPtr->httpPool.waitForDone();
	m_implPtr->workGuard.reset();
	m_implPtr->context.stop();
	for (std::thread& thread : m_implPtr->threads){
		thread.join();
	}
	m_implPtr->threads.clear();
}


bool CNetworkServer::Send(ConnectionId connectionId, const QByteArray& message) const
{
	const ConnectionPtr connectionPtr = m_implPtr->FindConnection(connectionId);
	if (!connectionPtr){
		return false;
	}

	connectionPtr->Send(message);

	return true;
}


void CNetworkServer::ResumeReading(ConnectionId connectionId) const
{
	const ConnectionPtr connectionPtr = m_implPtr->FindConnection(connectionId);
	if (connectionPtr){
		connectionPtr->ResumeReading();
	}
}


bool CNetworkServer::SendResponse(const QByteArray& requestId, const imthttp::ConstResponsePtr& responsePtr) const
{
	if (!responsePtr.IsValid()){
		return false;
	}

	Impl::WaitingRequest request;
	if (!m_implPtr->TakeWaitingRequest(requestId, request)){
		return false;
	}

	request.connectionPtr->SendResponse(responsePtr, request.options);

	return true;
}


bool CNetworkServer::FailRequest(const QByteArray& requestId) const
{
	Impl::WaitingRequest request;
	if (!m_implPtr->TakeWaitingRequest(requestId, request)){
		return false;
	}

	request.connectionPtr->FailRequest();

	return true;
}


int CNetworkServer::GetConnectionCount() const
{
	std::lock_guard<std::mutex> lock(m_implPtr->connectionsMutex);

	return int(m_implPtr->connections.size());
}


} // namespace imtbeast


