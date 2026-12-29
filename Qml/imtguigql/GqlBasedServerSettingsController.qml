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
	// Increased by reset(): an answer to a request of an earlier session is dropped
	property int sessionId: 0
	// The save in progress: {"sections": [{"id", "data"}], "callback"}; one save at a time
	property var saveState: null

	property Component enableableParamComp: Component {
		EnableableParam {}
	}

	// The callback is optional, it is called when the request is finished
	function load(callback){
		let sender = getServerSettingsSenderComp.createObject(root)
		sender.sessionId = root.sessionId
		sender.callback = callback ? callback : null

		if (sender.send() === ""){
			sender.destroy()
		}
	}

	function reset(){
		root.sessionId++
		root.available = false
		root.loadedSectionData = {}
		root.saveState = null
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
		if (root.saveState !== null){
			if (callback){
				callback(false, qsTr("The server settings are still being saved. Try again when it is finished"))
			}

			return
		}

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

		let state = {"sections": sections, "callback": callback ? callback : null}
		root.saveState = state

		if (root.isServerTokensEnabling(sections)){
			ModalDialogManager.showConfirmationDialog(qsTr("Server tokens"), qsTr("Servers that connect without a valid server token will be refused. Enable server tokens?"), function(result){
				if (state !== root.saveState){
					return
				}

				if (result === Enums.yes){
					root.sendNextSection(state)
				}
				else{
					root.cancelSave(state)
				}
			}, true)

			return
		}

		root.sendNextSection(state)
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

	function sendNextSection(state){
		if (state.sections.length === 0){
			root.finishSave(state, true, "")
			return
		}

		let section = state.sections[0]
		let sender = setServerSettingsSenderComp.createObject(root)
		sender.saveState = state
		sender.input.m_sectionId = section.id
		sender.input.m_data = section.data

		if (sender.send(sender.input) === ""){
			sender.destroy()
		}
	}

	// The answer to a section; an answer to a save that is no longer in progress (logout, another session) is dropped
	function finishSection(state, ok, errorMessage){
		if (state !== root.saveState){
			return
		}

		if (!ok){
			root.finishSave(state, false, errorMessage)
			return
		}

		state.sections = state.sections.slice(1)
		root.sendNextSection(state)
	}

	// Declined by the user: nothing is sent, the empty message tells it
	function cancelSave(state){
		root.saveState = null

		if (state.callback){
			state.callback(false, "")
		}
	}

	// The settings are read again in both cases: the secrets do not stay here, and after a failure the sections saved before it are shown
	function finishSave(state, ok, errorMessage){
		root.saveState = null

		if (ok){
			root.load(function(){
				if (state.callback){
					state.callback(true, "")
				}
			})

			return
		}

		if (state.callback){
			state.callback(false, errorMessage !== "" ? errorMessage : qsTr("Unable to save the server settings"))
		}

		root.load()
	}

	function sendTestMail(recipient, callback){
		let sender = sendTestMailSenderComp.createObject(root)
		sender.sessionId = root.sessionId
		sender.callback = callback ? callback : null
		sender.input.m_recipient = recipient

		if (sender.send(sender.input) === ""){
			sender.destroy()
		}
	}

	// Called once per request; an answer of an earlier session is dropped
	function finishTestMail(sender, ok, errorMessage){
		let callback = sender.callback
		sender.callback = null

		if (sender.sessionId !== root.sessionId || !callback){
			return
		}

		callback(ok, ok ? "" : (errorMessage !== "" ? errorMessage : qsTr("Unable to send the test mail")))
	}

	// Each request has its own sender, so a late answer is told from the answer of the next request
	property Component getServerSettingsSenderComp: Component {
		GqlSdlRequestSender {
			id: getServerSettingsSender

			property int sessionId: 0
			property var callback: null

			permissionPath: root.permissionPath
			gqlCommandId: ImtbaseServerSettingsSdlCommandIds.s_getServerSettings

			sdlObjectComp: Component {
				ParamsSet {
					onFinished: {
						if (getServerSettingsSender.sessionId === root.sessionId){
							root.applyLoadedSettings(this.toJson())
						}
					}
				}
			}

			// Not shown: without the settings the server page is not offered
			function onError(message, type){
				console.warn("Unable to get the server settings:", message)
				getServerSettingsSender.finished(-1)
			}

			onFinished: {
				let callback = getServerSettingsSender.callback
				getServerSettingsSender.callback = null

				if (getServerSettingsSender.sessionId === root.sessionId){
					if (status < 0){
						root.reset()
					}

					if (callback){
						callback()
					}
				}

				getServerSettingsSender.destroy()
			}
		}
	}

	property Component setServerSettingsSenderComp: Component {
		GqlSdlRequestSender {
			id: setServerSettingsSender

			property var saveState: null
			property string errorMessage: ""
			property SetServerSettingsInput input: SetServerSettingsInput {}

			permissionPath: root.permissionPath
			requestType: 1
			gqlCommandId: ImtbaseServerSettingsSdlCommandIds.s_setServerSettings

			sdlObjectComp: Component {
				SetServerSettingsPayload {
					onFinished: {
						root.finishSection(setServerSettingsSender.saveState, m_ok, "")
					}
				}
			}

			// The message goes to the callback, it is not shown here
			function onError(message, type){
				setServerSettingsSender.errorMessage = message
				setServerSettingsSender.finished(-1)
			}

			onFinished: {
				if (status < 0){
					root.finishSection(setServerSettingsSender.saveState, false, setServerSettingsSender.errorMessage)
				}

				setServerSettingsSender.destroy()
			}
		}
	}

	property Component sendTestMailSenderComp: Component {
		GqlSdlRequestSender {
			id: sendTestMailSender

			property int sessionId: 0
			property var callback: null
			property string errorMessage: ""
			property SendTestMailInput input: SendTestMailInput {}

			permissionPath: root.permissionPath
			requestType: 1
			gqlCommandId: ImtbaseServerSettingsSdlCommandIds.s_sendTestMail

			sdlObjectComp: Component {
				SendTestMailPayload {
					onFinished: {
						root.finishTestMail(sendTestMailSender, m_ok, "")
					}
				}
			}

			// The message goes to the callback, it is not shown here
			function onError(message, type){
				sendTestMailSender.errorMessage = message
				sendTestMailSender.finished(-1)
			}

			onFinished: {
				if (status < 0){
					root.finishTestMail(sendTestMailSender, false, sendTestMailSender.errorMessage)
				}

				sendTestMailSender.destroy()
			}
		}
	}
}
