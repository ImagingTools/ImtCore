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
		getSettingsQuery.callback = callback
		getSettingsQuery.send()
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
		property var callback: null

		permissionPath: root.permissionPath
		gqlCommandId: ImtbaseSettingsSdlCommandIds.s_getSettings

		onFinished: {
			if (callback){
				callback()
			}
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
