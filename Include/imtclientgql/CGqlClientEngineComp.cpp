// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtclientgql/CGqlClientEngineComp.h>


// Qt includes
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>

// ImtCore includes
#include<imtbase/imtbase.h>


namespace imtclientgql
{


// public methods

CGqlClientEngineComp::CGqlClientEngineComp()
{
}


// reimplemented (imtclientgql::IClientProtocolEngine)

QNetworkRequest* CGqlClientEngineComp::CreateNetworkRequest(const imtgql::IGqlRequest& request, imtbase::IUrlParam* urlParam) const
{
	QNetworkRequest* networkRequest = new QNetworkRequest();
	networkRequest->setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/graphql"));

	QUrl url;

	if (urlParam != nullptr){
		url = urlParam->GetUrl();
	}
	else{
		if (m_serverConnectionCompPtr.IsValid()){
			if (m_serverConnectionCompPtr->GetUrl(imtcom::IServerConnectionInterface::PT_HTTP, url)){
				QString urlString = url.toString();

				QByteArray prefix;
				if (m_prefixServerAttrPtr.IsValid()){
					prefix  = *m_prefixServerAttrPtr;
				}

				if (m_applicationInfoCompPtr.IsValid()){
					prefix = m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_APPLICATION_ID).toUtf8();
				}

				if (!prefix.isEmpty()){
					if (!prefix.startsWith('/')){
						prefix.prepend('/');
					}

					urlString.append(prefix);
				}

				urlString.append("/graphql");
				url = QUrl(urlString);
			}
			else{
				Q_ASSERT(false);

				return nullptr;
			}
		}
		else{
			return nullptr;
		}
	}

	networkRequest->setUrl(url);

	// It names the product only: the rights of a request come from the token of its user
	const QByteArray serverToken = m_serverCredentialCompPtr.IsValid() ? m_serverCredentialCompPtr->GetServerToken() : QByteArray();

	const bool isUserTokenForwarded = *m_forwardUserTokenAttrPtr;

	if (m_clientProductIdAttrPtr.IsValid() && !(*m_clientProductIdAttrPtr).isEmpty()){
		networkRequest->setRawHeader(imtbase::s_productIdHeaderId, *m_clientProductIdAttrPtr);
	}

	const imtgql::IGqlContext* contextPtr = request.GetRequestContext();
	if (contextPtr != nullptr){
		// Acting on its own, the server is named by its token alone
		QByteArray productId = contextPtr->GetProductId();
		if (isUserTokenForwarded && !productId.isEmpty()){
			networkRequest->setRawHeader(imtbase::s_productIdHeaderId, productId);
		}

		QByteArray token = contextPtr->GetToken();
		if (isUserTokenForwarded && !token.isEmpty()){
			networkRequest->setRawHeader(imtbase::s_authenticationTokenHeaderId, token);
		}

		QByteArray languageId = contextPtr->GetLanguageId();
		if (!languageId.isEmpty()){
			networkRequest->setRawHeader(imtbase::s_languageIdHeaderId, languageId);
		}

		// A forwarded request keeps its ID: the remote server names it in the DocumentChanged notification
		QByteArray requestId = contextPtr->GetHeaders().value(imtbase::s_requestIdHeaderId.toLower());
		if (!requestId.isEmpty()){
			networkRequest->setRawHeader(imtbase::s_requestIdHeaderId, requestId);
		}
	}

	if (!serverToken.isEmpty()){
		networkRequest->setRawHeader(imtbase::s_serverTokenHeaderId, serverToken);

		// The users of this server are unknown behind it: the server acts with its own token and its rights
		if (!isUserTokenForwarded){
			networkRequest->setRawHeader(imtbase::s_authenticationTokenHeaderId, serverToken);
		}
	}

	const QByteArray protocolVersion = request.GetProtocolVersion();
	if (!protocolVersion.isEmpty()){
		networkRequest->setRawHeader(imtbase::s_protocolVersionHeaderId, protocolVersion);
	}

	return networkRequest;
}


} // namespace imtclientgql


