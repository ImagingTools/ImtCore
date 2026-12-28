import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtguigql 1.0
import imtauthgui 1.0
import imtbaseCommandsSdl 1.0

CommandsController {
	id: root;
	
	property string permissionPath: ""
	function getCommands(){
		commandsRequest.send()
	}
	
	function getHeaders(){
		return {};
	}
	
	// The server gives only the commands the permissions allow, the view unlocks and locks its fields
	property Connections accessConnections: Connections {
		target: AuthorizationController
		function onAccessChanged(){
			root.__updateAccess()
		}
		function onOrganizationAccessChanged(){
			root.__updateAccess()
		}
	}

	function __updateAccess(){
		if (root.view && root.view.updateAccess){
			root.view.updateAccess()
		}
	}

	property GqlSdlRequestSender commandsRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtbaseCommandsSdlCommandIds.s_getCommands;
		inputObjectComp: Component {
			GetCommandsInput {
				m_typeId: root.typeId;
			}
		}
		
		sdlObjectComp: Component {
			GuiElementContainer {
				onFinished: {
					root.commands = this
					root.commandsReceived(root.typeId, this);
				}
			}
		}
		
		function getHeaders(){
			return root.getHeaders();
		}
	}
}

