// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>

// ACF includes
#include <iser/ISerializable.h>


namespace imtauth
{


/**
	State of the sign-in with external identity providers that has to be shared by the instances of a server:
	a started sign-in (kind "Login", ID = login ID, lookup key = state) or a session opened by an external
	account (kind "Session", ID = session ID, lookup key = provider and session or account of the provider).
	The data is a JSON object written and read by the external login controller only.
	\ingroup Authorization
*/
class CExternalLoginRecord: virtual public iser::ISerializable
{
public:
	QByteArray GetId() const;
	void SetId(const QByteArray& id);
	QByteArray GetKind() const;
	void SetKind(const QByteArray& kind);
	QByteArray GetLookupKey() const;
	void SetLookupKey(const QByteArray& lookupKey);
	QDateTime GetExpiresAt() const;
	void SetExpiresAt(const QDateTime& expiresAt);
	QByteArray GetData() const;
	void SetData(const QByteArray& data);

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual bool IsEqual(const IChangeable& object) const override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

private:
	QByteArray m_id;
	QByteArray m_kind;
	QByteArray m_lookupKey;
	QDateTime m_expiresAt;
	QByteArray m_data;
};


} // namespace imtauth


