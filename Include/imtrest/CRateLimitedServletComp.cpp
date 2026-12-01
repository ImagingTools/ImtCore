// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtrest/CRateLimitedServletComp.h>


// ImtCore includes
#include <imtrest/CHttpRequest.h>
#include <imtrest/CHttpResponse.h>
#include <imtrest/CWebSocketRequest.h>
#include <imtrest/IProtocolEngine.h>


namespace imtrest
{


namespace
{


bool IsWordCharacter(char character)
{
	return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') || (character >= '0' && character <= '9') || character == '_';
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
				QByteArrayLiteral("Too many requests"),
				QByteArrayLiteral("text/plain; charset=utf-8"));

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
	for (const QByteArray& operation : operations){
		if (operation.isEmpty()){
			continue;
		}

		qsizetype index = body.indexOf(operation);
		while (index >= 0){
			const qsizetype end = index + operation.size();
			const bool isWordStart = index == 0 || !IsWordCharacter(body.at(index - 1));
			const bool isWordEnd = end >= body.size() || !IsWordCharacter(body.at(end));
			if (isWordStart && isWordEnd){
				return true;
			}

			index = body.indexOf(operation, end);
		}
	}

	return false;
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


