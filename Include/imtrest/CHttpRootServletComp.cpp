// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtrest/CHttpRootServletComp.h>

// STL includes
#include <limits>

// Qt includes
#include <QtCore/QRegularExpression>
#include <QtCore/QtEndian>

// 3rdParty includes
#include "zlib.h"

// ImtCore includes
#include <imthttp/IRequest.h>
#include <imthttp/ITransport.h>
#include <imthttp/IResponse.h>
#include <imthttp/IProtocolEngine.h>
#include <imthttp/CHttpResponse.h>
#include <imthttp/CHttpRequest.h>
#include <imthttp/IStreamingResponse.h>


namespace
{


// The body of a streaming response is not in memory. A partial response is described by Content-Range of the uncompressed
// representation (RFC 9110, section 14.4), so it cannot be compressed either.
bool IsCompressionAllowed(const imthttp::IResponse& response)
{
	if (dynamic_cast<const imthttp::IStreamingResponse*>(&response) != nullptr){
		return false;
	}

	const imthttp::IResponse::Headers headers = response.GetHeaders();
	for (imthttp::IResponse::Headers::ConstIterator headerIter = headers.constBegin(); headerIter != headers.constEnd(); ++headerIter){
		if (headerIter.key().toLower() == "content-range"){
			return false;
		}
	}

	return true;
}


} // namespace


