// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// ImtCore includes
#include <imthttp/CHttpSender.h>
#include <imthttp/IResponse.h>


namespace imtbeast
{


/**
	A connection as the server sees it. The calls come from any thread, the connection moves them to its strand.
*/
class IConnection
{
public:
	virtual ~IConnection() = default;

	virtual void Send(const QByteArray& /*message*/)
	{
	}

	virtual void ResumeReading()
	{
	}

	virtual void SendResponse(const imthttp::ConstResponsePtr& /*responsePtr*/, const imthttp::CHttpSender::ResponseOptions& /*options*/)
	{
	}

	/** Answer that the request has failed and close. */
	virtual void FailRequest()
	{
	}

	/** End what is being done and close. */
	virtual void Close() = 0;

	/** Close at once. */
	virtual void Abort() = 0;
};

typedef std::shared_ptr<IConnection> ConnectionPtr;


} // namespace imtbeast


