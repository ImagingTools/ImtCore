// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtguigql 1.0
import imtauthgui 1.0
import imtintegrationExternalServicesSdl 1.0

/**
	ExternalServicesProvider

	The external services of the organization (imtintegrationgql::CExternalServiceControllerComp) as plain objects.
	Also for pages that only offer the configured services for a choice: set onlyEnabled and use servicesOf().

	The organization is the one of the session; the services are read again when it changes.
	An API key is only sent, never received.
*/
Item {
	id: provider

	property string tenantId: AuthorizationController.currentTenantId
	property bool onlyEnabled: false

	// [{id, name, isModelCategory, workModes}]; workModes of a service the organization adds
	property var categories: []

	// [{id, name, description, categoryId, website, workModes, workMode, isCustom, isEnabled, isDefault,
	//   isModelService, isEndpointEditable, endpoint, model, hasApiKey, credentialHint}]
	property var services: []
	property bool loading: false
	property bool saving: false
	property bool checking: false
	property string errorText: ""

	signal loaded()
	signal saved(string serviceId)
	signal removed(string serviceId)
	signal saveFailed(string errorText)
	signal checked(string resultId, var models)

	visible: false

	Component.onCompleted: {
		provider.load()
	}

	onTenantIdChanged: {
		provider.services = []
		provider.load()
	}

	function load(){
		provider.loading = true
		provider.errorText = ""
		servicesInput.m_onlyEnabled = provider.onlyEnabled
		servicesRequest.send(servicesInput)
	}

	function save(service){
		if (!provider.saving){
			provider.saving = true
			saveRequest.send(provider.fillInput(service))
		}
	}

	function remove(serviceId){
		if (!provider.saving){
			provider.saving = true
			removeInput.m_id = serviceId
			removeRequest.send(removeInput)
		}
	}

	function check(service){
		if (!provider.checking){
			provider.checking = true
			checkRequest.send(provider.fillInput(service))
		}
	}

	function findService(serviceId){
		for (let i = 0; i < provider.services.length; i++){
			if (provider.services[i].id === serviceId){
				return provider.services[i]
			}
		}

		return null
	}

	function servicesOf(categoryId){
		return provider.services.filter(function(service){
			return service.categoryId === categoryId
		})
	}

	// The service to propose first: the one chosen by the organization, otherwise the first one in use
	function defaultServiceOf(categoryId){
		let services = provider.servicesOf(categoryId).filter(function(service){
			return service.isEnabled
		})
		for (let i = 0; i < services.length; i++){
			if (services[i].isDefault){
				return services[i]
			}
		}

		return services.length > 0 ? services[0] : null
	}

	function saveErrorText(errorId){
		switch (errorId){
		case "unknownService":
			return qsTr("This service does not exist anymore.")
		case "invalidName":
			return qsTr("Enter a name of at most 60 characters.")
		case "nameExists":
			return qsTr("There is already a service with this name.")
		case "tooManyServices":
			return qsTr("The organization has too many own services. Remove one first.")
		case "invalidWorkMode":
			return qsTr("The service cannot be used in this way.")
		case "invalidEndpoint":
			return qsTr("Enter a public address that begins with https://")
		case "invalidModel":
			return qsTr("Choose a model.")
		case "invalidApiKey":
			return qsTr("The API key is not valid. Copy it again without spaces.")
		case "apiKeyNeeded":
			return qsTr("Enter the API key. Without it the server cannot call the service.")
		}

		return qsTr("The settings could not be saved.")
	}

	function fillInput(service){
		serviceInput.m_id = service.id
		serviceInput.m_name = service.name
		serviceInput.m_categoryId = service.categoryId
		serviceInput.m_workMode = service.workMode
		serviceInput.m_isEnabled = service.isEnabled
		serviceInput.m_isDefault = service.isDefault
		serviceInput.m_endpoint = service.endpoint
		serviceInput.m_modelId = service.model
		serviceInput.m_apiKeyChange = service.apiKeyChange
		serviceInput.m_apiKey = service.apiKey

		return serviceInput
	}

	function readPayload(payload){
		let categories = []
		for (let i = 0; payload.m_categories && i < payload.m_categories.count; i++){
			let category = payload.m_categories.get(i).item
			categories.push({"id": category.m_id, "name": category.m_name, "isModelCategory": category.m_isModelCategory, "workModes": category.m_workModes ? category.m_workModes : []})
		}

		let services = []
		for (let i = 0; payload.m_services && i < payload.m_services.count; i++){
			let service = payload.m_services.get(i).item
			services.push({
				"id": service.m_id,
				"name": service.m_name,
				"description": service.m_description,
				"categoryId": service.m_categoryId,
				"website": service.m_website,
				"workModes": service.m_workModes ? service.m_workModes : [],
				"workMode": service.m_workMode,
				"isCustom": service.m_isCustom,
				"isEnabled": service.m_isEnabled,
				"isDefault": service.m_isDefault,
				"isModelService": service.m_isModelService,
				"isEndpointEditable": service.m_isEndpointEditable,
				"endpoint": service.m_endpoint,
				"model": service.m_modelId,
				"hasApiKey": service.m_hasApiKey,
				"credentialHint": service.m_credentialHint
			})
		}

		provider.categories = categories
		provider.services = services
		provider.loading = false
		provider.loaded()
	}

	ExternalServicesInput {
		id: servicesInput
	}

	ExternalServiceInput {
		id: serviceInput
	}

	ExternalServiceIdInput {
		id: removeInput
	}

	GqlSdlRequestSender {
		id: servicesRequest

		gqlCommandId: "ExternalServicesGet"
		dropOutdatedResponses: true

		sdlObjectComp: Component {
			ExternalServicesPayload {
				id: servicesPayload

				onFinished: {
					provider.readPayload(servicesPayload)
				}
			}
		}

		onFinished: {
			if (status < 0){
				provider.loading = false
				provider.errorText = provider.tenantId === ""
							? qsTr("Choose an organization first. Every organization has its own services.")
							: qsTr("The external services could not be read.")
			}
		}
	}

	GqlSdlRequestSender {
		id: saveRequest

		requestType: 1
		gqlCommandId: "ExternalServiceSave"

		sdlObjectComp: Component {
			ExternalServiceChangedPayload {
				id: savedPayload

				onFinished: {
					provider.saving = false
					if (savedPayload.m_success){
						provider.saved(savedPayload.m_id)
					}
					else{
						provider.saveFailed(provider.saveErrorText(savedPayload.m_errorId))
					}
				}
			}
		}

		onFinished: {
			if (status < 0){
				provider.saving = false
				provider.saveFailed(provider.saveErrorText(""))
			}
		}
	}

	GqlSdlRequestSender {
		id: removeRequest

		requestType: 1
		gqlCommandId: "ExternalServiceRemove"

		sdlObjectComp: Component {
			ExternalServiceChangedPayload {
				id: removedPayload

				onFinished: {
					provider.saving = false
					if (removedPayload.m_success){
						provider.removed(removedPayload.m_id)
					}
					else{
						provider.saveFailed(provider.saveErrorText(removedPayload.m_errorId))
					}
				}
			}
		}

		onFinished: {
			if (status < 0){
				provider.saving = false
				provider.saveFailed(provider.saveErrorText(""))
			}
		}
	}

	GqlSdlRequestSender {
		id: checkRequest

		requestType: 1
		gqlCommandId: "ExternalServiceCheck"

		sdlObjectComp: Component {
			ExternalServiceCheckPayload {
				id: checkPayload

				onFinished: {
					provider.checking = false
					provider.checked(checkPayload.m_resultId, checkPayload.m_models ? checkPayload.m_models : [])
				}
			}
		}

		onFinished: {
			if (status < 0){
				provider.checking = false
				provider.checked("", [])
			}
		}
	}
}


