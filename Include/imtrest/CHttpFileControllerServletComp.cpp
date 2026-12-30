// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtrest/CHttpFileControllerServletComp.h>


// ImtCore includes
#include <imthttp/CHttpRequest.h>
#include <imthttp/CHttpResponse.h>
#include <imthttp/IProtocolEngine.h>


namespace imtrest
{


namespace
{


/**
	\return True if the browser can show data of the type without running a script of it.
*/
bool IsSafeToShow(const QByteArray& mimeType)
{
	if (mimeType == "image/svg+xml"){
		return false;
	}

	return mimeType.startsWith("image/")
				|| mimeType.startsWith("audio/")
				|| mimeType.startsWith("video/")
				|| mimeType == "application/pdf"
				|| mimeType == "text/plain";
}


} // anonymous namespace


// protected methods

// reimplemented (CHttpServletCompBase)

imthttp::ConstResponsePtr CHttpFileControllerServletComp::OnGet(
			const QByteArray& commandId,
			const imthttp::IRequest::CommandParams& commandParams,
			const HeadersMap& headers,
			const imthttp::CHttpRequest& request) const
{
	const imthttp::ConstResponsePtr responsePtr = BaseClass::OnGet(commandId, commandParams, headers, request);

	imthttp::CHttpResponse* httpResponsePtr = dynamic_cast<imthttp::CHttpResponse*>(const_cast<imthttp::IResponse*>(responsePtr.GetPtr()));
	if (httpResponsePtr == nullptr){
		return responsePtr;
	}

	imthttp::IResponse::Headers responseHeaders = httpResponsePtr->GetHeaders();
	responseHeaders.insert("x-content-type-options", "nosniff");

	const int statusCode = httpResponsePtr->GetStatusCode();
	const bool isFile = (statusCode == imthttp::IProtocolEngine::SC_OK) || (statusCode == imthttp::IProtocolEngine::SC_NOT_MODIFIED);
	if (isFile && !IsSafeToShow(httpResponsePtr->GetDataTypeId())){
		responseHeaders.insert("content-disposition", "attachment");
	}
	httpResponsePtr->SetHeaders(responseHeaders);

	return responsePtr;
}


imthttp::ConstResponsePtr CHttpFileControllerServletComp::OnPost(
			const QByteArray& commandId,
			const imthttp::IRequest::CommandParams& /*commandParams*/,
			const HeadersMap& /*headers*/,
			const imthttp::CHttpRequest& request) const
{
	const imthttp::IProtocolEngine& engine = request.GetProtocolEngine();
	QByteArray errorBody = "<html><head><title>Error</title></head><body><p>File resource was not found</p></body></html>";
	QByteArray reponseTypeId = QByteArrayLiteral("text/html; charset=utf-8");

	imthttp::ConstResponsePtr errorResponsePtr(engine.CreateResponse(request, imthttp::IProtocolEngine::SC_RESOURCE_NOT_AVAILABLE, errorBody, reponseTypeId).PopInterfacePtr());

	auto generateErrorResponsePtr = [&request, &engine, reponseTypeId](QByteArray errorBody, int _errorCode = imthttp::IProtocolEngine::SC_INTERNAL_ERROR){
		qCritical() << __FILE__ << __LINE__ << "Error occurred" << errorBody;
		QByteArray generatedErrorBody = "<html><head><title>Error</title></head><body><p>";
		generatedErrorBody.append(errorBody);
		generatedErrorBody.append("</p></body></html>");
		return imthttp::ConstResponsePtr(engine.CreateResponse(request, _errorCode, generatedErrorBody, reponseTypeId).PopInterfacePtr());
	};

	QByteArray commandIdFileName;
	{
		QByteArray commandIdBase = *m_commandIdAttrPtr;

		if (commandIdBase.endsWith('*')){
			commandIdBase.chop(1);
		}
		commandIdFileName = commandId;
		commandIdFileName = commandIdFileName.replace(commandIdBase, "");

		while (commandIdFileName.startsWith('/')){
			commandIdFileName.remove(0,1);
		}
		while (commandIdFileName.endsWith('/')){
			commandIdFileName.chop(1);
		}
	}

	bool loadRes = false;
	bool fileExists = false;
	imthttp::ConstResponsePtr responsePtr;
	QByteArray httpRequestBody = request.GetBody();
	for (int i = 0; i < m_binaryDataControllersCompPtr.GetCount(); ++i){
		loadRes = m_binaryDataControllersCompPtr[i]->SetData(httpRequestBody, commandIdFileName);
		if (loadRes){
			responsePtr = imthttp::ConstResponsePtr(engine.CreateResponse(request, imthttp::IProtocolEngine::SC_OK, commandIdFileName, "text/plain;charset=utf-8").PopInterfacePtr());
			break;
		}
		else {
			fileExists = m_binaryDataControllersCompPtr[i]->EnsureDataExists(commandIdFileName);
		}
	}

	if(fileExists){
		QString errorString = QStringLiteral(R"(<p>File already exists</p><p>%1</p>)");
		errorString = errorString.arg(QString::fromUtf8(commandIdFileName).toHtmlEscaped());
		return generateErrorResponsePtr(errorString.toUtf8(), imthttp::IProtocolEngine::SC_CONFLICT);
	}
	else if(!loadRes){
		responsePtr = generateErrorResponsePtr("Unable to open file", imthttp::IProtocolEngine::SC_INTERNAL_SERVER_ERROR);
	}

	return responsePtr;
}


imthttp::ConstResponsePtr CHttpFileControllerServletComp::OnDelete(
			const QByteArray& /*commandId*/,
			const imthttp::IRequest::CommandParams& /*commandParams*/,
			const HeadersMap& /*headers*/,
			const imthttp::CHttpRequest& request) const
{
	const imthttp::IProtocolEngine& engine = request.GetProtocolEngine();
	QByteArray errorBody = "<html><head><title>Error</title></head><body><p>File resource was not found</p></body></html>";
	QByteArray reponseTypeId = QByteArrayLiteral("text/html; charset=utf-8");

	imthttp::ConstResponsePtr errorResponsePtr(engine.CreateResponse(request, imthttp::IProtocolEngine::SC_RESOURCE_NOT_AVAILABLE, errorBody, reponseTypeId).PopInterfacePtr());

	auto generateErrorResponsePtr = [&request, &engine, reponseTypeId](QByteArray errorBody, int _errorCode = imthttp::IProtocolEngine::SC_INTERNAL_ERROR){
		qCritical() << __FILE__ << __LINE__ << "Error occurred" << errorBody;
		QByteArray generatedErrorBody = "<html><head><title>Error</title></head><body><p>";
		generatedErrorBody.append(errorBody);
		generatedErrorBody.append("</p></body></html>");
		return imthttp::ConstResponsePtr(engine.CreateResponse(request, _errorCode, generatedErrorBody, reponseTypeId).PopInterfacePtr());
	};

	QByteArray commandIdFileName;
	{
		QByteArray requestCommandId = request.GetCommandId();
		QByteArray commandIdBase = *m_commandIdAttrPtr;

		if (commandIdBase.endsWith('*')){
			commandIdBase.chop(1);
		}

		commandIdFileName = requestCommandId;
		commandIdFileName = commandIdFileName.replace(commandIdBase, "");

		while (commandIdFileName.startsWith('/')){
			commandIdFileName.remove(0,1);
		}

		while (commandIdFileName.endsWith('/')){
			commandIdFileName.chop(1);
		}
	}

	bool loadRes = false;

	for (int i = 0; i < m_binaryDataControllersCompPtr.GetCount(); ++i){
		loadRes = m_binaryDataControllersCompPtr[i]->RemoveData(commandIdFileName);
		if (loadRes){
			break;
		}
	}

	imthttp::ConstResponsePtr responsePtr;
	if (loadRes){
		responsePtr = imthttp::ConstResponsePtr(engine.CreateResponse(request, imthttp::IProtocolEngine::SC_OK, "OK", reponseTypeId).PopInterfacePtr());
	}
	else{
		responsePtr = generateErrorResponsePtr("Unable to open file", imthttp::IProtocolEngine::SC_NOT_FOUND);
	}

	return responsePtr;
}


} // namespace imtrest


