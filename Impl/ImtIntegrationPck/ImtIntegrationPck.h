// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtintegration/CExternalServiceCatalogComp.h>
#include <imtintegration/CExternalServiceConfigurationComp.h>
#include <imtintegration/CExternalServiceDescriptionComp.h>
#include <imtintegration/CExternalServiceRegistryComp.h>
#include <imtintegrationdb/CExternalServiceConfigurationDbDelegateComp.h>
#include <imtintegrationgql/CExternalServiceControllerComp.h>


/**
	ImtIntegrationPck package
*/
namespace ImtIntegrationPck
{


typedef imtintegration::CExternalServiceDescriptionComp ExternalService;
typedef imtintegration::CExternalServiceCatalogComp ExternalServiceCatalog;
typedef imtintegration::CExternalServiceConfigurationComp ExternalServiceConfiguration;
typedef imtintegration::CExternalServiceRegistryComp ExternalServiceRegistry;
typedef imtintegrationdb::CExternalServiceConfigurationDbDelegateComp ExternalServiceConfigurationDatabaseDelegate;
typedef imtintegrationgql::CExternalServiceControllerComp ExternalServiceController;


} // namespace ImtIntegrationPck