namespace imtrest
{


// public methods

CHttpRootServletComp::CHttpRootServletComp()
	// the web clients of all JQML versions in both encodings fit
	:m_compressedDataCache(64 * 1024 * 1024)
{
}


// reimplemented (IRequestHandler)

bool CHttpRootServletComp::IsCommandSupported(const QByteArray& commandId) const
{
	return FindRequestHandler(commandId) != nullptr;
}


imthttp::ConstResponsePtr CHttpRootServletComp::ProcessRequest(const imthttp::IRequest& request, const QByteArray& /*subCommandId*/) const
{
	QByteArray commandId = request.GetCommandId();
	if (commandId.startsWith('/')){
		commandId = commandId.remove(0, 1);
	}

	if (commandId.endsWith('/')){
		commandId = commandId.remove(commandId.length() - 1, 1);
	}

	const imthttp::IProtocolEngine& engine = request.GetProtocolEngine();

	const imthttp::IRequestServlet* handlerPtr = FindRequestHandler(commandId);
	if (handlerPtr != nullptr){
		imthttp::ConstResponsePtr responsePtr = handlerPtr->ProcessRequest(request, commandId);
		const auto* httpResponseConstPtr = dynamic_cast<const imthttp::CHttpResponse*>(responsePtr.GetPtr());
		auto* httpResponsePtr = dynamic_cast<imthttp::CHttpResponse*>(const_cast<imthttp::CHttpResponse*>(httpResponseConstPtr));

		// An empty body (e.g. 304 Not Modified) must stay empty.
		if (m_autoCompressionAttrPtr->GetValue() == true && httpResponsePtr != nullptr && IsCompressionAllowed(*responsePtr) && !responsePtr->GetData().isEmpty()){
			EncodingType encodingType = ET_NONE;
			const auto* httprequestPtr = dynamic_cast<const imthttp::CHttpRequest*>(&request);
			if (httprequestPtr != nullptr){
				QByteArray encodingHeader = httprequestPtr->GetHeaderValue("accept-encoding");
				if (encodingHeader.contains("deflate")){
					encodingType = ET_DEFLATE;
				}
				else{
					if (encodingHeader.contains("gzip")){
						encodingType = ET_GZIP;
					}
				}
			}
			if (encodingType != ET_NONE){
				httpResponsePtr->SetData(GetCompressedData(commandId, *responsePtr, encodingType));
				imthttp::IResponse::Headers headers = responsePtr->GetHeaders();
				headers.insert("content-encoding", encodingType == ET_DEFLATE ? "deflate" : "gzip");
				httpResponsePtr->SetHeaders(headers);
			}
		}

		return responsePtr;
	}
	else if (commandId.isEmpty()){
		QByteArray body = QByteArrayLiteral(R"(<html><head><title>Error</title></head><body><p>Empty command-ID</p></body></html>)");
		QByteArray reponseTypeId = QByteArrayLiteral("text/html; charset=utf-8");

		imthttp::ConstResponsePtr responsePtr(engine.CreateResponse(request, imthttp::IProtocolEngine::SC_OPERATION_NOT_AVAILABLE, body, reponseTypeId).PopInterfacePtr());

		return responsePtr;
	}
	else{
		QString commandIdSafe = commandId;
		commandIdSafe = commandIdSafe.replace(QRegularExpression("[<>\":;()= .]"),"_");
		QByteArray body = QStringLiteral("<html><head><title>Error</title></head><body><p>The requested command could not be executed. No servlet was found for the given command: '%1'</p></body></html>").arg(commandIdSafe).toUtf8();
		QByteArray reponseTypeId = QByteArrayLiteral("text/html; charset=utf-8");

		imthttp::ConstResponsePtr responsePtr(engine.CreateResponse(request, imthttp::IProtocolEngine::SC_OPERATION_NOT_AVAILABLE, body, reponseTypeId).PopInterfacePtr());

		SendErrorMessage(0, QStringLiteral("No request handler found for: '%1'").arg(commandId));

		return responsePtr;
	}

	return imthttp::ConstResponsePtr();
}


// protected methods

imthttp::IRequestServlet* CHttpRootServletComp::FindRequestHandler(const QByteArray& commandId) const
{
	for (int i = 0; i < m_requestHandlersCompPtr.GetCount(); ++i){
		imthttp::IRequestServlet* handlerPtr = m_requestHandlersCompPtr[i];
		if (handlerPtr != nullptr){
			if (handlerPtr->IsCommandSupported(commandId)){
				return handlerPtr;
			}
		}
	}

	return nullptr;
}


QByteArray CHttpRootServletComp::GetCompressedData(const QByteArray& commandId, const imthttp::IResponse& response, EncodingType encodingType) const
{
	QByteArray eTag;
	const imthttp::IResponse::Headers headers = response.GetHeaders();
	for (imthttp::IResponse::Headers::ConstIterator headerIter = headers.constBegin(); headerIter != headers.constEnd(); ++headerIter){
		if (headerIter.key().toLower() == "etag"){
			eTag = headerIter.value();
			break;
		}
	}

	if (eTag.isEmpty()){
		return Compress(response.GetData(), encodingType);
	}

	const QByteArray cacheKey = commandId + '\n' + eTag + '\n' + QByteArray::number(encodingType);
	{
		QMutexLocker cacheLock(&m_compressedDataCacheMutex);
		const QByteArray* cachedDataPtr = m_compressedDataCache.object(cacheKey);
		if (cachedDataPtr != nullptr){
			return *cachedDataPtr;
		}
	}

	// two requests of a new body may both compress it, the later one replaces the earlier in the cache
	const QByteArray compressedData = Compress(response.GetData(), encodingType);
	{
		QMutexLocker cacheLock(&m_compressedDataCacheMutex);
		m_compressedDataCache.insert(cacheKey, new QByteArray(compressedData), compressedData.size());
	}

	return compressedData;
}


QByteArray CHttpRootServletComp::Compress(const QByteArray& data, EncodingType encodingType)
{
	if (encodingType == ET_DEFLATE){
		QByteArray qData = qCompress(data, 8);
		qData.remove(0, 4);

		return qData;
	}

	QByteArray qData = qCompress(data, 8);
	qData.remove(0, 6);
	qData.chop(4);

	const char gzipHeader[] = {
		0x1f, static_cast<char>(0x8b), 8, 1, 0, 0, 0, 0, 2, static_cast<char>(255)
	};
	uLong crc = 0;
	for (qsizetype offset = 0; offset < data.size();){
		const auto chunkSize = uInt(qMin<quint64>(data.size() - offset, std::numeric_limits<uInt>::max()));
		crc = crc32(crc, reinterpret_cast<const Bytef*>(data.constData() + offset), chunkSize);
		offset += chunkSize;
	}
	char trailer[2 * sizeof(quint32)];
	qToLittleEndian<quint32>(quint32(crc), trailer);
	qToLittleEndian<quint32>(quint32(data.size()), trailer + sizeof(quint32));

	QByteArray outData(gzipHeader, sizeof(gzipHeader));
	outData.reserve(sizeof(gzipHeader) + qData.size() + sizeof(trailer));
	outData.append(qData);
	outData.append(trailer, sizeof(trailer));

	return outData;
}


// reimplemented (icomp::CComponentBase)

void CHttpRootServletComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	{
		QMutexLocker lockHandlerMap(&m_handlersMapMutex);
		m_handlersMap.clear();

		int handlersCount = qMin(m_commandIdsAttrPtr.GetCount(), m_requestHandlersCompPtr.GetCount());

		for (int i = 0; i < handlersCount; ++i){
			QByteArray registeredCommandId = m_commandIdsAttrPtr[i];
			imthttp::IRequestServlet* handlerPtr = m_requestHandlersCompPtr[i];

			if ((handlerPtr != nullptr)){
				m_handlersMap[registeredCommandId] = handlerPtr;
			}
		}
	}
}


} // namespace imtrest

