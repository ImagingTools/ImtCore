// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial

// Boost includes, before Qt: its keywords are macros
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/websocket.hpp>

#include "CompressingTestClient.h"


namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = boost::beast::http;
namespace websocket = boost::beast::websocket;

using boost::system::error_code;


struct CompressingTestClient::Impl
{
	/** Start the operation and wait for its end. */
	template <class Operation>
	bool Wait(Operation operation)
	{
		beast::get_lowest_layer(stream).expires_after(std::chrono::seconds(10));

		error_code result = asio::error::would_block;
		operation([&result](error_code error, std::size_t /*size*/ = 0){ result = error; });
		context.restart();
		context.run();

		return !result;
	}

	asio::io_context context;
	websocket::stream<beast::tcp_stream> stream{context};
	websocket::response_type response;
	bool isConnected = false;
};


// public methods

CompressingTestClient::CompressingTestClient(int port, bool isWindowLimitOffered)
	:m_implPtr(std::make_unique<Impl>())
{
	Impl& impl = *m_implPtr;

	websocket::permessage_deflate options;
	options.client_enable = true;
	impl.stream.set_option(options);
	impl.stream.set_option(websocket::stream_base::decorator([isWindowLimitOffered](websocket::request_type& request){
		request.set(http::field::sec_websocket_extensions, isWindowLimitOffered ? "permessage-deflate; client_max_window_bits" : "permessage-deflate");
	}));

	const asio::ip::tcp::endpoint endpoint(asio::ip::address_v4::loopback(), static_cast<unsigned short>(port));
	impl.isConnected = impl.Wait([&](auto handler){ beast::get_lowest_layer(impl.stream).async_connect(endpoint, handler); })
				&& impl.Wait([&](auto handler){ impl.stream.async_handshake(impl.response, "127.0.0.1", "/Test/wssub", handler); });
	impl.stream.text(true);
}


CompressingTestClient::~CompressingTestClient()
{
}


bool CompressingTestClient::IsConnected() const
{
	return m_implPtr->isConnected;
}


QByteArray CompressingTestClient::GetExtension() const
{
	const beast::string_view extension = m_implPtr->response[http::field::sec_websocket_extensions];

	return QByteArray(extension.data(), qsizetype(extension.size()));
}


bool CompressingTestClient::Send(const QByteArray& message)
{
	Impl& impl = *m_implPtr;

	return impl.Wait([&](auto handler){ impl.stream.async_write(asio::buffer(message.constData(), std::size_t(message.size())), handler); });
}


QByteArray CompressingTestClient::Receive()
{
	Impl& impl = *m_implPtr;

	while (true){
		beast::flat_buffer buffer;
		if (!impl.Wait([&](auto handler){ impl.stream.async_read(buffer, handler); })){
			return {};
		}

		const QByteArray message(static_cast<const char*>(buffer.cdata().data()), qsizetype(buffer.size()));
		if (!message.contains("\"ka\"")){
			return message;
		}
	}
}


int CompressingTestClient::GetCloseCode() const
{
	return m_implPtr->stream.reason().code;
}


