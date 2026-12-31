// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtrest/CRateLimitedServletComp.h>


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>

// ImtCore includes
#include <imthttp/CHttpRequest.h>
#include <imthttp/CHttpResponse.h>
#include <imthttp/CWebSocketRequest.h>
#include <imthttp/IProtocolEngine.h>


namespace imtrest
{


namespace
{


/// Nesting of the JSON values and of JSON in their texts that is decoded for the check of the operations
const int s_maxJsonDepth = 32;


bool IsWordCharacter(char character)
{
	return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') || (character >= '0' && character <= '9') || character == '_';
}


bool ContainsWord(const QByteArray& text, const QByteArray& word)
{
	qsizetype index = text.indexOf(word);
	while (index >= 0){
		const qsizetype end = index + word.size();
		const bool isWordStart = index == 0 || !IsWordCharacter(text.at(index - 1));
		const bool isWordEnd = end >= text.size() || !IsWordCharacter(text.at(end));
		if (isWordStart && isWordEnd){
			return true;
		}

		index = text.indexOf(word, end);
	}

	return false;
}


bool CollectJsonTexts(const QByteArray& json, QByteArrayList& texts, int depth);


/**
	Decoded string values of a JSON value, and those of the JSON in a string (the query of a WebSocket message is
	the JSON of the HTTP request in a string). Keys and the headers and extensions of a message are no operation.
*/
void CollectJsonTexts(const QJsonValue& value, QByteArrayList& texts, int depth)
{
	if (depth > s_maxJsonDepth){
		return;
	}

	if (value.isString()){
		const QByteArray text = value.toString().toUtf8();
		if (!CollectJsonTexts(text, texts, depth + 1)){
			texts.append(text);
		}

		return;
	}

	if (value.isArray()){
		const QJsonArray array = value.toArray();
		for (const QJsonValue& element : array){
			CollectJsonTexts(element, texts, depth + 1);
		}

		return;
	}

	if (value.isObject()){
		const QJsonObject object = value.toObject();
		for (QJsonObject::const_iterator iter = object.constBegin(); iter != object.constEnd(); ++iter){
			const QString key = iter.key().toLower();
			if (key == QStringLiteral("headers") || key == QStringLiteral("extensions")){
				continue;
			}

			CollectJsonTexts(iter.value(), texts, depth + 1);
		}
	}
}


bool CollectJsonTexts(const QByteArray& json, QByteArrayList& texts, int depth)
{
	const QByteArray trimmed = json.trimmed();
	if (!trimmed.startsWith('{') && !trimmed.startsWith('[')){
		return false;
	}

	QJsonParseError parseError;
	const QJsonDocument document = QJsonDocument::fromJson(trimmed, &parseError);
	if (parseError.error != QJsonParseError::NoError){
		return false;
	}

	if (document.isObject()){
		CollectJsonTexts(QJsonValue(document.object()), texts, depth);
	}
	else if (document.isArray()){
		CollectJsonTexts(QJsonValue(document.array()), texts, depth);
	}

	return true;
}


/// IPv4 mapped into IPv6 counts as the IPv4 address
QHostAddress ToIpv4IfMapped(const QHostAddress& address)
{
	bool isIpv4 = false;
	const quint32 ipv4Address = address.toIPv4Address(&isIpv4);

	return isIpv4 ? QHostAddress(ipv4Address) : address;
}


bool ContainsAddress(const QList<QHostAddress>& addresses, const QHostAddress& address)
{
	for (const QHostAddress& listedAddress : addresses){
		if (listedAddress.isEqual(address, QHostAddress::TolerantConversion)){
			return true;
		}
	}

	return false;
}


} // anonymous namespace


// reimplemented (imthttp::IRequestServlet)

bool CRateLimitedServletComp::IsCommandSupported(const QByteArray& commandId) const
{
	return m_servletPtr.IsValid() && m_servletPtr->IsCommandSupported(commandId);
}


imthttp::ConstResponsePtr CRateLimitedServletComp::ProcessRequest(const imthttp::IRequest& request, const QByteArray& subCommandId) const
{
	if (!m_servletPtr.IsValid()){
		return imthttp::ConstResponsePtr();
	}

	QHostAddress remoteAddress;
	QByteArray forwardedFor;
	bool isPageRequested = false;
	const imthttp::CHttpRequest* httpRequestPtr = dynamic_cast<const imthttp::CHttpRequest*>(&request);
	if (httpRequestPtr != nullptr){
		remoteAddress = httpRequestPtr->GetRemoteAddress();
		forwardedFor = httpRequestPtr->GetHeaderValue("x-forwarded-for");
		isPageRequested = IsPageRequested(httpRequestPtr->GetHeaderValue("accept"));
	}
	else{
		const imthttp::CWebSocketRequest* webSocketRequestPtr = dynamic_cast<const imthttp::CWebSocketRequest*>(&request);
		if (webSocketRequestPtr != nullptr){
			remoteAddress = webSocketRequestPtr->GetRemoteAddress();
		}
	}

	// Without an address (an internal request) there is nothing to count
	if (remoteAddress.isNull()){
		return m_servletPtr->ProcessRequest(request, subCommandId);
	}

	// Exempt clients limit their own clients
	const QList<QHostAddress> exemptClients = GetAddresses(m_exemptClientsParamCompPtr.GetPtr(), m_exemptClients, m_exemptClientsText, m_exemptClientsOfText);
	if (ContainsAddress(exemptClients, remoteAddress)){
		return m_servletPtr->ProcessRequest(request, subCommandId);
	}

	const QList<QHostAddress> trustedProxies = GetAddresses(m_trustedProxiesParamCompPtr.GetPtr(), m_trustedProxies, m_trustedProxiesText, m_trustedProxiesOfText);
	const QByteArray clientKey = GetClientKey(remoteAddress, forwardedFor, trustedProxies);

	qint64 retryAfterSecs = 0;
	bool isAccepted = m_rateLimiterCompPtr->AcceptRequest(clientKey, IRequestRateLimiter::B_GENERAL, retryAfterSecs);
	if (isAccepted && IsSensitive(request.GetBody(), m_sensitiveOperations)){
		isAccepted = m_rateLimiterCompPtr->AcceptRequest(clientKey, IRequestRateLimiter::B_SENSITIVE, retryAfterSecs);
	}

	if (isAccepted){
		return m_servletPtr->ProcessRequest(request, subCommandId);
	}

	imthttp::ConstResponsePtr retVal;
	imthttp::IResponseUniquePtr responsePtr = request.GetProtocolEngine().CreateResponse(
				request,
				imthttp::IProtocolEngine::SC_TOO_MANY_REQUESTS,
				isPageRequested ? CreateTooManyRequestsPage(retryAfterSecs) : CreateTooManyRequestsBody(retryAfterSecs),
				isPageRequested ? QByteArrayLiteral("text/html; charset=utf-8") : QByteArrayLiteral("application/json; charset=utf-8"));

	imthttp::CHttpResponse* httpResponsePtr = dynamic_cast<imthttp::CHttpResponse*>(responsePtr.GetPtr());
	if (httpResponsePtr != nullptr){
		imthttp::IResponse::Headers headers = httpResponsePtr->GetHeaders();
		headers.insert(QByteArrayLiteral("Retry-After"), QByteArray::number(retryAfterSecs));
		if (isPageRequested){
			headers.insert(QByteArrayLiteral("cache-control"), QByteArrayLiteral("no-store"));
			headers.insert(QByteArrayLiteral("content-security-policy"), QByteArrayLiteral("default-src 'none'; style-src 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'"));
		}

		httpResponsePtr->SetHeaders(headers);
	}

	retVal.SetPtr(responsePtr.PopInterfacePtr());

	return retVal;
}


QByteArray CRateLimitedServletComp::GetClientKey(const QHostAddress& remoteAddress, const QByteArray& forwardedFor, const QList<QHostAddress>& trustedProxies)
{
	QHostAddress clientAddress = ToIpv4IfMapped(remoteAddress);

	// Each proxy appends the address it saw: read from the right while the sender is a trusted proxy;
	// the entries left of the first untrusted one are claims of the client
	if (ContainsAddress(trustedProxies, clientAddress) && !forwardedFor.isEmpty()){
		const QByteArrayList entries = forwardedFor.split(',');
		for (qsizetype index = entries.size() - 1; index >= 0; --index){
			const QHostAddress forwardedAddress(QString::fromLatin1(entries[index].trimmed()));
			if (forwardedAddress.isNull()){
				break;
			}

			clientAddress = ToIpv4IfMapped(forwardedAddress);
			if (!ContainsAddress(trustedProxies, clientAddress)){
				break;
			}
		}
	}

	if (clientAddress.protocol() != QAbstractSocket::IPv6Protocol){
		return clientAddress.toString().toLatin1();
	}

	// A host gets a whole /64 network: per address the limit would be bypassed by changing the address
	Q_IPV6ADDR address = clientAddress.toIPv6Address();
	for (int index = 8; index < 16; ++index){
		address[index] = 0;
	}

	return QHostAddress(address).toString().toLatin1() + QByteArrayLiteral("/64");
}


bool CRateLimitedServletComp::IsSensitive(const QByteArray& body, const QByteArrayList& operations)
{
	// The operation is checked in the decoded JSON, so an escape (\u0041uthorization) does not hide it,
	// and a name in a header (the Authorization of a subscription) does not make a request sensitive
	QByteArrayList texts;
	if (!CollectJsonTexts(body, texts, 0)){
		texts.append(body);
	}

	for (const QByteArray& operation : operations){
		if (operation.isEmpty()){
			continue;
		}

		for (const QByteArray& text : std::as_const(texts)){
			if (ContainsWord(text, operation)){
				return true;
			}
		}
	}

	return false;
}


QByteArray CRateLimitedServletComp::CreateTooManyRequestsBody(qint64 retryAfterSecs)
{
	QJsonObject extensions;
	extensions.insert(QStringLiteral("type"), QStringLiteral("Error"));
	extensions.insert(QStringLiteral("code"), QStringLiteral("TOO_MANY_REQUESTS"));
	extensions.insert(QStringLiteral("status"), 429);
	extensions.insert(QStringLiteral("retryAfter"), retryAfterSecs);

	QJsonObject error;
	error.insert(QStringLiteral("message"), QStringLiteral("Too many requests"));
	error.insert(QStringLiteral("extensions"), extensions);

	QJsonObject retVal;
	retVal.insert(QStringLiteral("errors"), QJsonArray{error});

	return QJsonDocument(retVal).toJson(QJsonDocument::Compact);
}


bool CRateLimitedServletComp::IsPageRequested(const QByteArray& accept)
{
	const QByteArrayList mediaTypes = accept.split(',');
	for (const QByteArray& mediaType : mediaTypes){
		if (mediaType.split(';').first().trimmed().toLower() == "text/html"){
			return true;
		}
	}

	return false;
}


QByteArray CRateLimitedServletComp::CreateTooManyRequestsPage(qint64 retryAfterSecs)
{
	return QStringLiteral(
				"<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
				"<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
				"<title>Too many requests</title>"
				"<style>body{font-family:'Segoe UI',sans-serif;margin:0;display:flex;align-items:center;justify-content:center;min-height:100vh;background:#f5f5f5;color:#202020}"
				"main{max-width:420px;padding:32px;background:#fff;border:1px solid #ddd;border-radius:8px;text-align:center}"
				"h1{font-size:20px;margin:0 0 12px}p{margin:0;line-height:1.5}</style>"
				"</head><body><main><h1>Too many requests</h1><p>Wait %1 seconds, then go back and try again.</p></main></body></html>")
				.arg(retryAfterSecs)
				.toUtf8();
}


QList<QHostAddress> CRateLimitedServletComp::ParseAddresses(const QString& text, QStringList* invalidEntriesPtr)
{
	static const QRegularExpression s_separators(QStringLiteral("[\\s,;]+"));

	QList<QHostAddress> retVal;

	const QStringList entries = text.split(s_separators, Qt::SkipEmptyParts);
	for (const QString& entry : entries){
		const QHostAddress address(entry);
		if (!address.isNull()){
			retVal.append(address);
		}
		else if (invalidEntriesPtr != nullptr){
			invalidEntriesPtr->append(entry);
		}
	}

	return retVal;
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CRateLimitedServletComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	m_servletPtr = m_servletFactoryPtr.CreateInstance();

	for (int index = 0; index < m_sensitiveOperationsAttrPtr.GetCount(); ++index){
		m_sensitiveOperations.append(m_sensitiveOperationsAttrPtr[index]);
	}

	for (int index = 0; index < m_trustedProxiesAttrPtr.GetCount(); ++index){
		const QHostAddress address(m_trustedProxiesAttrPtr[index]);
		if (!address.isNull()){
			m_trustedProxies.append(address);
		}
	}

	for (int index = 0; index < m_exemptClientsAttrPtr.GetCount(); ++index){
		const QHostAddress address(m_exemptClientsAttrPtr[index]);
		if (!address.isNull()){
			m_exemptClients.append(address);
		}
	}
}


// private methods

QList<QHostAddress> CRateLimitedServletComp::GetAddresses(
			const iprm::ITextParam* paramPtr,
			const QList<QHostAddress>& attributeAddresses,
			QString& cachedText,
			QList<QHostAddress>& cachedAddresses) const
{
	if (paramPtr == nullptr){
		return attributeAddresses;
	}

	const QString text = paramPtr->GetText();

	QMutexLocker locker(&m_settingsMutex);

	if (text != cachedText){
		cachedText = text;
		cachedAddresses = ParseAddresses(text);
	}

	return cachedAddresses;
}


} // namespace imtrest


