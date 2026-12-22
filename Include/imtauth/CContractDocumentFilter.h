// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IContractDocumentFilter.h>


namespace imtauth
{


class CContractDocumentFilter: virtual public IContractDocumentFilter
{
public:
	CContractDocumentFilter();

	// reimplemented (imtauth::IContractDocumentFilter)
	virtual FilterMode GetFilterMode() const override;
	virtual void SetFilterMode(FilterMode mode) override;
	virtual QByteArrayList GetContractIds() const override;
	virtual void SetContractIds(const QByteArrayList& contractIds) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual int GetSupportedOperations() const override;
	virtual bool CopyFrom(const IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

private:
	FilterMode m_filterMode;
	QByteArrayList m_contractIds;
};


} // namespace imtauth


