// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QDateTime>
#include <QtCore/QString>

// ACF includes
#include <iser/ISerializable.h>


namespace imtauth
{


/**
	A server of a product that registered itself at this server, stored under its instance ID (a UUID it generated).
	It is pending until an administrator authorizes it; only then it is given a token.

	\ingroup Authentication
*/
class IServerInstance: virtual public iser::ISerializable
{
public:
	enum Status
	{
		S_PENDING,
		S_AUTHORIZED,
		S_REJECTED
	};

	/// Product of the server
	virtual QByteArray GetProductId() const = 0;
	virtual void SetProductId(const QByteArray& productId) = 0;

	/// The client product its token is issued for: the product, or one entry per instance in a catalog of installations
	virtual QByteArray GetClientProductId() const = 0;
	virtual void SetClientProductId(const QByteArray& clientProductId) = 0;

	/// Name of the instance, given by the server (e.g. its host or a configured client ID)
	virtual QString GetInstanceName() const = 0;
	virtual void SetInstanceName(const QString& instanceName) = 0;

	virtual QString GetProductName() const = 0;
	virtual void SetProductName(const QString& productName) = 0;

	virtual QString GetProductVersion() const = 0;
	virtual void SetProductVersion(const QString& productVersion) = 0;

	/// Host the server named at its first registration
	virtual QString GetHostName() const = 0;
	virtual void SetHostName(const QString& hostName) = 0;

	/// Host the server named at its last request; another than the first one means a copied instance
	virtual QString GetLastHostName() const = 0;
	virtual void SetLastHostName(const QString& hostName) = 0;

	/// SHA-256 (hex) of the secret of the server; only the server that registered first knows the secret
	virtual QByteArray GetSecretHash() const = 0;
	virtual void SetSecretHash(const QByteArray& secretHash) = 0;

	virtual Status GetStatus() const = 0;
	virtual void SetStatus(Status status) = 0;

	/// Permissions its token holds, chosen at the authorization
	virtual QByteArrayList GetScopes() const = 0;
	virtual void SetScopes(const QByteArrayList& scopes) = 0;

	/// The token issued to the server; empty while it has none
	virtual QByteArray GetTokenId() const = 0;
	virtual void SetTokenId(const QByteArray& tokenId) = 0;

	virtual QDateTime GetFirstSeenAt() const = 0;
	virtual void SetFirstSeenAt(const QDateTime& time) = 0;

	virtual QDateTime GetLastSeenAt() const = 0;
	virtual void SetLastSeenAt(const QDateTime& time) = 0;
};


inline QString ToString(IServerInstance::Status status)
{
	switch (status){
	case IServerInstance::S_AUTHORIZED:
		return QStringLiteral("Authorized");
	case IServerInstance::S_REJECTED:
		return QStringLiteral("Rejected");
	default:
		return QStringLiteral("Pending");
	}
}


inline bool FromString(const QString& text, IServerInstance::Status& status)
{
	if (text == QStringLiteral("Pending")){
		status = IServerInstance::S_PENDING;
	}
	else if (text == QStringLiteral("Authorized")){
		status = IServerInstance::S_AUTHORIZED;
	}
	else if (text == QStringLiteral("Rejected")){
		status = IServerInstance::S_REJECTED;
	}
	else{
		return false;
	}

	return true;
}


/**
	Code the administrator compares with the one the server shows before authorizing it: XXXX-XXXX from the hash of its secret.
*/
inline QString GetVerificationCode(const QByteArray& secretHash)
{
	const QString hex = QString::fromLatin1(secretHash.left(8)).toUpper();

	return hex.length() == 8 ? hex.left(4) + QLatin1Char('-') + hex.mid(4) : QString();
}


} // namespace imtauth


