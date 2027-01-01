// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtintegrationgql/CExternalServiceControllerComp.h>


// ACF includes
#include <iqt/iqt.h>

// ImtCore includes
#include <imtauth/imtauth.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/IGqlContext.h>
#include <imtservergql/imtservergql.h>
#include <GeneratedFiles/imtintegrationsdl/SDL/1.0/CPP/ExternalServices.h>


namespace imtintegrationgql
{


namespace
{


typedef imtintegration::IExternalServiceRegistry Registry;


QByteArray GetErrorId(Registry::SaveResult result)
{
	switch (result){
	case Registry::SR_OK:
		return QByteArray();
	case Registry::SR_UNKNOWN_SERVICE:
		return QByteArrayLiteral("unknownService");
	case Registry::SR_UNKNOWN_CATEGORY:
		return QByteArrayLiteral("unknownCategory");
	case Registry::SR_INVALID_NAME:
		return QByteArrayLiteral("invalidName");
	case Registry::SR_NAME_EXISTS:
		return QByteArrayLiteral("nameExists");
	case Registry::SR_TOO_MANY_SERVICES:
		return QByteArrayLiteral("tooManyServices");
	case Registry::SR_INVALID_WORK_MODE:
		return QByteArrayLiteral("invalidWorkMode");
	case Registry::SR_INVALID_ENDPOINT:
		return QByteArrayLiteral("invalidEndpoint");
	case Registry::SR_INVALID_MODEL:
		return QByteArrayLiteral("invalidModel");
	case Registry::SR_INVALID_API_KEY:
		return QByteArrayLiteral("invalidApiKey");
	case Registry::SR_API_KEY_NEEDED:
		return QByteArrayLiteral("apiKeyNeeded");
	case Registry::SR_STORAGE_ERROR:
		break;
	}

	return QByteArrayLiteral("storageError");
}


QByteArray GetResultId(Registry::CheckResult result)
{
	switch (result){
	case Registry::CR_CONNECTED:
		return QByteArrayLiteral("connected");
	case Registry::CR_NOT_SUPPORTED:
		return QByteArrayLiteral("notSupported");
	case Registry::CR_INVALID_ENDPOINT:
		return QByteArrayLiteral("invalidEndpoint");
	case Registry::CR_API_KEY_NEEDED:
		return QByteArrayLiteral("apiKeyNeeded");
	case Registry::CR_API_KEY_REFUSED:
		return QByteArrayLiteral("apiKeyRefused");
	case Registry::CR_BUSY:
		return QByteArrayLiteral("busy");
	case Registry::CR_UNREACHABLE:
		break;
	}

	return QByteArrayLiteral("unreachable");
}


template <typename Payload>
Payload CreateChangedPayload(Registry::SaveResult result, const QByteArray& serviceId)
{
	Payload retVal;
	retVal.success = (result == Registry::SR_OK);
	retVal.errorId = GetErrorId(result);
	retVal.id = serviceId;

	return retVal;
}


} // anonymous namespace


// protected methods

// reimplemented (sdl::V1_0::imtintegration::CExternalServicesGqlHandlerCompBase)

sdl::V1_0::imtintegration::CExternalServicesPayload CExternalServiceControllerComp::OnExternalServicesGet(
			const sdl::V1_0::imtintegration::CExternalServicesGetGqlRequest& externalServicesGetRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtintegration::CExternalServicesPayload response;

	const QByteArray tenantId = CheckAccess(gqlRequest, *m_viewPermissionAttrPtr, errorMessage);
	if (tenantId.isEmpty()){
		return response;
	}

	Registry::Services services;
	if (!m_registryCompPtr->GetServices(tenantId, services)){
		errorMessage = QStringLiteral("The external services could not be read");

		return response;
	}

	QList<sdl::V1_0::imtintegration::CExternalServiceCategory> categoryItems;
	const imtintegration::IExternalServiceCatalog::Categories categories = m_registryCompPtr->GetCategories();
	for (const imtintegration::IExternalServiceCatalog::Category& category: categories){
		sdl::V1_0::imtintegration::CExternalServiceCategory item;
		item.id = category.id;
		item.name = Translate(category.name, gqlRequest);
		item.isModelCategory = category.isModelCategory;
		item.workModes.Emplace().FromList(m_registryCompPtr->GetCustomWorkModes(category.id));
		categoryItems.append(item);
	}

	const sdl::V1_0::imtintegration::ExternalServicesGetRequestArguments arguments = externalServicesGetRequest.GetRequestedArguments();
	const bool isOnlyEnabled = arguments.input && arguments.input->onlyEnabled && *arguments.input->onlyEnabled;

	QList<sdl::V1_0::imtintegration::CExternalServiceData> serviceItems;
	for (const Registry::Service& service: services){
		if (isOnlyEnabled && !service.isEnabled){
			continue;
		}

		sdl::V1_0::imtintegration::CExternalServiceData item;
		item.id = service.description.id;
		item.name = service.description.name;
		item.description = Translate(service.description.description, gqlRequest);
		item.categoryId = service.description.categoryId;
		item.website = service.description.website;
		item.workModes.Emplace().FromList(service.description.workModes);
		item.workMode = service.workMode;
		item.isCustom = service.isCustom;
		item.isEnabled = service.isEnabled;
		item.isDefault = service.isDefault;
		item.isModelService = !service.description.presetId.isEmpty();
		item.isEndpointEditable = service.description.isEndpointEditable;
		item.endpoint = service.endpoint;
		item.modelId = service.model;
		item.hasApiKey = service.hasApiKey;
		item.credentialHint = Translate(service.description.credentialHint, gqlRequest);
		item.updatedAt = service.updatedAt.isValid() ? service.updatedAt.toString(Qt::ISODate) : QString();
		serviceItems.append(item);
	}

	response.categories.Emplace().FromList(categoryItems);
	response.services.Emplace().FromList(serviceItems);

	return response;
}


sdl::V1_0::imtintegration::CExternalServiceChangedPayload CExternalServiceControllerComp::OnExternalServiceSave(
			const sdl::V1_0::imtintegration::CExternalServiceSaveGqlRequest& externalServiceSaveRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	typedef sdl::V1_0::imtintegration::CExternalServiceChangedPayload Payload;

	const QByteArray tenantId = CheckAccess(gqlRequest, *m_editPermissionAttrPtr, errorMessage);
	if (tenantId.isEmpty()){
		return Payload();
	}

	const sdl::V1_0::imtintegration::ExternalServiceSaveRequestArguments arguments = externalServiceSaveRequest.GetRequestedArguments();
	if (!arguments.input){
		errorMessage = QStringLiteral("The settings are missing");

		return Payload();
	}

	const QByteArray apiKeyChangeId = arguments.input->apiKeyChange ? *arguments.input->apiKeyChange : QByteArray();
	Registry::ApiKeyChange apiKeyChange = Registry::AKC_KEEP;
	if (apiKeyChangeId == "set"){
		apiKeyChange = Registry::AKC_SET;
	}
	else if (apiKeyChangeId == "clear"){
		apiKeyChange = Registry::AKC_CLEAR;
	}
	else if (!apiKeyChangeId.isEmpty() && (apiKeyChangeId != "keep")){
		errorMessage = QStringLiteral("Invalid change of the API key");

		return Payload();
	}

	const QByteArray apiKey = arguments.input->apiKey ? arguments.input->apiKey->trimmed().toUtf8() : QByteArray();
	QByteArray serviceId;
	const Registry::SaveResult result = m_registryCompPtr->SaveService(tenantId, ReadService(*arguments.input), apiKeyChange, apiKey, serviceId);

	return CreateChangedPayload<Payload>(result, serviceId);
}


sdl::V1_0::imtintegration::CExternalServiceChangedPayload CExternalServiceControllerComp::OnExternalServiceRemove(
			const sdl::V1_0::imtintegration::CExternalServiceRemoveGqlRequest& externalServiceRemoveRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	typedef sdl::V1_0::imtintegration::CExternalServiceChangedPayload Payload;

	const QByteArray tenantId = CheckAccess(gqlRequest, *m_editPermissionAttrPtr, errorMessage);
	if (tenantId.isEmpty()){
		return Payload();
	}

	const sdl::V1_0::imtintegration::ExternalServiceRemoveRequestArguments arguments = externalServiceRemoveRequest.GetRequestedArguments();
	const QByteArray serviceId = (arguments.input && arguments.input->id) ? *arguments.input->id : QByteArray();

	return CreateChangedPayload<Payload>(m_registryCompPtr->RemoveService(tenantId, serviceId), serviceId);
}


sdl::V1_0::imtintegration::CExternalServiceCheckPayload CExternalServiceControllerComp::OnExternalServiceCheck(
			const sdl::V1_0::imtintegration::CExternalServiceCheckGqlRequest& externalServiceCheckRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtintegration::CExternalServiceCheckPayload response;

	// The check sends a request of the server, so it needs the same permission as a change.
	const QByteArray tenantId = CheckAccess(gqlRequest, *m_editPermissionAttrPtr, errorMessage);
	if (tenantId.isEmpty()){
		return response;
	}

	const sdl::V1_0::imtintegration::ExternalServiceCheckRequestArguments arguments = externalServiceCheckRequest.GetRequestedArguments();
	if (!arguments.input){
		errorMessage = QStringLiteral("The settings are missing");

		return response;
	}

	const QByteArray apiKey = arguments.input->apiKey ? arguments.input->apiKey->trimmed().toUtf8() : QByteArray();
	QStringList models;
	response.resultId = GetResultId(m_registryCompPtr->CheckConnection(tenantId, ReadService(*arguments.input), apiKey, models));
	response.models.Emplace().FromList(models);

	return response;
}


// private methods

QByteArray CExternalServiceControllerComp::CheckAccess(const ::imtgql::CGqlRequest& gqlRequest, const QByteArray& permission, QString& errorMessage) const
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const imtauth::IUserInfo* userInfoPtr = (gqlContextPtr != nullptr) ? gqlContextPtr->GetUserInfo() : nullptr;
	if (userInfoPtr == nullptr){
		errorMessage = QStringLiteral("The request has no authenticated user");

		return QByteArray();
	}

