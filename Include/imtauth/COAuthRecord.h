// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonObject>

// ACF includes
#include <icomp/CComponentBase.h>
#include <iser/ISerializable.h>

// ImtCore includes
#include <imtbase/TIdentifiableWrap.h>


namespace imtauth
{


/**
	Record of the OAuth authorization server: a registered client or a grant of a user to a client.
	The fields are kept as JSON and serialized as one text, so the records of both tables share one class.
	Secrets are never stored: the record holds only their SHA-256 hashes.

	\ingroup imtauth
*/
class COAuthRecord: virtual public iser::ISerializable
{
public:
	COAuthRecord() = default;
	explicit COAuthRecord(const QJsonObject& data);

	QJsonObject GetData() const;
	void SetData(const QJsonObject& data);

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual int GetSupportedOperations() const override;
	virtual bool CopyFrom(const IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual bool IsEqual(const IChangeable& object) const override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

private:
	QJsonObject m_data;
};


typedef imtbase::TIdentifiableWrap<COAuthRecord> CIdentifiableOAuthRecord;


/**
	Component of an OAuth record, used as factory of the collections.

	\ingroup imtauth
*/
class COAuthRecordComp:
			public icomp::CComponentBase,
			public CIdentifiableOAuthRecord
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(COAuthRecordComp);
		I_REGISTER_INTERFACE(iser::ISerializable);
	I_END_COMPONENT;
};


} // namespace imtauth


