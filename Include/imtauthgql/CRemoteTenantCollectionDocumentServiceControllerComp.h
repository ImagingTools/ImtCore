// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/ITenantManager.h>
#include <imtclientgql/TClientRequestManagerCompWrap.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/TenantCollectionDocumentService_fwd.h>


namespace imtauthgql
{


class CRemoteTenantCollectionDocumentServiceControllerComp:
			public imtclientgql::TClientRequestManagerCompWrap<
							sdl::V1_0::imtauth::CTenantCollectionDocumentServiceGqlHandlerCompBase>
{
public:
	typedef imtclientgql::TClientRequestManagerCompWrap<
					sdl::V1_0::imtauth::CTenantCollectionDocumentServiceGqlHandlerCompBase> BaseClass;

	I_BEGIN_COMPONENT(CRemoteTenantCollectionDocumentServiceControllerComp);
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "The organizations notified of a saved change: what the sessions of this server may do can change with it", false, "TenantManager");
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtauth::CTenantCollectionDocumentServiceGqlHandlerCompBase)
	virtual sdl::V1_0::imtauth::CTenantData OnGetTenantRepresentation(
				const sdl::V1_0::imtauth::CGetTenantRepresentationGqlRequest& getTenantRepresentationRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CDocumentOperationStatus OnUpdateTenantFromRepresentation(
				const sdl::V1_0::imtauth::CUpdateTenantFromRepresentationGqlRequest& updateTenantFromRepresentationRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CTenantProperties OnGetTenantProperties(
				const sdl::V1_0::imtauth::CGetTenantPropertiesGqlRequest& getTenantPropertiesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CTenantIconPreview OnGetTenantIconPreview(
				const sdl::V1_0::imtauth::CGetTenantIconPreviewGqlRequest& getTenantIconPreviewRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CDocumentOperationStatus OnSetTenantProperties(
				const sdl::V1_0::imtauth::CSetTenantPropertiesGqlRequest& setTenantPropertiesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

private:
	/**
		Forwards a change of an organization; a saved one is notified by the organizations.
		\param tenantId	Empty when the change may concern other organizations too.
	*/
	sdl::V1_0::imtbase::CDocumentOperationStatus SendOrganizationChange(const ::imtgql::CGqlRequest& gqlRequest, const QByteArray& tenantId, QString& errorMessage) const;

private:
	I_REF(imtauth::ITenantManager, m_tenantManagerCompPtr);
};


} // namespace imtauthgql
