// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QList>

// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtmqtt/CMqttClientInfo.h>


namespace imtmqtt
{


/**
	State of the broker for monitoring. The methods can be called from any thread.
*/
class IMqttBrokerStatus: virtual public istd::IPolymorphic
{
public:
	/**
		Get the number of the open network connections, also those that have not sent CONNECT yet.
	*/
	virtual int GetConnectionCount() const = 0;

	/**
		Get the clients that are connected now. The order is not specified.
	*/
	virtual QList<CMqttClientInfo> GetConnectedClients() const = 0;

	virtual bool IsClientConnected(const QByteArray& clientId) const = 0;

	/**
		Get the number of the sessions, also the stored sessions of the disconnected clients.
	*/
	virtual int GetSessionCount() const = 0;
};


} // namespace imtmqtt

