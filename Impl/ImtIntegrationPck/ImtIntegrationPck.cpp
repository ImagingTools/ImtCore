// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "ImtIntegrationPck.h"


// ACF includes
#include <icomp/export.h>


namespace ImtIntegrationPck
{


I_EXPORT_PACKAGE(
			"ImtIntegrationPck",
			"External services of a product and their configuration",
			IM_PROJECT("\"ImagingTools Core Framework\"") IM_COMPANY("ImagingTools"));

I_EXPORT_COMPONENT(
			ExternalService,
			"External service of the product, e.g. a language model, a generator or a converter",
			"External Service Description Integration");

I_EXPORT_COMPONENT(
			ExternalServiceCatalog,
			"External services of the product, grouped by their purpose",
			"External Service Catalog Integration");

I_EXPORT_COMPONENT(
			ExternalServiceConfiguration,
			"Settings of the external services of a tenant",
			"External Service Configuration Tenant Integration");

I_EXPORT_COMPONENT(
			ExternalServiceRegistry,
			"External services as the tenants use them, with protected API keys and connection check",
			"External Service Registry Tenant API Key Integration");

I_EXPORT_COMPONENT(
			ExternalServiceConfigurationDatabaseDelegate,
			"SQL delegate of the settings of the external services",
			"External Service Configuration SQL Database Delegate Integration");

I_EXPORT_COMPONENT(
			ExternalServiceController,
			"GraphQL controller of the external services",
			"External Service GraphQL Controller Integration");


} // namespace ImtIntegrationPck


