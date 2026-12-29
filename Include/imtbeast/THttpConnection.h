// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// First: the keywords of Qt are macros
#include <imtbeast/NetworkTypes.h>

// STL includes
#include <algorithm>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <type_traits>

// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QDebug>
#include <QtNetwork/QHostAddress>

// ImtCore includes
#include <imthttp/CConnectionTimeoutBehavior.h>
#include <imthttp/CHttpRequest.h>
#include <imthttp/CHttpResponse.h>
#include <imthttp/CHttpSender.h>
#include <imthttp/IStreamingResponse.h>
#include <imtbeast/CConnectionRegistration.h>
#include <imtbeast/CNetworkContext.h>
#include <imtbeast/IConnection.h>
#include <imtbeast/TWebSocketConnection.h>


namespace imtbeast
{


/**
	An HTTP connection: it answers the requests one after another and becomes a WebSocket connection if the client asks for it.
	\tparam	Stream	The socket, with or without TLS.
*/
template <class Stream>
class THttpConnection:
			public IConnection,
			public std::enable_shared_from_this<THttpConnection<Stream>>
{
public:
	static constexpr bool s_isSecure = !std::is_same<Stream, beast::tcp_stream>::value;

	template <class... StreamArguments>
	THttpConnection(
				CNetworkContext& networkContext,
				ConnectionRegistrationPtr&& registrationPtr,
				std::shared_ptr<ssl::context> tlsContextPtr,
				const QHostAddress& remoteAddress,
				StreamArguments&&... streamArguments)
		:m_networkContext(networkContext),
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
	static constexpr std::uint32_t s_maxHeadSize = 64 * 1024;

	// Beast reads into the free room of a buffer: a small one makes a system call for every 512 bytes
	static constexpr qsizetype s_readSize = 64 * 1024;
	static constexpr qsizetype s_writeSize = 256 * 1024;

	static constexpr std::chrono::seconds s_handshakeTimeout{10};
	static constexpr std::chrono::seconds s_lingeringCloseTimeout{5};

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

		SetTimeout(m_networkContext.GetSettings().keepAliveMs);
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
		if (!m_networkContext.GetSettings().allowedOrigins.isEmpty() && !origin.isEmpty() && !m_networkContext.GetSettings().allowedOrigins.contains(origin)){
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

		CConnectionRegistration& registration = *m_registrationPtr;
		auto connectionPtr = std::make_shared<TWebSocketConnection<Stream>>(
					m_networkContext,
					std::move(m_registrationPtr),
					std::move(m_tlsContextPtr),
					std::move(m_stream),
					m_remoteAddress);
		registration.SetConnection(connectionPtr);

		connectionPtr->Run(m_headParser->release());

		if (m_networkContext.IsStopping()){
			// The server could look for the connections to close before this one has replaced the HTTP one
			connectionPtr->Close();
		}
	}

	void ParseBlocking(const QByteArray& data)
	{
		// The policy of the body can ask a disk or a database, the receiver of the body writes to a file
		GetSocketStream().expires_never();
		m_networkContext.RunBlocking([self = this->shared_from_this(), data](){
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
			m_requestPtr = m_networkContext.GetHandler().CreateHttpRequest();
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

		SetTimeout(m_networkContext.GetSettings().requestInactivityMs);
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

		WaitingRequest waitingRequest;
		waitingRequest.connectionPtr = this->shared_from_this();
		waitingRequest.options.isConnectionClosing = m_isClosing || !m_requestPtr->IsConnectionPersistent();
		waitingRequest.options.isBodyOmitted = m_requestPtr->IsResponseBodyOmitted();
		waitingRequest.options.isChunkedAllowed = m_requestPtr->IsChunkedResponseAllowed();

		m_isClosing = waitingRequest.options.isConnectionClosing;
		m_requestId = m_requestPtr->GetRequestId();
		m_networkContext.AddWaitingRequest(m_requestId, waitingRequest);

		if (m_networkContext.GetSettings().requestProcessingMs > 0){
			m_processingTimer.expires_after(std::chrono::milliseconds(m_networkContext.GetSettings().requestProcessingMs));
			m_processingTimer.async_wait([self = this->shared_from_this(), requestId = m_requestId](error_code error){
				if (!error){
					self->OnProcessingTimeout(requestId);
				}
			});
		}

		m_networkContext.GetHandler().ProcessHttpRequest(std::move(m_requestPtr));
	}

	void OnProcessingTimeout(const QByteArray& requestId)
	{
		WaitingRequest request;
		if (!m_isClosed && m_networkContext.TakeWaitingRequest(requestId, request)){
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
		SetTimeout(m_networkContext.GetSettings().requestInactivityMs);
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
		m_networkContext.RunBlocking([self = this->shared_from_this(), responsePtr, options](){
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
		m_networkContext.RunBlocking([self = this->shared_from_this(), sourcePtr = m_bodySourcePtr, maxSize](){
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
			m_networkContext.RunBlocking([sourcePtr = std::move(m_bodySourcePtr)](){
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

		WaitingRequest request;
		m_networkContext.TakeWaitingRequest(m_requestId, request);

		if (const std::shared_ptr<THttpConnection> self = std::move(m_waitingSelfPtr)){
			m_waitingSelfPtr.reset();
			AbortBodySource();
		}
	}

private:
	CNetworkContext& m_networkContext;
	ConnectionRegistrationPtr m_registrationPtr;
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


} // namespace imtbeast


