// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/TIdentifiableWrap.h>
#include <imtauth/IMfaCredential.h>


namespace imtauth
{


class CMfaCredential: virtual public IMfaCredential
{
public:
	CMfaCredential();

	// reimplemented (imtauth::IMfaCredential)
	virtual QByteArray GetUserId() const override;
	virtual void SetUserId(const QByteArray& userId) override;
	virtual QByteArray GetEncryptedSecret() const override;
	virtual void SetEncryptedSecret(const QByteArray& encryptedSecret) override;
	virtual QDateTime GetEnrolledAt() const override;
	virtual void SetEnrolledAt(const QDateTime& enrolledAt) override;
	virtual qint64 GetLastUsedStep() const override;
	virtual void SetLastUsedStep(qint64 step) override;
	virtual QByteArrayList GetRecoveryCodeHashes() const override;
	virtual void SetRecoveryCodeHashes(const QByteArrayList& hashes) override;
	virtual qint64 GetRevision() const override;
	virtual void SetRevision(qint64 revision) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual bool IsEqual(const IChangeable& object) const override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

protected:
	QByteArray m_userId;
	QByteArray m_encryptedSecret;
	QDateTime m_enrolledAt;
	qint64 m_lastUsedStep;
	QByteArrayList m_recoveryCodeHashes;
	qint64 m_revision;
};


typedef imtbase::TIdentifiableWrap<CMfaCredential> CIdentifiableMfaCredential;


} // namespace imtauth


