// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imthttp/IRequest.h>
#include <imthttp/IResponse.h>


namespace imthttp
{


/**
	Common interface for dispatching responses and requests to clients.
*/
class IResponseDispatcher: virtual public istd::IPolymorphic
{
public:
	/**
		Send a response to the client identified by the given request ID.
		Different clients can use the same ID, so it does not always name the right one: use \c SendResponseToRequest if the request is known.
	*/
	virtual bool SendResponse(const QByteArray& requestId, ConstResponsePtr& response) const = 0;

	/**
		Send a response to the client that has sent the request.
		By default the client is found by the request ID.
	*/
	virtual bool SendResponseToRequest(const IRequest& request, ConstResponsePtr& response) const
	{
		return SendResponse(request.GetRequestId(), response);
	}

	/**
		Send a request to the client identified by the given client-ID.
	*/
	virtual bool SendRequest(const QByteArray& clientId, ConstRequestPtr& request) const = 0;
};


} // namespace imthttp


