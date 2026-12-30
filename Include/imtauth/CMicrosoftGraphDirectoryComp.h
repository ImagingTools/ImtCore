// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QJsonObject>
#include <QtCore/QMap>
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IExternalDirectory.h>


namespace imtauth
{


/**
	Microsoft Graph as directory of the Microsoft Entra ID accounts (see CMicrosoftOidcProviderComp).

	The server signs in as the application of the provider (client credentials, with the client secret or the
	certificate of the provider) in the tenant of the account. The application needs the Microsoft Graph application
	permissions User.Read.All and GroupMember.Read.All, granted by an administrator of the tenant.
	- ReadGroups: the security groups of the account (getMemberGroups), for accounts with more groups than a token holds.
	- ReadAccountState: \c accountEnabled of the account; deleted if Microsoft Graph answers that it does not exist.
*/
class CMicrosoftGraphDirectoryComp:
			public ilog::CLoggerComponentBase,
			virtual public IExternalDirectory
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CMicrosoftGraphDirectoryComp);
		I_REGISTER_INTERFACE(IExternalDirectory);
		I_ASSIGN_MULTI_0(m_providerIdsAttrPtr, "ProviderIds", "Providers whose accounts are in the directory, every Microsoft provider if not set", false);
		I_ASSIGN(m_graphEndpointAttrPtr, "GraphEndpoint", "Microsoft Graph endpoint, e.g. https://graph.microsoft.us for US Government", true, "https://graph.microsoft.com");
		I_ASSIGN(m_securityGroupsOnlyAttrPtr, "SecurityGroupsOnly", "Only security groups are read, as the groups claim gives them by default", true, true);
		I_ASSIGN(m_requestTimeoutAttrPtr, "RequestTimeout", "Timeout of the requests in milliseconds", true, 15000);
	I_END_COMPONENT;

	// reimplemented (imtauth::IExternalDirectory)
	virtual bool IsDirectoryOf(const IExternalOidcProvider& provider) const override;
	virtual bool ReadGroups(const IExternalOidcProvider& provider, const QString& subject, QStringList& groups, QString& errorMessage) const override;
	virtual AccountState ReadAccountState(const IExternalOidcProvider& provider, const QString& subject, QString& errorMessage) const override;

private:
	struct Account
	{
		QString tenantId;
		QString objectId;
	};

	struct CachedToken
	{
		QByteArray accessToken;
		QDateTime expiresAt;
	};

	bool ParseSubject(const IExternalOidcProvider& provider, const QString& subject, Account& account, QString& errorMessage) const;
	QString GetGraphEndpoint() const;

	/**
		Send a request to Microsoft Graph with an application token of the tenant; a rejected token is renewed once.
	*/
	bool SendGraphRequest(
				const IExternalOidcProvider& provider,
				const QString& tenantId,
				const QString& path,
				const QByteArray& jsonBody,
				QJsonObject& response,
				int& statusCode,
				QString& errorMessage) const;
	bool GetApplicationToken(const IExternalOidcProvider& provider, const QString& tenantId, bool isRenewalForced, QByteArray& accessToken, QString& errorMessage) const;
	static QByteArray GetTokenCacheKey(const IExternalOidcProvider& provider, const QString& tenantId);

	/**
		Token endpoint of the tenant: the one of the provider with the tenant of the account (".../{tenant}/oauth2/v2.0/token").
	*/
	static QString GetTenantTokenEndpoint(const IExternalOidcProvider& provider, const QString& tenantId);

private:
	I_MULTIATTR(QByteArray, m_providerIdsAttrPtr);
	I_ATTR(QString, m_graphEndpointAttrPtr);
	I_ATTR(bool, m_securityGroupsOnlyAttrPtr);
	I_ATTR(int, m_requestTimeoutAttrPtr);

	mutable QMutex m_tokenMutex;
	mutable QMap<QByteArray, CachedToken> m_tokens;
};


} // namespace imtauth


