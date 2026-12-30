// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QUrl>
#include <QtNetwork/QHostAddress>

// ImtCore includes
#include <imthttp/IRequest.h>
#include <imthttp/IRequestServlet.h>
#include <imthttp/http_parser.h>
#include <imthttp/CHttpRequest.h>


namespace imthttp
{


class CTcpRequest: public CHttpRequest
{
	Q_OBJECT
public:
    CTcpRequest(const IRequestServlet& requestHandler, const IProtocolEngine& engine);

	// reimplemented (IRequest)
	virtual RequestState GetState() const override;
    virtual MethodType GetMethodType() const override;
	virtual bool IsConnectionPersistent() const override;
	virtual bool IsResponseBodyOmitted() const override;
	virtual bool IsChunkedResponseAllowed() const override;
public:
	virtual bool ParseDeviceData(QIODevice& device) override;
};


} // namespace imthttp


