// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>
#include <QtCore/QObject>
#include <QtCore/QTimer>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtclientgql/IAsyncGqlClient.h>
#include <imtclientgql/IServerCredentialProvider.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ServerTokens_fwd.h>


namespace imtclientgql
{


/**
	Token of this server obtained by asking the remote server to connect it as <ProductId>-<ClientId>.

	A token in the environment variable of \c CServerCredentialProviderComp is used as it is.
	Otherwise the server asks the remote server until an administrator there approves it; the token
	it gets then and the secret proving that it asked are kept in a file of the application data directory,
	readable by the owner only. A rejected server, or one whose client ID changed, drops its token.
*/
class CEnrollingServerCredentialProviderComp:
			public QObject,
			public ilog::CLoggerComponentBase,
			virtual public IServerCredentialProvider
{
	Q_OBJECT
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CEnrollingServerCredentialProviderComp);
		I_REGISTER_INTERFACE(IServerCredentialProvider);
		I_ASSIGN(m_serverProductIdAttrPtr, "ServerProductId", "Product of the remote server; it names the environment variable and the file of the token", true, "");
		I_ASSIGN(m_productIdAttrPtr, "ProductId", "Product of this server", true, "");
		I_ASSIGN(m_productNameAttrPtr, "ProductName", "Name of this product shown to the administrator of the remote server", false, "");
		I_ASSIGN(m_clientIdCompPtr, "ClientId", "Identifier of this installation, e.g. test or production", true, "ClientId");
		I_ASSIGN(m_asyncClientCompPtr, "AsyncClient", "Client of the remote server sending no token", true, "AsyncClient");
		I_ASSIGN(m_pollIntervalAttrPtr, "PollInterval", "Pause in ms between the requests while this server waits for the approval", false, 30000);
	I_END_COMPONENT;

	// reimplemented (imtclientgql::IServerCredentialProvider)
	virtual QByteArray GetServerToken() const override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

private:
	QString GetFilePath() const;
	void Load();
	void Save() const;
	QByteArray GetClientId() const;
	void SendRequest();
	void OnRequestFinished(const GqlModelResult<sdl::V1_0::imtauth::CRequestServerEnrollmentPayload>& result);
	void ScheduleRequest();

private:
	I_ATTR(QByteArray, m_serverProductIdAttrPtr);
	I_ATTR(QByteArray, m_productIdAttrPtr);
	I_ATTR(QString, m_productNameAttrPtr);
	I_REF(iprm::ITextParam, m_clientIdCompPtr);
	I_REF(IAsyncGqlClient, m_asyncClientCompPtr);
	I_ATTR(int, m_pollIntervalAttrPtr);

	mutable QMutex m_mutex;
	QByteArray m_token;
	QByteArray m_secret;
	// The client ID the token was given for
	QByteArray m_clientId;
	bool m_isEnvironmentToken = false;
	QString m_lastStatus;
	QString m_lastError;
	QTimer m_requestTimer;
};


} // namespace imtclientgql


