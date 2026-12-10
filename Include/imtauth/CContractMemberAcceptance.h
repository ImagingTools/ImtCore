// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/TIdentifiableWrap.h>
#include <imtauth/IContractMemberAcceptance.h>


namespace imtauth
{


class CContractMemberAcceptance: virtual public IContractMemberAcceptance
{
public:
	CContractMemberAcceptance();

	// reimplemented (imtauth::IContractMemberAcceptance)
	virtual QByteArray GetContractId() const override;
	virtual void SetContractId(const QByteArray& value) override;
	virtual QByteArray GetUserId() const override;
	virtual void SetUserId(const QByteArray& value) override;
	virtual bool IsAccepted() const override;
	virtual void SetAccepted(bool value) override;
	virtual int GetRevision() const override;
	virtual void SetRevision(int value) override;
	virtual QByteArray GetContentHash() const override;
	virtual void SetContentHash(const QByteArray& value) override;
	virtual QString GetComment() const override;
	virtual void SetComment(const QString& value) override;
	virtual QDateTime GetAnsweredAt() const override;
	virtual void SetAnsweredAt(const QDateTime& value) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual bool IsEqual(const IChangeable& object) const override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

protected:
	QByteArray m_contractId;
	QByteArray m_userId;
	bool m_isAccepted;
	int m_revision;
	QByteArray m_contentHash;
	QString m_comment;
	QDateTime m_answeredAt;
};


typedef imtbase::TIdentifiableWrap<CContractMemberAcceptance> CIdentifiableContractMemberAcceptance;


} // namespace imtauth


