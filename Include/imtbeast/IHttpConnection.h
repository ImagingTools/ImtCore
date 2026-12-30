// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// ImtCore includes
#include <imthttp/CHttpSender.h>
#include <imthttp/IResponse.h>
#include <imtbeast/IConnection.h>


namespace imtbeast
{


/**
	An HTTP connection as the server sees it.
*/
class IHttpConnection: public IConnection
{
public:
	virtual void SendResponse(const imthttp::ConstResponsePtr& responsePtr, const imthttp::CHttpSender::ResponseOptions& options) = 0;

	/** Answer that the request has failed and close. */
	virtual void FailRequest() = 0;
};

typedef std::shared_ptr<IHttpConnection> HttpConnectionPtr;


} // namespace imtbeast


