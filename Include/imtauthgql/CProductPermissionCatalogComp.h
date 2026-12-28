// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>

// ImtCore includes
#include <imtauth/IStandardRoleManager.h>
#include <imtbase/IObjectCollection.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ProductPermissionCatalog_fwd.h>


namespace imtauthgql
{


/**
	Stores the permission trees the servers of products publish.
*/
class CProductPermissionCatalogComp: public sdl::V1_0::imtauth::CProductPermissionCatalogGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CProductPermissionCatalogGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CProductPermissionCatalogComp);
		I_ASSIGN(m_snapshotCollectionCompPtr, "SnapshotCollection", "Published permission trees", true, "SnapshotCollection");
		I_ASSIGN(m_standardRoleManagerCompPtr, "StandardRoleManager", "Creates the root organization of a product on a server that has no organization", false, "StandardRoleManager");
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtauth::CProductPermissionCatalogGqlHandlerCompBase)
	virtual sdl::V1_0::imtauth::CPublishProductPermissionsPayload OnPublishProductPermissions(
				const sdl::V1_0::imtauth::CPublishProductPermissionsGqlRequest& publishRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

private:
	I_REF(imtbase::IObjectCollection, m_snapshotCollectionCompPtr);
	I_REF(imtauth::IStandardRoleManager, m_standardRoleManagerCompPtr);

	mutable QMutex m_publishMutex;
};


} // namespace imtauthgql
