// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtrest/CRateLimitedServletComp.h>


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ImtCore includes
#include <imtrest/CHttpRequest.h>
#include <imtrest/CHttpResponse.h>
#include <imtrest/CWebSocketRequest.h>
#include <imtrest/IProtocolEngine.h>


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


void CollectJsonTexts(const QByteArray& json, QByteArrayList& texts, int depth);


/**
	Decoded texts of a JSON value: the keys and strings, and the texts of the JSON in a string
	(the query of a WebSocket message is the JSON of the HTTP request in a string).
*/
void CollectJsonTexts(const QJsonValue& value, QByteArrayList& texts, int depth)
{
	if (depth > s_maxJsonDepth){
		return;
	}

	if (value.isString()){
		const QByteArray text = value.toString().toUtf8();
		texts.append(text);
		CollectJsonTexts(text, texts, depth + 1);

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
			texts.append(iter.key().toUtf8());
			CollectJsonTexts(iter.value(), texts, depth + 1);
		}
	}
}


void CollectJsonTexts(const QByteArray& json, QByteArrayList& texts, int depth)
{
	const QByteArray trimmed = json.trimmed();
	if (!trimmed.startsWith('{') && !trimmed.startsWith('[')){
		return;
	}

	QJsonParseError parseError;
	const QJsonDocument document = QJsonDocument::fromJson(trimmed, &parseError);
	if (parseError.error != QJsonParseError::NoError){
		return;
	}

	if (document.isObject()){
		CollectJsonTexts(QJsonValue(document.object()), texts, depth);
	}
	else if (document.isArray()){
		CollectJsonTexts(QJsonValue(document.array()), texts, depth);
	}
}


} // anonymous namespace


// reimplemented (IRequestServlet)

bool CRateLimitedServletComp::IsCommandSupported(const QByteArray& commandId) const
{
	return m_servletPtr.IsValid() && m_servletPtr->IsCommandSupported(commandId);
}


ConstResponsePtr CRateLimitedServletComp::ProcessRequest(const IRequest& request, const QByteArray& subCommandId) const
{
	if (!m_servletPtr.IsValid()){
		return ConstResponsePtr();
	}

	QHostAddress remoteAddress;
	QByteArray forwardedFor;
	const CHttpRequest* httpRequestPtr = dynamic_cast<const CHttpRequest*>(&request);
	if (httpRequestPtr != nullptr){
		remoteAddress = httpRequestPtr->GetRemoteAddress();
		forwardedFor = httpRequestPtr->GetHeaderValue("x-forwarded-for");
	}
	else{
		const CWebSocketRequest* webSocketRequestPtr = dynamic_cast<const CWebSocketRequest*>(&request);
		if (webSocketRequestPtr != nullptr){
			remoteAddress = webSocketRequestPtr->GetRemoteAddress();
		}
	}

	// Without an address (an internal request) there is nothing to count
	if (remoteAddress.isNull()){
		return m_servletPtr->ProcessRequest(request, subCommandId);
	}

	const QByteArray clientKey = GetClientKey(remoteAddress, forwardedFor, m_trustedProxies);

	qint64 retryAfterSecs = 0;
	bool isAccepted = m_rateLimiterCompPtr->AcceptRequest(clientKey, IRequestRateLimiter::B_GENERAL, retryAfterSecs);
	if (isAccepted && IsSensitive(request.GetBody(), m_sensitiveOperations)){
		isAccepted = m_rateLimiterCompPtr->AcceptRequest(clientKey, IRequestRateLimiter::B_SENSITIVE, retryAfterSecs);
	}

	if (isAccepted){
		return m_servletPtr->ProcessRequest(request, subCommandId);
	}

	ConstResponsePtr retVal;
	IResponseUniquePtr responsePtr = request.GetProtocolEngine().CreateResponse(
				request,
				IProtocolEngine::SC_TOO_MANY_REQUESTS,
				CreateTooManyRequestsBody(retryAfterSecs),
				QByteArrayLiteral("application/json; charset=utf-8"));

	CHttpResponse* httpResponsePtr = dynamic_cast<CHttpResponse*>(responsePtr.GetPtr());
	if (httpResponsePtr != nullptr){
		IResponse::Headers headers = httpResponsePtr->GetHeaders();
		headers.insert(QByteArrayLiteral("Retry-After"), QByteArray::number(retryAfterSecs));
		httpResponsePtr->SetHeaders(headers);
	}

	retVal.SetPtr(responsePtr.PopInterfacePtr());

	return retVal;
}


QByteArray CRateLimitedServletComp::GetClientKey(const QHostAddress& remoteAddress, const QByteArray& forwardedFor, const QList<QHostAddress>& trustedProxies)
{
	bool isTrustedProxy = false;
	for (const QHostAddress& proxyAddress : trustedProxies){
		if (proxyAddress.isEqual(remoteAddress, QHostAddress::TolerantConversion)){
			isTrustedProxy = true;
			break;
		}
	}

	if (isTrustedProxy && !forwardedFor.isEmpty()){
		// The proxy appends the address it saw; the entries before it are the client's own claims
		const QHostAddress forwardedAddress(QString::fromLatin1(forwardedFor.split(',').last().trimmed()));
		if (!forwardedAddress.isNull()){
			return forwardedAddress.toString().toLatin1();
		}
	}

	// IPv4 mapped into IPv6 counts as the IPv4 address
	bool isIpv4 = false;
	const quint32 ipv4Address = remoteAddress.toIPv4Address(&isIpv4);

	return isIpv4 ? QHostAddress(ipv4Address).toString().toLatin1() : remoteAddress.toString().toLatin1();
}


bool CRateLimitedServletComp::IsSensitive(const QByteArray& body, const QByteArrayList& operations)
{
	// The operation is checked in the body as sent and as decoded, so an escape (\u0041uthorization) does not hide it
	QByteArrayList texts{body};
	CollectJsonTexts(body, texts, 0);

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
}


} // namespace imtrest


