// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauthdb/CSerializedObjectDbDelegateCompBase.h>
#include <imtintegration/IExternalServiceConfiguration.h>


namespace imtintegrationdb
{


/**
	SQL delegate of the settings of the external services (table "ExternalServiceConfigurations").
	The object ID is the tenant ID. The API keys are stored only in protected form, inside the serialized data.

	\ingroup imtintegrationdb
*/
class CExternalServiceConfigurationDbDelegateComp: public imtauthdb::CSerializedObjectDbDelegateCompBase
{
public:
	typedef imtauthdb::CSerializedObjectDbDelegateCompBase BaseClass;

	I_BEGIN_COMPONENT(CExternalServiceConfigurationDbDelegateComp)
		I_ASSIGN(m_dataFactoryCompPtr, "ConfigurationFactory", "Factory of the stored objects", true, "ExternalServiceConfiguration");
	I_END_COMPONENT

protected:
	// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)
	virtual istd::IChangeableUniquePtr CreateDataObject() const override;
	virtual bool GetColumns(const istd::IChangeable& object, Columns& columns) const override;

private:
	I_FACT(imtintegration::IExternalServiceConfiguration, m_dataFactoryCompPtr);
};


} // namespace imtintegrationdb