	const QByteArray tenantId = gqlContextPtr->GetTenantId();
	if (tenantId.isEmpty()){
		errorMessage = QStringLiteral("The external services are configured inside an organization");

		return QByteArray();
	}

	if (!userInfoPtr->IsAdmin() && !imtauth::HasPermission(imtservergql::GetUserPermissions(*gqlContextPtr), permission)){
		errorMessage = QStringLiteral("Invalid permissions for the external services");
		SendWarningMessage(0, QStringLiteral("Command '%1' refused: the user does not hold '%2'").arg(QString::fromUtf8(gqlRequest.GetCommandId()), QString::fromUtf8(permission)), "ExternalServiceController");

		return QByteArray();
	}

	return tenantId;
}


QString CExternalServiceControllerComp::Translate(const QString& text, const ::imtgql::CGqlRequest& gqlRequest) const
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (!m_translationManagerCompPtr.IsValid() || (gqlContextPtr == nullptr) || text.isEmpty()){
		return text;
	}

	return iqt::GetTranslation(m_translationManagerCompPtr.GetPtr(), text.toUtf8(), gqlContextPtr->GetLanguageId(), "Attribute");
}


imtintegration::IExternalServiceRegistry::Service CExternalServiceControllerComp::ReadService(const sdl::V1_0::imtintegration::CExternalServiceInput& input)
{
	Registry::Service retVal;
	retVal.description.id = input.id ? *input.id : QByteArray();
	retVal.description.name = input.name ? input.name->trimmed() : QString();
	retVal.description.categoryId = input.categoryId ? *input.categoryId : QByteArray();
	retVal.workMode = input.workMode ? *input.workMode : QByteArray();
	retVal.isEnabled = input.isEnabled && *input.isEnabled;
	retVal.isDefault = input.isDefault && *input.isDefault;
	retVal.endpoint = input.endpoint ? input.endpoint->trimmed() : QString();
	retVal.model = input.modelId ? input.modelId->trimmed() : QString();

	return retVal;
}


} // namespace imtintegrationgql


