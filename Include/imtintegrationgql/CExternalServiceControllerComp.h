// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iqt/ITranslationManager.h>

// ImtCore includes
#include <imtintegration/IExternalServiceRegistry.h>
#include <GeneratedFiles/imtintegrationsdl/SDL/1.0/CPP/ExternalServices_fwd.h>


namespace imtintegrationgql
{


/**
	GraphQL controller of the external services, used by the page imtintegrationgui/ExternalServicesPage.

	The tenant is always the one of the authenticated request. Besides the command permissions of the composition
	the controller requires \c ViewPermission and \c EditPermission itself, so that a composition without command
	permissions does not open the settings to every user. An API key is never returned and never logged.

	\ingroup imtintegrationgql
*/
class CExternalServiceControllerComp: public sdl::V1_0::imtintegration::CExternalServicesGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtintegration::CExternalServicesGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CExternalServiceControllerComp);
		I_ASSIGN(m_registryCompPtr, "ServiceRegistry", "External services of the tenants", true, "ServiceRegistry");
		I_ASSIGN(m_translationManagerCompPtr, "TranslationManager", "Translation of the texts of the catalog", false, "TranslationManager");
		I_ASSIGN(m_viewPermissionAttrPtr, "ViewPermission", "Permission needed to see the services", true, "/ExternalServices/View");
		I_ASSIGN(m_editPermissionAttrPtr, "EditPermission", "Permission needed to change and check the services", true, "/ExternalServices/Edit");
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtintegration::CExternalServicesGqlHandlerCompBase)
	virtual sdl::V1_0::imtintegration::CExternalServicesPayload OnExternalServicesGet(
				const sdl::V1_0::imtintegration::CExternalServicesGetGqlRequest& externalServicesGetRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtintegration::CExternalServiceChangedPayload OnExternalServiceSave(
				const sdl::V1_0::imtintegration::CExternalServiceSaveGqlRequest& externalServiceSaveRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtintegration::CExternalServiceChangedPayload OnExternalServiceRemove(
				const sdl::V1_0::imtintegration::CExternalServiceRemoveGqlRequest& externalServiceRemoveRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtintegration::CExternalServiceCheckPayload OnExternalServiceCheck(
				const sdl::V1_0::imtintegration::CExternalServiceCheckGqlRequest& externalServiceCheckRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

private:
	/**
		Check that the caller is authenticated in a tenant and holds the permission.
		\return The tenant ID, empty if refused.
	*/
	QByteArray CheckAccess(const ::imtgql::CGqlRequest& gqlRequest, const QByteArray& permission, QString& errorMessage) const;

	/**
		Translate a text of the composition into the language of the request.
	*/
	QString Translate(const QString& text, const ::imtgql::CGqlRequest& gqlRequest) const;
	static imtintegration::IExternalServiceRegistry::Service ReadService(const sdl::V1_0::imtintegration::CExternalServiceInput& input);

	I_REF(imtintegration::IExternalServiceRegistry, m_registryCompPtr);
	I_REF(iqt::ITranslationManager, m_translationManagerCompPtr);
	I_ATTR(QByteArray, m_viewPermissionAttrPtr);
	I_ATTR(QByteArray, m_editPermissionAttrPtr);
};


} // namespace imtintegrationgql


