import QtQuick 2.0
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtbaseImtBaseTypesSdl 1.0
import imtappApplicationSdl 1.0

ParamsSetController {
	id: root;
	
	paramModel: ParamsSet {}
	
	property Component serverLogProvider: Component {
		ServerLogProvider {}
	}
	
	property string serverName
	property string serverVersion

	Component.onCompleted: {
		createRepresentation(null)
	}

	// dependencyList (ServiceInfo list of GetApplicationInfo) is deliberately not stored in a property:
	// it belongs to a singleton, and a property holding it would emit a change when that singleton dies
	function setServerInfo(name, version, dependencyList){
		root.serverName = name
		root.serverVersion = version
		createRepresentation(dependencyList)
	}

	// Tree of the server and its dependencies, m_version holds the formatted version, see ServiceDependencyView
	property ServiceInfo serviceTree: ServiceInfo {}

	// "1.0.11563 - Beta Version (03.11.2026 14:25)", buildTime is an ISO date in UTC
	function formatVersion(version, versionKind, buildTime){
		let text = version ? String(version) : ""
		if (versionKind){
			text = text === "" ? String(versionKind) : text + " - " + String(versionKind)
		}
		if (buildTime){
			let buildTimeText = Qt.formatDateTime(new Date(String(buildTime)), "dd.MM.yyyy hh:mm")
			text = text === "" ? buildTimeText : text + " (" + buildTimeText + ")"
		}
	
		return text
	}
	
	// Copies the dependencies into the tree node, with the version already formatted
	function addDependencies(node, dependencyList){
		node.emplaceDependencies()

		for (let i = 0; i < dependencyList.getItemsCount(); ++i){
			let dependency = dependencyList.get(i).item
			if (!dependency){
				continue
			}

			let child = node.createDependenciesArrayElement()
			child.m_serviceId = dependency.m_serviceId ? String(dependency.m_serviceId) : ""
			child.m_status = dependency.m_status ? String(dependency.m_status) : ServiceStatusEnum.s_uNKNOWN
			child.m_credentialStatus = dependency.m_credentialStatus ? String(dependency.m_credentialStatus) : ServerCredentialStatusEnum.s_nOT_USED
			child.m_applicationName = dependency.m_applicationName ? String(dependency.m_applicationName) : ""
			child.m_version = formatVersion(dependency.m_version, dependency.m_versionKind, dependency.m_buildTime)
			child.m_logId = dependency.m_logId ? String(dependency.m_logId) : ""

			if (dependency.m_dependencies && dependency.m_dependencies.getItemsCount() > 0){
				addDependencies(child, dependency.m_dependencies)
			}

			node.m_dependencies.addElement(child)
		}
	}

	function createRepresentation(dependencyList){
		clearParamsSet()

		// The server is the root of the tree, so its version is shown once, a server without dependencies is a single row
		if (root.serverName !== "" || root.serverVersion !== ""){
			root.serviceTree.m_applicationName = root.serverName
			root.serviceTree.m_status = ServiceStatusEnum.s_cONNECTED
			root.serviceTree.m_version = root.serverVersion
			if (dependencyList && dependencyList.getItemsCount() > 0){
				addDependencies(root.serviceTree, dependencyList)
			}
			else{
				root.serviceTree.emplaceDependencies()
			}

			addParam("ServiceDependency", "Services", qsTr("Services"), "", root.serviceTree.toJson())
		}
	}
}
