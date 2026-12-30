// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imthttp/CHttpSender.h>
#include <imtbeast/IHttpConnection.h>


namespace imtbeast
{


/**
	A request that waits for its answer. It keeps the connection alive.
*/
struct WaitingRequest
{
	HttpConnectionPtr connectionPtr;
	imthttp::CHttpSender::ResponseOptions options;
};


} // namespace imtbeast


