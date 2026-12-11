// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtrest/CHttpRedirectComp.h>


// ImtCore includes
#include <imtrest/CHttpRequest.h>
#include <imtrest/CHttpResponse.h>
#include <imtrest/HttpHeaderIds.h>
#include <imtrest/IProtocolEngine.h>


namespace imtrest
{


// reimplemented (IProtocolEngine)

bool CHttpRedirectComp::IsCommandSupported(const QByteArray& commandId) const
{
	return commandId.isEmpty();
}


ConstResponsePtr CHttpRedirectComp::ProcessRequest(const IRequest& request, const QByteArray& /*subCommandId*/) const
{
	QByteArray commandId = request.GetCommandId();
	if (commandId.startsWith('/')){
		commandId = commandId.remove(0, 1);
	}

	if (commandId.endsWith('/')){
		commandId = commandId.remove(commandId.length() - 1, 1);
	}

	if (commandId.isEmpty()){
		const QByteArray target = *m_redirectToCommandIdAttrPtr;

		QByteArray body;
		body = R"(<head> <meta http-equiv="refresh" content="0; URL=)";
		body.append(target);
		body.append(R"(" /></head>)");

		// Temporary and not stored: a cached permanent redirect keeps sending browsers to an old target
		IResponseUniquePtr responsePtr = request.GetProtocolEngine().CreateResponse(
					request,
					IProtocolEngine::SC_MOVED_TEMPORARILY,
					body,
					"text/html; charset=UTF-8");

		CHttpResponse* httpResponsePtr = dynamic_cast<CHttpResponse*>(responsePtr.GetPtr());
		if (httpResponsePtr != nullptr){
			IResponse::Headers headers = httpResponsePtr->GetHeaders();
			// Relative like the page refresh: resolved against the requested root, also behind a path prefix of a proxy
			headers.insert("Location", target);
			headers.insert(HttpHeaderIds::s_cacheControl, "no-store");
			httpResponsePtr->SetHeaders(headers);
		}

		return ConstResponsePtr(responsePtr.PopInterfacePtr());
	}

	ConstResponsePtr retval = ConstResponsePtr(request.GetProtocolEngine()
		.CreateResponse(
			request,
			IProtocolEngine::SC_NOT_FOUND,
			QByteArray(),
			"text/html; charset=UTF-8").PopInterfacePtr());

	return retval;
}


} // namespace imtrest


