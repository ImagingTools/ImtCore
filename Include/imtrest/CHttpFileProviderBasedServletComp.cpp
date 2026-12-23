// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtrest/CHttpFileProviderBasedServletComp.h>


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QHash>
#include <QtCore/QTextStream>
#include <QtCore/QCryptographicHash>

// ImtCore includes
#include <imthttp/IProtocolEngine.h>
#include <imthttp/CHttpResponse.h>


namespace imtrest
{


namespace
{


/**
	Read an integer parameter of the request.
	\return False if the parameter is given, but is not an integer; a missing parameter leaves \a value unchanged.
*/
bool ReadIntegerParam(const imthttp::IRequest::CommandParams& commandParams, const QByteArray& paramId, qint64& value)
{
	const auto iter = commandParams.constFind(paramId);
	if (iter == commandParams.constEnd()){
		return true;
	}

	bool isInteger = false;
	const qint64 number = iter.value().toLongLong(&isInteger);
	if (isInteger){
		value = number;
	}

	return isInteger;
}


} // anonymous namespace


// public methods

QByteArray CHttpFileProviderBasedServletComp::GetMimeType(QByteArray fileSuffix) const
{
	static const QHash<QByteArray, QByteArray> s_mimeTypes = [](){
		const QList<std::pair<QByteArray, QByteArrayList>> mimeTypes = {
			{"text/html",					{"html", "htm", "appcache", "chm", "shtml", "dhtml", "edge", "hhc", "hhk", "hta", "htc", "htx", "mht", "mhtml", "oth", "rhtml", "shtm", "vbhtml"}},
			{"application/json",			{"json"}},
			{"application/pdf",				{"pdf", "lpdf", "pdc", "pdp", "spdf"}},
			{"application/xhtml+xml",		{"xht", "xhtm"}},
			{"application/xml-dtd",			{"dtd"}},
			{"audio/mp4",					{"f4v", "mp4"}},
			{"audio/aac",					{"aac"}},
			{"audio/mpeg",					{"m4a", "m4b", "mp2", "mpa", "mpga"}},
			{"audio/vorbis",				{"oga", "ogg"}},
			{"audio/ogg",					{"oggstr", "flac"}},
			{"audio/x-ms-wma",				{"wma"}},
			{"audio/vnd.wave",				{"bfwav", "bwf", "bwg", "wav", "wave"}},
			{"image/gif",					{"agif", "gfb", "gfw", "gif", "gifv"}},
			{"image/jpeg",					{"j", "j2c", "j2k", "jfif", "jif", "jiff", "jng", "jp2", "jpc", "jpe", "jpeg", "jpf", "jpg", "jpg-large", "jpg2", "jps", "jpx", "jtf", "jxr", "ljp"}},
			{"image/png",					{"apng", "png", "pns"}},
			{"image/svg+xml",				{"svg", "svgz"}},
			{"image/tiff",					{"kdk", "tif", "tiff", "tsr"}},
			{"image/vnd.microsoft.icon",	{"ico", "icon"}},
			{"image/vnd.wap.wbmp",			{"wbmp"}},
			{"image/webp",					{"webp"}},
			{"text/css",					{"css"}},
			{"text/csv",					{"csv"}},
			{"text/javascript",				{"jgz", "js", "jsf", "jss", "rjs"}},
			{"text/plain",					{"txt", "utxt"}},
			{"text/php",					{"php"}},
			{"text/xml",					{"xml"}},
			{"text/markdown",				{"markdown", "md"}},
			{"video/mpeg",					{"ffm", "m21", "m2v", "mp21", "mpeg", "mpg", "mpv"}},
			{"video/ogg",					{"ogm", "ogx"}},
			{"video/quicktime",				{"hdmov", "mov", "qt", "qtm", "rts"}},
			{"video/webm",					{"webm"}},
			{"video/x-ms-wmv",				{"wmv"}},
			{"video/x-flv",					{"f4f", "flv"}},
			{"video/x-msvideo",				{"avi"}},
			{"video/3gpp",					{"3gp", "3gp2", "3p2", "k3g"}},
			{"video/3gpp2",					{"3g2", "3gpp2"}}
		};

		QHash<QByteArray, QByteArray> retVal;
		for (const auto& [mimeType, suffixes] : mimeTypes){
			for (const QByteArray& suffix : suffixes){
				retVal.insert(suffix, mimeType);
			}
		}

		return retVal;
	}();

	if (fileSuffix.startsWith('.')){
		fileSuffix.remove(0, 1);
	}

	return s_mimeTypes.value(fileSuffix, QByteArrayLiteral("application/octet-stream"));
}


// reimplemented (IRequestHandler)


imthttp::ConstResponsePtr CHttpFileProviderBasedServletComp:: OnGet(
			const QByteArray& /*commandId*/,
			const imthttp::IRequest::CommandParams& commandParams,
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

	QByteArray body;

	QByteArray commandIdFileName;
	if (commandParams.contains(m_fileIdCommandParamAttrPtr->GetValue().toUtf8())){
		commandIdFileName = commandParams[m_fileIdCommandParamAttrPtr->GetValue().toUtf8()];
	}
	else{
		QByteArray commandId = request.GetCommandId();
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

	qint64 offset = 0;
	if (!ReadIntegerParam(commandParams, m_offsetIdCommandParamAttrPtr->GetValue().toUtf8(), offset) || offset < 0){
		return generateErrorResponsePtr(QByteArrayLiteral("Invalid start position of the data"), imthttp::IProtocolEngine::SC_BAD_REQUEST);
	}

	// A negative limit means the data up to the end
	qint64 limit = -1;
	if (!ReadIntegerParam(commandParams, m_limitIdCommandParamAttrPtr->GetValue().toUtf8(), limit) || limit == 0){
		return generateErrorResponsePtr(QByteArrayLiteral("Invalid size limit of the data"), imthttp::IProtocolEngine::SC_BAD_REQUEST);
	}

	bool isDataLoaded = false;

	for (int i = 0; i < m_binaryDataProvidersCompPtr.GetCount(); ++i){
		isDataLoaded = (m_binaryDataProvidersCompPtr[i]->GetData(body, commandIdFileName, offset, limit));
		if (isDataLoaded){
			QByteArray fileSuffix;
			int index = commandIdFileName.lastIndexOf('.');
			if (index > 0){
				index = commandIdFileName.length() - index;
				fileSuffix = commandIdFileName.right(index);
			}
			reponseTypeId = this->GetMimeType(fileSuffix);
			break;
		}
	}

	imthttp::ConstResponsePtr responsePtr;

	if (isDataLoaded){
		// Revalidation instead of a full download: the web client is megabytes and only changes with a build.
		const QByteArray etag = '"' + QCryptographicHash::hash(body, QCryptographicHash::Md5).toHex() + '"';
		const bool notModified = (request.GetHeaderValue("if-none-match") == etag);

		if (notModified){
			responsePtr = imthttp::ConstResponsePtr(engine.CreateResponse(request, imthttp::IProtocolEngine::SC_NOT_MODIFIED, QByteArray(), reponseTypeId).PopInterfacePtr());
		}
		else{
			responsePtr = imthttp::ConstResponsePtr(engine.CreateResponse(request, imthttp::IProtocolEngine::SC_OK, body, reponseTypeId).PopInterfacePtr());
		}

		imthttp::CHttpResponse* httpResponsePtr = dynamic_cast<imthttp::CHttpResponse*>(const_cast<imthttp::IResponse*>(responsePtr.GetPtr()));
		if (httpResponsePtr != nullptr){
			imthttp::IResponse::Headers headers = httpResponsePtr->GetHeaders();
			headers.insert("etag", etag);
			headers.insert("cache-control", "no-cache");
			httpResponsePtr->SetHeaders(headers);
		}
	}
	else{
		// The request names the file: its text must not become a part of the page
		responsePtr = generateErrorResponsePtr(QByteArrayLiteral("Unable to open file ") + QString::fromUtf8(commandIdFileName).toHtmlEscaped().toUtf8(), imthttp::IProtocolEngine::SC_NOT_FOUND);
	}

	return responsePtr;
}


} // namespace imtrest


