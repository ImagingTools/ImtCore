// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtcol/IObjectIdFilter.h>


namespace imtcol
{


class CObjectIdFilter: virtual public IObjectIdFilter
{
public:
	// reimplemented (imtcol::IObjectIdFilter)
	virtual QByteArrayList GetObjectIds() const override;
	virtual void SetObjectIds(const QByteArrayList& objectIds) override;
	virtual ConditionType GetConditionType() const override;
	virtual void SetConditionType(ConditionType type) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual int GetSupportedOperations() const override;
	virtual bool CopyFrom(const IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual bool IsEqual(const IChangeable& object) const override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

private:
	QByteArrayList m_objectIds;
	ConditionType m_conditionType = CT_IN;
};


} // namespace imtcol

