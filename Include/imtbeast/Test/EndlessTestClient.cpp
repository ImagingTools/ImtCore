// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
// First: the keywords of Qt are macros
#include <imtbeast/NetworkTypes.h>

// STL includes
#include <chrono>

#include "EndlessTestClient.h"


using namespace imtbeast;


int EndlessTestClient::SendUntilClosed(int port, const QByteArray& requestData, int limitMs)
{
	asio::io_context ioContext;
	tcp::socket socket(ioContext);
	error_code error;
	socket.connect(tcp::endpoint(asio::ip::address_v4::loopback(), quint16(port)), error);

	const auto startTime = std::chrono::steady_clock::now();
	asio::write(socket, asio::buffer(requestData.constData(), std::size_t(requestData.size())), error);

	const QByteArray block(16 * 1024, 'x');
	int elapsedMs = 0;
	while (!error && (elapsedMs < limitMs)){
		asio::write(socket, asio::buffer(block.constData(), std::size_t(block.size())), error);
		elapsedMs = int(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startTime).count());
	}

	return error ? elapsedMs : -1;
}


