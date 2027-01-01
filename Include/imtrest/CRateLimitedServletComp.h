// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>
#include <QtNetwork/QHostAddress>

// ACF includes
#include <icomp/CComponentBase.h>
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtrest/IRequestRateLimiter.h>
#include <imthttp/IRequestServlet.h>


namespace imtrest
{


/**
	Puts a servlet behind a limit of requests per client address (IRequestRateLimiter). A refused request is answered with
	429 Too Many Requests, a Retry-After header and a GraphQL error (CreateTooManyRequestsBody) or, for a browser that asks
	for a page, a page (CreateTooManyRequestsPage), the servlet does not see it.

	- The client is the remote address of the connection. Behind a reverse proxy listed in TrustedProxies, it is the last
	  address of X-Forwarded-For that the proxy added.
	- The trusted proxies and the exempt clients are settings if TrustedProxiesParam and ExemptClientsParam are set; a
	  change of them applies to the next request.
	- A request is sensitive (stricter bucket) if its body names one of SensitiveOperations, for example the GraphQL
	  operations of the sign-in. The body is checked as sent and with its JSON decoded.

	\ingroup Rest
*/
class CRateLimitedServletComp:
			public icomp::CComponentBase,
			virtual public imthttp::IRequestServlet
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CRateLimitedServletComp);
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
		I_ASSIGN(m_servletFactoryPtr, "Servlet", "Servlet behind the limit, created for this instance", true, "Servlet");
		I_ASSIGN(m_rateLimiterCompPtr, "RateLimiter", "Limit shared by all instances", true, "RateLimiter");
		I_ASSIGN_MULTI_0(m_sensitiveOperationsAttrPtr, "SensitiveOperations", "Names in the body that make a request sensitive, e.g. Authorization, UserToken", false);
		I_ASSIGN_MULTI_0(m_trustedProxiesAttrPtr, "TrustedProxies", "Addresses of reverse proxies whose X-Forwarded-For is used", false);
		I_ASSIGN_MULTI_0(m_exemptClientsAttrPtr, "ExemptClients", "Addresses whose requests are not limited, e.g. product servers that limit their own clients", false);
		I_ASSIGN(m_trustedProxiesParamCompPtr, "TrustedProxiesParam", "Addresses of trusted reverse proxies, a setting (see ParseAddresses); takes precedence over TrustedProxies", false, "TrustedProxiesParam");
		I_ASSIGN(m_exemptClientsParamCompPtr, "ExemptClientsParam", "Addresses of exempt clients, a setting (see ParseAddresses); takes precedence over ExemptClients", false, "ExemptClientsParam");
	I_END_COMPONENT;

	// reimplemented (imthttp::IRequestServlet)
	virtual bool IsCommandSupported(const QByteArray& commandId) const override;
	virtual imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& subCommandId = QByteArray()) const override;

	/**
		Client key of a request: the remote address, or behind trusted proxies the address in X-Forwarded-For
		next to the last trusted one (read from the right). IPv6 addresses count per /64 network.
	*/
	static QByteArray GetClientKey(const QHostAddress& remoteAddress, const QByteArray& forwardedFor, const QList<QHostAddress>& trustedProxies);

	/**
		Whether a body names one of the operations as a whole word: in the string values of its JSON (also JSON in a
		string), not in keys and not under "headers" or "extensions"; a body that is no JSON is read as it is.
	*/
	static bool IsSensitive(const QByteArray& body, const QByteArrayList& operations);

	/**
		GraphQL error of a refused request: extensions with code TOO_MANY_REQUESTS, status 429 and retryAfter in seconds.
	*/
	static QByteArray CreateTooManyRequestsBody(qint64 retryAfterSecs);

	/**
		Whether the Accept header asks for a page, as browsers do for an address or a sent form. API clients do not.
	*/
	static bool IsPageRequested(const QByteArray& accept);

	/**
		Page of a refused request, shown to the user instead of the GraphQL error if the request came from a page.
	*/
	static QByteArray CreateTooManyRequestsPage(qint64 retryAfterSecs);

	/**
		Addresses of a list in a text: separated by line breaks, commas, semicolons or spaces. An entry that is no
		address is skipped and added to \c invalidEntriesPtr.
	*/
	static QList<QHostAddress> ParseAddresses(const QString& text, QStringList* invalidEntriesPtr = nullptr);

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	I_FACT(imthttp::IRequestServlet, m_servletFactoryPtr);
	I_REF(IRequestRateLimiter, m_rateLimiterCompPtr);
	I_MULTIATTR(QByteArray, m_sensitiveOperationsAttrPtr);
	I_MULTIATTR(QString, m_trustedProxiesAttrPtr);
	I_MULTIATTR(QString, m_exemptClientsAttrPtr);
	I_REF(iprm::ITextParam, m_trustedProxiesParamCompPtr);
	I_REF(iprm::ITextParam, m_exemptClientsParamCompPtr);

	/// Addresses of the setting, parsed again only when its text changed; the attribute addresses without a setting
	QList<QHostAddress> GetAddresses(
				const iprm::ITextParam* paramPtr,
				const QList<QHostAddress>& attributeAddresses,
				QString& cachedText,
				QList<QHostAddress>& cachedAddresses) const;

	istd::TUniqueInterfacePtr<imthttp::IRequestServlet> m_servletPtr;
	QByteArrayList m_sensitiveOperations;
	QList<QHostAddress> m_trustedProxies;
	QList<QHostAddress> m_exemptClients;

	mutable QMutex m_settingsMutex;
	mutable QString m_trustedProxiesText;
	mutable QList<QHostAddress> m_trustedProxiesOfText;
	mutable QString m_exemptClientsText;
	mutable QList<QHostAddress> m_exemptClientsOfText;
};


} // namespace imtrest


