// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtrest/CHttpFileUploadServletComp.h>


// ImtCore includes
#include <imthttp/CHttpRangeTools.h>
#include <imthttp/IProtocolEngine.h>


namespace imtrest
{


QByteArray CHttpFileUploadServletComp::s_plainTextReponseTypeId = QByteArrayLiteral("text/plain; charset = utf-8");
QByteArray CHttpFileUploadServletComp::s_octetStreamTypeId = QByteArrayLiteral("application/octet-stream");


// public static methods

bool CHttpFileUploadServletComp::GetChunkRange(const QByteArray& contentRange, qint64 chunkSize, imtrest::IFileUploadHandler::ByteRange& range, qint64& fileSize)
{
	imthttp::CHttpRangeTools::ContentRange parsedRange;
	if (!imthttp::CHttpRangeTools::ParseContentRange(contentRange, parsedRange)){
		return false;
	}

	if (!parsedRange.IsByteRange() || (parsedRange.completeLength <= 0) || (parsedRange.GetLength() != chunkSize)){
		return false;
	}

	range = imtrest::IFileUploadHandler::ByteRange(parsedRange.first, parsedRange.last);
	fileSize = parsedRange.completeLength;

	return true;
}


// protected methods

// reimplemented (CHttpServletCompBase)

imthttp::ConstResponsePtr CHttpFileUploadServletComp::OnPut(
			const QByteArray& /*commandId*/,
			const imthttp::IRequest::CommandParams& /*commandParams*/,
			const HeadersMap& headers,
			const imthttp::CHttpRequest& request) const
{
	Q_ASSERT(m_fileUploadHandlerPtr.IsValid());

	imthttp::ConstResponsePtr retVal;

	if (!m_fileUploadHandlerPtr.IsValid()){
		retVal = CreateResponse(
					request,
					imthttp::IProtocolEngine::SC_INTERNAL_SERVER_ERROR,
					{},
					"File upload handler unavailable",
					s_plainTextReponseTypeId);

		return retVal;
	}

	QByteArray contentType;
	QByteArray contentRange;
	int length = 0;
	QString fileName;
	QByteArray sessionId;
	QByteArray fileId;
	QByteArray fileData = request.GetBody();

	for (const QByteArray& header : headers.keys()){
		QByteArray value = contentType = headers[header];

		if (header.compare(QByteArrayLiteral("content-range"), Qt::CaseInsensitive) == 0){
			contentRange = value;
		}
		else if (header.compare(QByteArrayLiteral("content-length"), Qt::CaseInsensitive) == 0){
			length = value.toInt();
		}
		else if (header.compare(QByteArrayLiteral("x-session-id"), Qt::CaseInsensitive) == 0){
			sessionId = value;
		}
		else if (header.compare(QByteArrayLiteral("x-file-id"), Qt::CaseInsensitive) == 0){
			fileId = value;
		}
		else if (header.compare(QByteArrayLiteral("x-file-name"), Qt::CaseInsensitive) == 0){
			fileName = QString::fromUtf8(value);
		}
	}

	imthttp::CHttpResponse::Headers responseHeaders = GetRequestHeaders(request);

	imtrest::IFileUploadHandler::ByteRange range;
	qint64 fileSize = -1;
	const bool isRangeValid = GetChunkRange(contentRange, fileData.size(), range, fileSize);

	if (		length == 0 ||
				!isRangeValid ||
				sessionId.isEmpty() ||
				fileId.isEmpty() ||
				fileName.isEmpty() ||
				fileData.size() != length){
		retVal = CreateResponse(request, imthttp::IProtocolEngine::SC_BAD_REQUEST, responseHeaders, "Invalid request params", s_plainTextReponseTypeId);

		return retVal;
	}

	imtrest::IFileUploadHandler::FilelUploadStatus status = m_fileUploadHandlerPtr->ReceiveFileChunk(fileId, range, fileData);
	if (status >= imtrest::IFileUploadHandler::FUS_INVALID_FILE_ID){
		QByteArray message;

		switch (status){
		case imtrest::IFileUploadHandler::FUS_INVALID_FILE_ID:
			message = "Invalid file ID";
			break;
		case imtrest::IFileUploadHandler::FUS_FAILED_TO_OPEN:
			message = "Failed to open file";
			break;
		case imtrest::IFileUploadHandler::FUS_FAILED_TO_SEEK:
			message = "Failed to seek";
			break;
		case imtrest::IFileUploadHandler::FUS_FAILED_TO_WRITE:
			message = "Failed to write file";
			break;
		case imtrest::IFileUploadHandler::FUS_CHUNK_OUT_OF_RANGE:
			message = "Invalid file chunk range";
			break;
		}

		retVal = CreateResponse(
			request,
			imthttp::IProtocolEngine::SC_INTERNAL_SERVER_ERROR,
			responseHeaders,
			message,
			s_plainTextReponseTypeId);

		return retVal;
	}

	imthttp::IProtocolEngine::StatusCode statusCode = status > imtrest::IFileUploadHandler::FUS_OK_COMPLETE ? imthttp::IProtocolEngine::SC_CREATED : imthttp::IProtocolEngine::SC_PARTIAL_CONTENT;
	retVal = CreateResponse(
				request,
				statusCode,
				{},
				"OK",
				s_plainTextReponseTypeId);

	return retVal;
}


// private methods

imthttp::CHttpResponse::Headers CHttpFileUploadServletComp::GetRequestHeaders(const imthttp::CHttpRequest& request) const
{
	imthttp::CHttpResponse::Headers headers;

	for (const QByteArray& headerId : request.GetHeaders()){
		headers[headerId] = request.GetHeaderValue(headerId);
	}

	return headers;
}


imthttp::ConstResponsePtr CHttpFileUploadServletComp::CreateResponse(
			const imthttp::IRequest& request,
			int statusCode,
			const imthttp::CHttpResponse::Headers& headers,
			const QByteArray& data,
			const QByteArray& dataTypeId) const
{
	const imthttp::IProtocolEngine& engine = request.GetProtocolEngine();

	imthttp::ConstResponsePtr responsePtr(engine.CreateResponse(
		request,
		statusCode,
		data,
		dataTypeId).PopInterfacePtr());

	imthttp::CHttpResponse* httpResponsePtr = const_cast<imthttp::CHttpResponse*>(dynamic_cast<const imthttp::CHttpResponse*>(responsePtr.GetPtr()));
	Q_ASSERT(httpResponsePtr != nullptr);

	imthttp::CHttpResponse::Headers responseHeaders = httpResponsePtr->GetHeaders();
	for (const QByteArray& headerId : headers.keys()){
		if (!responseHeaders.contains(headerId)){
			if (headerId.compare("content-length", Qt::CaseInsensitive)){
				responseHeaders[headerId] = QString::number(data.size()).toUtf8();
			}
			else{
				responseHeaders[headerId] = headers[headerId];
			}
		}
	}

	return responsePtr;
}


} // namespace imtrest


