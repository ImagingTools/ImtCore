// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtmqtt/CMqttClientInfo.h>


namespace imtmqtt
{


/**
	Check of a client that connects to the broker.
	The broker calls it for every CONNECT packet, in the worker thread of the connection, so an implementation must be
	thread-safe. The call holds up only the connecting client.
*/
class IMqttAuthenticator: virtual public istd::IPolymorphic
{
public:
	/**
		Result of the check. The broker answers the CONNECT packet with the matching return code.
	*/
	enum AuthResult
	{
		/**
			The client may connect.
		*/
		AR_ACCEPTED,

		/**
			The user name or the password is wrong, or missing where needed (CONNACK return code 4).
		*/
		AR_BAD_CREDENTIALS,

		/**
			The client is known, but it may not connect (CONNACK return code 5).
		*/
		AR_NOT_AUTHORIZED,

		/**
			The client id is not allowed (CONNACK return code 2).
		*/
		AR_IDENTIFIER_REJECTED,

		/**
			The check could not be made, for example the database does not answer (CONNACK return code 3).
		*/
		AR_SERVER_UNAVAILABLE
	};

	/**
		Check the client.
		\param clientInfo	Client as the CONNECT packet describes it.
		\param hasPassword	Tells whether the CONNECT packet had a password.
		\param password		Password as binary data, empty if there was none.
	*/
	virtual AuthResult Authenticate(
				const CMqttClientInfo& clientInfo,
				bool hasPassword,
				const QByteArray& password) const = 0;
};


} // namespace imtmqtt

