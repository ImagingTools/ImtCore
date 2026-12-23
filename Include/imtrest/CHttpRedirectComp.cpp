// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtrest/CHttpRedirectComp.h>


// ImtCore includes
#include <imthttp/CHttpRequest.h>
#include <imthttp/CHttpResponse.h>
#include <imthttp/IProtocolEngine.h>


namespace imtrest
{


// reimplemented (imthttp::IProtocolEngine)

bool CHttpRedirectComp::IsCommandSupported(const QByteArray& commandId) const
{
	return commandId.isEmpty();
}


imthttp::ConstResponsePtr CHttpRedirectComp::ProcessRequest(const imthttp::IRequest& request, const QByteArray& /*subCommandId*/) const
{
	QByteArray commandId = request.GetCommandId();
	if (commandId.startsWith('/')){
		commandId = commandId.remove(0, 1);
	}

	if (commandId.endsWith('/')){
		commandId = commandId.remove(commandId.length() - 1, 1);
	}

	if (commandId.isEmpty()){
		QByteArray body;
		body = R"(<head> <meta http-equiv="refresh" content="0; URL=)";
		body.append(*m_redirectToCommandIdAttrPtr);
		body.append(R"(" /></head>)");

		imthttp::ConstResponsePtr retval = imthttp::ConstResponsePtr(request.GetProtocolEngine()
			.CreateResponse(
				request,
				imthttp::IProtocolEngine::SC_MOVED_PERMANENTLY,
				body,
				"text/html; charset=UTF-8").PopInterfacePtr());

		return retval;
	}

	imthttp::ConstResponsePtr retval = imthttp::ConstResponsePtr(request.GetProtocolEngine()
		.CreateResponse(
			request,
			imthttp::IProtocolEngine::SC_NOT_FOUND,
			QByteArray(),
			"text/html; charset=UTF-8").PopInterfacePtr());

	return retval;
}


} // namespace imtrest


