import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtbaseImtBaseTypesSdl 1.0

QtObject {
	id: root

	property ParamsSet paramsSet: ParamsSet {}
	property ParamsSetController paramsSetController: ParamsSetController {
		paramModel: root.paramsSet
	}
	
	property var supportedParamEditors: ({})
	// Types whose editor draws its own groups and frames; the others are rows of the card of their set
	property var framedParamEditors: ({})
	// Components shown below the parameters of a settings page, key is the ID of the page parameter
	property var pageExtensionComps: ({})
	property var registeredControllers: ({})
	
	property Component textParamEditorComp: Component { TextParamEditor {} }
	property Component textViewParamEditorComp: Component { TextParamView {} }
	property Component urlParamEditorComp: Component { UrlParamEditor {} }
	property Component databaseAccessSettingsEditorComp: Component { DatabaseAccessSettingsEditor {} }
	property Component fileNameParamEditorComp: Component { FileNameParamEditor {}}
	property Component schedulerParamEditorComp: Component { SchedulerParamEditor {}}
	property Component selectionParamEditorComp: Component { SelectionParamEditor {}}
	property Component paramsSetEditorComp: Component {ComposedParamsGui {}}
	property Component passwordParamEditorComp: Component {PasswordParamEditor {}}
	property Component secretParamEditorComp: Component { SecretParamEditor {}}
	property Component integerParamEditorComp: Component { IntegerParamEditor {}}
	property Component doubleParamEditorComp: Component { DoubleParamEditor {}}
	property Component constrainedDoubleParamEditorComp: Component { ConstrainedDoubleParamEditor{}}
	property Component constrainedIntegerParamEditorComp: Component { ConstrainedIntegerParamEditor {}}
	property Component enableableParamEditorComp: Component { EnableableParamEditor {}}
	property Component serverConnectionParamEditorComp: Component { ServerConnectionParamEditor {}}

	Component.onCompleted: {
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_textParam, textParamEditorComp)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_idParam, textParamEditorComp)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_urlParam, urlParamEditorComp)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_databaseAccessSettings, databaseAccessSettingsEditorComp, true)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_paramsSet, paramsSetEditorComp)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_fileNameParam, fileNameParamEditorComp)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_schedulerParam, schedulerParamEditorComp, true)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_selectionParam, selectionParamEditorComp)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_textView, textViewParamEditorComp)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_passwordParam, passwordParamEditorComp)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_secretParam, secretParamEditorComp)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_integerParam, integerParamEditorComp)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_doubleParam, doubleParamEditorComp)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_constrainedDoubleParam, constrainedDoubleParamEditorComp)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_constrainedIntegerParam, constrainedIntegerParamEditorComp)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_enableableParam, enableableParamEditorComp)
		registerParamEditor(ParamTypeIdsTypeMetaInfo.s_serverConnectionParam, serverConnectionParamEditorComp, true)
	}
	
	function addParamsSet(id, name, paramsSet){
		if (!paramsSetController){
			return false
		}
		
		if (!paramsSet){
			return false
		}

		paramsSetController.addParam(ParamTypeIdsTypeMetaInfo.s_paramsSet, id, name, "", paramsSet.toJson())

		return true
	}
	
	// isFramed: the editor draws its own groups and frames, like DatabaseAccessSettingsEditor
	function registerParamEditor(typeId, paramEditorComp, isFramed){
		if (typeId in supportedParamEditors){
			return false
		}
		
		supportedParamEditors[typeId] = paramEditorComp
		if (isFramed === true){
			framedParamEditors[typeId] = true
		}
		
		return true
	}
	
	// Set the editor of the type, also in place of the registered one: e.g. the host of an embedded configurator gives
	// an editor that fits it. Set before the parameters are shown (the pages take the editors as they are created)
	function setParamEditor(typeId, paramEditorComp, isFramed){
		supportedParamEditors[typeId] = paramEditorComp
		if (isFramed === true){
			framedParamEditors[typeId] = true
		}
		else{
			delete framedParamEditors[typeId]
		}
	}

	function isFramedParamEditor(typeId){
		return typeId in framedParamEditors
	}
	
	function getParamEditor(typeId){
		return supportedParamEditors[typeId]
	}
	
	// Register a component shown below the parameters of the settings page with the given ID,
	// or, with the ID "<page>/<group>", as the last rows of a group of that page.
	// The loaded page extension gets the JSON data of the page parameters in the property 'pageData' (if declared).
	function registerPageExtension(pageId, pageExtensionComp){
		let pageExtensions = {}
		for (let id in pageExtensionComps){
			pageExtensions[id] = pageExtensionComps[id]
		}
		pageExtensions[pageId] = pageExtensionComp
		
		// Assigned as new object to update the bindings of the pages
		pageExtensionComps = pageExtensions
	}
	
	function getPageExtension(pageId){
		return pageExtensionComps[pageId] || null
	}
	
	// A registered ID is replaced in its place
	function registerParamsSetController(id, name, controller){
		let paramsSetInfo = paramsSetInfoComp.createObject(root)
		
		paramsSetInfo.m_paramId = id
		paramsSetInfo.m_paramName = name
		paramsSetInfo.m_controller = controller
		
		if (registeredControllers[id]){
			registeredControllers[id].destroy()
		}
		
		registeredControllers[id] = paramsSetInfo
	}
	
	function unregisterParamsSetController(id){
		if (!registeredControllers[id]){
			return
		}
		
		registeredControllers[id].destroy()
		delete registeredControllers[id]
	}
	
	property Component paramsSetInfoComp: Component {
		QtObject {
			property string m_paramId
			property string m_paramName
			property var m_controller
		}
	}
	
	// keptData is optional: the JSON data of pages that keep their unsaved changes, key is the ID of the page
	function createRepresentation(keptData){
		paramsSetController.clearParamsSet()
		
		for (let key in registeredControllers){
			let paramsSetInfo = registeredControllers[key]
			if (!paramsSetInfo){
				continue
			}
			
			if (keptData && (key in keptData)){
				paramsSetController.addParam(ParamTypeIdsTypeMetaInfo.s_paramsSet, paramsSetInfo.m_paramId, paramsSetInfo.m_paramName, "", keptData[key])
			}
			else if (!addParamsSet(paramsSetInfo.m_paramId, paramsSetInfo.m_paramName, paramsSetInfo.m_controller.getParam())){
				console.error("Unable to add params set to settings: ", paramsSetInfo.m_paramId, paramsSetInfo.m_paramName)
			}
		}
		
		return paramsSet
	}
	
	// callback(ok, errorMessage) is optional and called only if true is returned. A controller with saveParamData() applies the data when the server confirmed it
	function saveParam(paramId, changedIds, callback){
		if (registeredControllers[paramId]){
			let controller = registeredControllers[paramId].m_controller
			let parameter = paramsSetController.getParameterById(paramId)
			
			if (typeof controller.saveParamData === "function"){
				controller.saveParamData(parameter.m_data, changedIds, callback)
				
				return true
			}
			
			if (controller.createParamFromJson(parameter.m_data, true)){
				controller.saveParam()
			}
			else{
				console.error("Unable to create param from json. Param-ID: ", paramId)
				return false
			}
			
			if (callback){
				callback(true, "")
			}
			
			return true
		}
		
		return false
	}
}

