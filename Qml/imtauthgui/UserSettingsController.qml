import QtQuick 2.0
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtguigql 1.0
import imtgui 1.0
import imtbaseSettingsSdl 1.0
import imtbaseImtBaseTypesSdl 1.0

ParamsSetController {
	id: root

	property string permissionPath: ""
	signal settingsReceived()
	signal settingsReceiveFailed()
	signal settingsSaved()
	signal settingsSaveFailed()
	
	// The callback is called when the settings are applied, or when the request failed
	function getSettings(callback){
		root.__startedCallback = callback ? callback : null
		let requestId = getSettingsQuery.send()
		// Still there unless the request has failed at once
		if (root.__startedCallback){
			root.__callbacks.push({"requestId": requestId, "callback": root.__startedCallback})
			root.__startedCallback = null
		}
	}

	// Requests may overlap, e.g. at a sign-in while the permissions change: every caller gets its answer
	property var __callbacks: []
	property var __startedCallback: null

	function __finishRequest(requestId){
		if (root.__startedCallback){
			let startedCallback = root.__startedCallback
			root.__startedCallback = null
			startedCallback()

			return
		}

		// The settings of an answer are good for the requests before it too
		let index = root.__callbacks.findIndex(function(entry){ return entry.requestId === requestId })
		let entries = root.__callbacks.splice(0, index >= 0 ? index + 1 : 0)
		for (let i = 0; i < entries.length; i++){
			entries[i].callback()
		}
	}
	
	function saveParam(){
		setSettingsQuery.send()
	}
	
	// The model is changed when the server saved the settings; callback(ok, errorMessage) is optional
	function saveParamData(json, changedIds, callback){
		root.saveSettingsDataQuery.settingsJson = json
		root.saveSettingsDataQuery.callback = callback ? callback : null
		root.saveSettingsDataQuery.errorMessage = ""
		
		root.saveSettingsDataInput.m_userId = AuthorizationController.getUserId()
		root.saveSettingsDataInput.m_settings = json
		root.saveSettingsDataQuery.send(root.saveSettingsDataInput)
	}
	
	function finishSaveParamData(ok, errorMessage){
		let callback = root.saveSettingsDataQuery.callback
		root.saveSettingsDataQuery.callback = null
		
		if (ok){
			root.createParamFromJson(root.saveSettingsDataQuery.settingsJson, true)
			root.settingsSaved()
			root.paramModelCreated()
		}
		else{
			root.settingsSaveFailed()
		}
		
		if (callback){
			callback(ok, ok ? "" : (errorMessage !== "" ? errorMessage : qsTr("Unable to save the settings")))
		}
		
		if (!ok){
			root.getSettings()
		}
	}

	property GqlSdlRequestSender getSettingsQuery: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtbaseSettingsSdlCommandIds.s_getSettings

		onFinished: {
			root.__finishRequest(getSettingsQuery.responseRequestId)
		}
		inputObjectComp: Component {
			GetSettingsInput {
				m_userId: AuthorizationController.getUserId()
			}
		}

		sdlObjectComp: Component {
			ParamsSet {
				onFinished: {
					root.createParamFromJson(this.toJson())
					root.settingsReceived()
				}
			}
		}
	}
	
	property GqlSdlRequestSender setSettingsQuery: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		// The settings are saved in the background
		reportMissingAnswer: false
		gqlCommandId: ImtbaseSettingsSdlCommandIds.s_setSettings
		inputObjectComp: Component {
			SetSettingsInput {
				m_userId: AuthorizationController.getUserId()
				m_settings: root.paramModel.toJson()
			}
		}

		sdlObjectComp: Component {
			SetSettingsPayload {
				onFinished: {
					if (m_ok){
						root.settingsSaved()
						root.paramModelCreated()
					}
					else{
						root.settingsSaveFailed()
					}
				}
			}
		}
	}
	
	property SetSettingsInput saveSettingsDataInput: SetSettingsInput {}
	
	property GqlSdlRequestSender saveSettingsDataQuery: GqlSdlRequestSender {
		property var callback: null
		// not 'json': that is the answer of the request
		property string settingsJson: ""
		property string errorMessage: ""
		
		permissionPath: root.permissionPath
		requestType: 1
		// The settings are saved in the background
		reportMissingAnswer: false
		gqlCommandId: ImtbaseSettingsSdlCommandIds.s_setSettings
		
		sdlObjectComp: Component {
			SetSettingsPayload {
				onFinished: {
					root.finishSaveParamData(m_ok, "")
				}
			}
		}
		
		// The message goes to the callback, it is not shown here
		function onError(message, type){
			root.saveSettingsDataQuery.errorMessage = message
			root.saveSettingsDataQuery.finished(-1)
		}
		
		onFinished: {
			if (status < 0){
				root.finishSaveParamData(false, root.saveSettingsDataQuery.errorMessage)
			}
		}
	}
}
