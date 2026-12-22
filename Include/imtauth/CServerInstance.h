// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/TIdentifiableWrap.h>
#include <imtauth/IServerInstance.h>


namespace imtauth
{


class CServerInstance: virtual public IServerInstance
{
public:
	CServerInstance();

	// reimplemented (imtauth::IServerInstance)
	virtual QByteArray GetProductId() const override;
	virtual void SetProductId(const QByteArray& productId) override;
	virtual QByteArray GetClientProductId() const override;
	virtual void SetClientProductId(const QByteArray& clientProductId) override;
	virtual QString GetInstanceName() const override;
	virtual void SetInstanceName(const QString& instanceName) override;
	virtual QString GetProductName() const override;
	virtual void SetProductName(const QString& productName) override;
	virtual QString GetProductVersion() const override;
	virtual void SetProductVersion(const QString& productVersion) override;
	virtual QString GetHostName() const override;
	virtual void SetHostName(const QString& hostName) override;
	virtual QString GetLastHostName() const override;
	virtual void SetLastHostName(const QString& hostName) override;
	virtual QByteArray GetSecretHash() const override;
	virtual void SetSecretHash(const QByteArray& secretHash) override;
	virtual Status GetStatus() const override;
	virtual void SetStatus(Status status) override;
	virtual QByteArrayList GetScopes() const override;
	virtual void SetScopes(const QByteArrayList& scopes) override;
	virtual QByteArray GetTokenId() const override;
	virtual void SetTokenId(const QByteArray& tokenId) override;
	virtual QDateTime GetFirstSeenAt() const override;
	virtual void SetFirstSeenAt(const QDateTime& time) override;
	virtual QDateTime GetLastSeenAt() const override;
	virtual void SetLastSeenAt(const QDateTime& time) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual bool IsEqual(const IChangeable& object) const override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

protected:
	QByteArray m_productId;
	QByteArray m_clientProductId;
	QString m_instanceName;
	QString m_productName;
	QString m_productVersion;
	QString m_hostName;
	QString m_lastHostName;
	QByteArray m_secretHash;
	Status m_status;
	QByteArrayList m_scopes;
	QByteArray m_tokenId;
	QDateTime m_firstSeenAt;
	QDateTime m_lastSeenAt;
};


typedef imtbase::TIdentifiableWrap<CServerInstance> CIdentifiableServerInstance;


} // namespace imtauth


