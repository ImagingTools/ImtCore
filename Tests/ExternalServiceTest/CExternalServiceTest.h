// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Tests of the external services of the tenants: catalog of the product, settings with protected API key,
	isolation of the tenants, addresses given by a tenant, connection check and GraphQL controller.
*/
class CExternalServiceTest: public QObject
{
	Q_OBJECT

private slots:
	void testConfiguration_SerializeRoundTrip();
	void testCatalog_ServicesAndDefaults();
	void testSave_KeepsAndDropsApiKey();
	void testSave_RefusesInvalidValues();
	void testSave_IncompleteServiceStaysDisabled();
	void testSave_OneDefaultForEachCategory();
	void testSave_CustomServices();
	void testSave_CustomEndpointsOnlyWhenAllowed();
	void testSave_UnreadableSettingsAreKept();
	void testTenantsAreIsolated();
	void testConnection_OnlyForEnabledDirectService();
	void testConnection_RefusesPrivateNetwork();
	void testCheck_ModelsAndRefusals();
	void testCheck_StoredKeyOnlyForStoredAddress();
	void testPublicAddresses();
	void testController_PermissionsAndSecrets();
	void testController_ChangesOwnTenantOnly();
};


