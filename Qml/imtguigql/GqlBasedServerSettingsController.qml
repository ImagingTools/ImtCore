import QtQuick 2.0
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtguigql 1.0
import imtbaseServerSettingsSdl 1.0
import imtbaseImtBaseTypesSdl 1.0

// Settings of the server for all users: the parameters of the set are the sections of the server
ParamsSetController {
	id: root

	property string permissionPath: ""
	property bool available: false

	// The data of the sections as they were loaded, key is the ID of the section
	property var loadedSectionData: ({})
	// The sections still to be sent: [{"id": <section ID>, "data": <section JSON>}]
	property var pendingSections: []
	property var saveCallback: null
	// Increased by reset(): an answer to a request sent before it belongs to another session and is dropped
	property int loadGeneration: 0

	property Component enableableParamComp: Component {
		EnableableParam {}
	}

	// The callback is optional, it is called when the request is finished
	function load(callback){
		root.getServerSettingsQuery.callback = callback ? callback : null
		root.getServerSettingsQuery.generation = root.loadGeneration
		root.getServerSettingsQuery.send()
	}

	function reset(){
		root.loadGeneration++
		root.available = false
		root.loadedSectionData = {}
		root.pendingSections = []
		root.saveCallback = null
		root.clearParamsSet()
	}

	function applyLoadedSettings(json){
		root.createParamFromJson(json)
		root.rememberSectionData()
		root.available = true
	}

	function rememberSectionData(){
		let sectionData = {}
		if (root.paramsSet && root.paramsSet.hasParameters()){
			for (let i = 0; i < root.paramsSet.m_parameters.count; i++){
				let section = root.paramsSet.m_parameters.get(i).item
				sectionData[section.m_id] = section.m_data
			}
		}

		root.loadedSectionData = sectionData
	}

	// Only the changed sections are sent, one after another; then the model is read again from the server
	function saveParamData(json, changedIds, callback){
		let settings = root.paramFactoryComp.createObject(root)
		settings.createFromJson(json)

		let sections = []
		if (settings.hasParameters()){
			for (let i = 0; i < settings.m_parameters.count; i++){
				let section = settings.m_parameters.get(i).item
				if (root.loadedSectionData[section.m_id] !== section.m_data){
					sections.push({"id": section.m_id, "data": section.m_data})
				}
			}
		}

		settings.destroy()

		if (sections.length === 0){
			if (callback){
				callback(true, "")
			}

			return
		}

		root.pendingSections = sections
		root.saveCallback = callback ? callback : null

		if (root.isServerTokensEnabling(sections)){
			ModalDialogManager.showConfirmationDialog(qsTr("Server tokens"), qsTr("Servers that connect without a valid server token will be refused. Enable server tokens?"), function(result){
				if (result === Enums.yes){
					root.sendNextSection()
				}
				else{
					root.cancelSave()
				}
			})

			return
		}

		root.sendNextSection()
	}

	function isServerTokensEnabling(sections){
		for (let i = 0; i < sections.length; i++){
			if (sections[i].id === "ServerTokens"){
				return !root.isServerTokensEnabled(root.loadedSectionData["ServerTokens"]) && root.isServerTokensEnabled(sections[i].data)
			}
		}

		return false
	}

	function isServerTokensEnabled(sectionJson){
		if (!sectionJson){
			return false
		}

		let data = root.getSectionParamData(sectionJson, "ServerTokensEnabled")
		if (data === ""){
			return false
		}

		let enableableParam = root.enableableParamComp.createObject(root)
		enableableParam.createFromJson(data)
		let enabled = enableableParam.m_value === true
		enableableParam.destroy()

		return enabled
	}

	function getSectionParamData(sectionJson, paramId){
		let section = root.paramFactoryComp.createObject(root)
		section.createFromJson(sectionJson)

		let data = ""
		if (section.hasParameters()){
			for (let i = 0; i < section.m_parameters.count; i++){
				let parameter = section.m_parameters.get(i).item
				if (parameter.m_id === paramId){
					data = parameter.m_data
					break
				}
			}
		}

		section.destroy()

		return data
	}

	function sendNextSection(){
		if (root.pendingSections.length === 0){
			root.finishSave(true, "")
			return
		}

		let section = root.pendingSections[0]
		root.setServerSettingsInput.m_sectionId = section.id
		root.setServerSettingsInput.m_data = section.data
		root.setServerSettingsQuery.errorMessage = ""
		root.setServerSettingsQuery.send(root.setServerSettingsInput)
	}

	function continueSave(){
		root.pendingSections = root.pendingSections.slice(1)
		root.sendNextSection()
	}

	// Declined by the user: nothing is sent, the empty message tells it
	function cancelSave(){
		let callback = root.saveCallback
		root.saveCallback = null
		root.pendingSections = []

		if (callback){
			callback(false, "")
		}
	}

	// The settings are read again in both cases: the secrets do not stay here, and after a failure the sections saved before it are shown
	function finishSave(ok, errorMessage){
		let callback = root.saveCallback
		root.saveCallback = null
		root.pendingSections = []

		if (ok){
			root.load(function(){
				if (callback){
					callback(true, "")
				}
			})

			return
		}

		if (callback){
			callback(false, errorMessage !== "" ? errorMessage : qsTr("Unable to save the server settings"))
		}

		root.load()
	}

	function sendTestMail(recipient, callback){
		root.sendTestMailQuery.callback = callback ? callback : null
		root.sendTestMailQuery.errorMessage = ""
		root.sendTestMailInput.m_recipient = recipient
		root.sendTestMailQuery.send(root.sendTestMailInput)
	}

	function finishTestMail(ok, errorMessage){
		let callback = root.sendTestMailQuery.callback
		root.sendTestMailQuery.callback = null

		if (callback){
			callback(ok, ok ? "" : (errorMessage !== "" ? errorMessage : qsTr("Unable to send the test mail")))
		}
	}

	property GqlSdlRequestSender getServerSettingsQuery: GqlSdlRequestSender {
		property var callback: null
		property int generation: 0

		permissionPath: root.permissionPath
		gqlCommandId: ImtbaseServerSettingsSdlCommandIds.s_getServerSettings

		sdlObjectComp: Component {
			ParamsSet {
				onFinished: {
					if (root.getServerSettingsQuery.generation !== root.loadGeneration){
						return
					}

					root.applyLoadedSettings(this.toJson())
				}
			}
		}

		// Not shown: without the settings the server page is not offered
		function onError(message, type){
			console.warn("Unable to get the server settings:", message)
			root.getServerSettingsQuery.finished(-1)
		}

		onFinished: {
			if (root.getServerSettingsQuery.generation !== root.loadGeneration){
				root.getServerSettingsQuery.callback = null
				return
			}

			if (status < 0){
				root.reset()
			}

			let callback = root.getServerSettingsQuery.callback
			root.getServerSettingsQuery.callback = null
			if (callback){
				callback()
			}
		}
	}

	property SetServerSettingsInput setServerSettingsInput: SetServerSettingsInput {}

	property GqlSdlRequestSender setServerSettingsQuery: GqlSdlRequestSender {
		property string errorMessage: ""

		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtbaseServerSettingsSdlCommandIds.s_setServerSettings

		sdlObjectComp: Component {
			SetServerSettingsPayload {
				onFinished: {
					if (m_ok){
						root.continueSave()
					}
					else{
						root.finishSave(false, "")
					}
				}
			}
		}

		// The message goes to the callback, it is not shown here
		function onError(message, type){
			root.setServerSettingsQuery.errorMessage = message
			root.setServerSettingsQuery.finished(-1)
		}

		onFinished: {
			if (status < 0){
				root.finishSave(false, root.setServerSettingsQuery.errorMessage)
			}
		}
	}

	property SendTestMailInput sendTestMailInput: SendTestMailInput {}

	property GqlSdlRequestSender sendTestMailQuery: GqlSdlRequestSender {
		property var callback: null
		property string errorMessage: ""

		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtbaseServerSettingsSdlCommandIds.s_sendTestMail

		sdlObjectComp: Component {
			SendTestMailPayload {
				onFinished: {
					root.finishTestMail(m_ok, "")
				}
			}
		}

		// The message goes to the callback, it is not shown here
		function onError(message, type){
			root.sendTestMailQuery.errorMessage = message
			root.sendTestMailQuery.finished(-1)
		}

		onFinished: {
			if (status < 0){
				root.finishTestMail(false, root.sendTestMailQuery.errorMessage)
			}
		}
	}
}
