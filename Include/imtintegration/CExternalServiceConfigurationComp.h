// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtintegration/CExternalServiceConfiguration.h>


namespace imtintegration
{


/**
	Component of the settings of the external services of a tenant, used as factory of the registry.

	\ingroup imtintegration
*/
class CExternalServiceConfigurationComp:
			public icomp::CComponentBase,
			public CIdentifiableExternalServiceConfiguration
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CExternalServiceConfigurationComp);
		I_REGISTER_INTERFACE(IExternalServiceConfiguration);
		I_REGISTER_INTERFACE(iser::ISerializable);
	I_END_COMPONENT;
};


} // namespace imtintegration


