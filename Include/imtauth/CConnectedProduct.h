// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IConnectedProduct.h>
#include <imtbase/TIdentifiableWrap.h>


namespace imtauth
{


class CConnectedProduct: virtual public IConnectedProduct
{
public:
	// reimplemented (imtauth::IConnectedProduct)
	virtual QByteArray GetProductId() const override;
	virtual void SetProductId(const QByteArray& productId) override;
	virtual QString GetProductName() const override;
	virtual void SetProductName(const QString& name) override;
	virtual QString GetProductDescription() const override;
	virtual void SetProductDescription(const QString& description) override;
	virtual QString GetLocation() const override;
	virtual void SetLocation(const QString& location) override;
	virtual QString GetAccessUrl() const override;
	virtual void SetAccessUrl(const QString& accessUrl) override;
	virtual QByteArray GetProjectId() const override;
	virtual void SetProjectId(const QByteArray& projectId) override;
	virtual Credentials GetCredentials() const override;
	virtual void SetCredentials(const Credentials& credentials) override;
	virtual Attachments GetAttachments() const override;
	virtual void SetAttachments(const Attachments& attachments) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual int GetSupportedOperations() const override;
	virtual bool CopyFrom(const istd::IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual bool IsEqual(const istd::IChangeable& object) const override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

private:
	bool SerializeCredentials(iser::IArchive& archive);
	bool SerializeAttachments(iser::IArchive& archive);

private:
	QByteArray m_productId;
	QString m_name;
	QString m_description;
	QString m_location;
	QString m_accessUrl;
	QByteArray m_projectId;
	Credentials m_credentials;
	Attachments m_attachments;
};


typedef imtbase::TIdentifiableWrap<CConnectedProduct> CIdentifiableConnectedProduct;


} // namespace imtauth
