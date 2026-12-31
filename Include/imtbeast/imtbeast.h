// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QtGlobal>


/**
	Network server on Boost.Asio and Boost.Beast: HTTP and WebSocket on one port.

	It is an optional counterpart of the servers of imthttp (CTcpServerComp and CWebSocketServerComp) and works with the same servlets.
	A server uses it only if its composition contains the component of the package ImtBeastPck.

	The rules of the library:
	- A connection belongs to one strand of the network. Nobody outside gets a pointer to it, only its ID.
	- A thread of the network never waits: not for a servlet, a disk, a database or another server.
	- The types of Boost stay in the library. Its headers with them (NetworkTypes.h and those that include it) are for its .cpp files only.
	- Only CBeastServerComp is a component. The other classes know interfaces and never a component.
*/
namespace imtbeast
{


/**
	Number of a connection. It is never used again, so a late message for a closed connection reaches nobody else.
*/
typedef quint64 ConnectionId;


} // namespace imtbeast


