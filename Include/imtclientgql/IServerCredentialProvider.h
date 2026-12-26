// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IChangeable.h>

// Qt includes
#include <QtCore/QByteArray>


namespace imtclientgql
{


/**
	The token identifying this server at another server.
	Only requests the server itself creates may use it, never a request made for a client:
	an anonymous browser would get the rights of the server through such a request.
	The token may come, change or go while the server runs: a change is announced to the observers of the model.
*/
class IServerCredentialProvider: virtual public istd::IChangeable
{
public:
	/**
		What the other server says about this one.
	*/
	enum AuthorizationStatus
	{
		/**
			The other server has not answered yet.
		*/
		AS_UNKNOWN,

		/**
			This server may work with the other one, with its token or because no token is needed there.
		*/
		AS_AUTHORIZED,

		/**
			This server waits for its authorization, or was rejected or removed.
		*/
		AS_NOT_AUTHORIZED
	};

	/**
		\return The token, empty when this server has none.
	*/
	virtual QByteArray GetServerToken() const = 0;

	/**
		\return The last answer of the other server; a server that does not answer now changes nothing.
	*/
	virtual AuthorizationStatus GetAuthorizationStatus() const = 0;

	/**
		Must be called when the other server refuses this one: the authorization is checked now and not at the next regular check.
		Can be called from any thread and as often as refusals come.
	*/
	virtual void CheckAuthorization() = 0;
};


} // namespace imtclientgql
