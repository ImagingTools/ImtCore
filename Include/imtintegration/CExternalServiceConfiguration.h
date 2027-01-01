// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/TIdentifiableWrap.h>
#include <imtintegration/IExternalServiceConfiguration.h>


namespace imtintegration
{


/**
	Settings of the external services of one tenant, empty by default.

	\ingroup imtintegration
*/
class CExternalServiceConfiguration: virtual public IExternalServiceConfiguration
{
public:
	// reimplemented (imtintegration::IExternalServiceConfiguration)
	virtual QByteArray GetTenantId() const override;
	virtual void SetTenantId(const QByteArray& tenantId) override;
	virtual Entries GetEntries() const override;
	virtual void SetEntries(const Entries& entries) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual bool IsEqual(const IChangeable& object) const override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

private:
	QByteArray m_tenantId;
	Entries m_entries;
};


typedef imtbase::TIdentifiableWrap<CExternalServiceConfiguration> CIdentifiableExternalServiceConfiguration;


} // namespace imtintegration


