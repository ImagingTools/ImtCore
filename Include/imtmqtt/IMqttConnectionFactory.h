// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IPolymorphic.h>


class QTcpSocket;


namespace imtmqtt
{


/**
	Creator of the MQTT connection of an accepted socket. The transport (CMqttListener) uses it, the broker implements it.
	So the transport does not depend on the broker and is tested with a simple factory.
*/
class IMqttConnectionFactory: virtual public istd::IPolymorphic
{
public:
	/**
		Create the connection of a socket.
		The method is called in the worker thread that owns the socket, after the TLS handshake if TLS is used.
		The created connection takes the ownership of the socket and lives in the same thread.
		\param socketPtr	Connected socket, a QSslSocket for TLS. Never null.
	*/
	virtual void CreateConnection(QTcpSocket* socketPtr) = 0;
};


} // namespace imtmqtt

