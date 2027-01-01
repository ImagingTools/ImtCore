import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtauthgui 1.0
import imtguigql 1.0
import imtdocgui 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtbaseImtBaseTypesSdl 1.0

Rectangle {
	id: thumbnailDecoratorContainer;
	
	anchors.fill: parent;
	
	color: Style.backgroundColor;
	
	property alias drawingContainer: drawingContainer_;
	property alias stackView: stackView_;
	property alias topPanel: topPanelLoader_.item;
	
	property int mainMargin: Style.mainWindowMargin !== undefined ? Style.mainWindowMargin : 0;
	property int pageMargin: Style.pageMargin !== undefined ? Style.pageMargin : 0;
	property int mainRadius: 0;
	
	property Item dialogManager: ModalDialogManager;
	
	property alias menuPanelRadius: menuPanel.radius;
	property alias loadPageByClick: pagesManager.loadByClick;
	property bool canRecoveryPassword: true;

	// Applications that decorate TopPanel themselves keep it; the ones that opt out
	// hand its duties to the navigation rail and get the whole height for content.
	readonly property bool topPanelVisible: Style.enableTopPanel !== undefined ? Style.enableTopPanel : true;

	property SettingsController settingsController: SettingsController {}

	// Password rules for the sign-up form, reached before any API client exists.
	GqlBasedPasswordPolicyProvider {
		id: passwordPolicyProvider;
	}
	
	Component.onCompleted: {
		Events.subscribeEvent("StartLoading", thumbnailDecoratorContainer.startLoading);
		Events.subscribeEvent("StopLoading", thumbnailDecoratorContainer.stopLoading);
		Events.subscribeEvent("ShowPreferencePage", thumbnailDecoratorContainer.showPreferencePage);
		Events.subscribeEvent("AssistantStateChanged", thumbnailDecoratorContainer.onAssistantStateChanged);
		Events.subscribeEvent("UpdatePreferencePage", thumbnailDecoratorContainer.updatePreferencePage);
		
		PopupManager.popupContainer = popupContainer;

		Events.sendEvent("AssistantStateRequested");
	}
	
	Component.onDestruction: {
		Events.unSubscribeEvent("StartLoading", thumbnailDecoratorContainer.startLoading);
		Events.unSubscribeEvent("StopLoading", thumbnailDecoratorContainer.stopLoading);
		
		Events.unSubscribeEvent("ShowPreferencePage", thumbnailDecoratorContainer.showPreferencePage);
		Events.unSubscribeEvent("AssistantStateChanged", thumbnailDecoratorContainer.onAssistantStateChanged);
		Events.unSubscribeEvent("UpdatePreferencePage", thumbnailDecoratorContainer.updatePreferencePage);
	}

	// State of the assistant of the application (imtassistgui AssistantCenter)
	function onAssistantStateChanged(state){
		assistantDrawerLoader.active = state.active;
		assistantDrawerLoader.panelVisible = state.panelVisible;
	}
	
	function updateModels(){
		pagesManager.updateModel();
	}

	function pagesPermissionsChanged(){
		return pagesManager.pagesPermissions !== pagesManager.currentPermissions();
	}
	
	function onLogout(){
		clearModels();
		Events.sendEvent("DrawerSetVisible", false);
		drawingContainer.content = null;
	}
	
	function clearModels(){
		menuPanel.clearModels();
		pagesManager.clearModels();
		
		MainDocumentService.clear();
	}
	
	function fillPreferenceParamsSet(){
	}
	
	// Reads the data of the settings pages again before they are shown; the application calls the callback when it has them
	function loadPreferenceData(callback){
		callback()
	}
	
	Connections {
		target: AuthorizationController;
		
		function onLoggedOut(){
			thumbnailDecoratorContainer.onLogout();
		}
	}
	
	Connections {
		target: MainDocumentService;
		
		function onTryRegisterDocumentService(typeId, callback){
			let pageIndex = -1;
			for (let i = 0; i < menuPanel.model.getItemsCount(); i++){
				let pageId = menuPanel.model.getData("id", i);
				if (pageId === typeId){
					pageIndex = i;
					pagesManager.loadPageContent(i);
					break;
				}
			}
			
			callback(pageIndex >= 0);
		}
	}
	
	MenuPanel {
		id: menuPanel;
		z: 9
		anchors.left: parent.left;
		anchors.leftMargin: thumbnailDecoratorContainer.mainMargin;
		anchors.top: topPanelLoader_.bottom;
		anchors.topMargin: thumbnailDecoratorContainer.mainMargin;
		anchors.bottom: bottomPanel.top;
		anchors.bottomMargin: thumbnailDecoratorContainer.mainMargin;
		
		model: pagesManager.pageModel;
		
		// The rail keeps its own colour even before the page list arrives. Left
		// transparent while empty it showed the window's darker backdrop through
		// itself, so the panel came up grey and turned white once data landed.
		color: Style.colorMenuPanel !== undefined ? Style.colorMenuPanel : Style.baseColor;
		
		Component.onCompleted: {
			MainDocumentService.documentOpened.connect(onDocumentOpened);
			Events.subscribeEvent("GlobalSearchActivated", seacrhActivated)
		}
		
		Component.onDestruction: {
			MainDocumentService.documentOpened.disconnect(onDocumentOpened);
			Events.unSubscribeEvent("GlobalSearchActivated", seacrhActivated)
		}
		
		function onDocumentOpened(typeId, documentId, documentTypeId){
			for (let i = 0; i < menuPanel.model.getItemsCount(); i++){
				let pageId = menuPanel.model.getData("id", i);
				if (pageId === typeId){
					menuPanel.activePageIndex = i;
					break;
				}
			}
		}
		
		function seacrhActivated(text){
			if (text == ""){
				return;
			}
			
			for (let i = 0; i < menuPanel.model.getItemsCount(); i++){
				let pageId = menuPanel.model.getData("id", i);
				if (pageId === "Search"){
					menuPanel.activePageIndex = i;
					break;
				}
			}
		}
	}
	
	BottomPanel {
		id: bottomPanel;
		
		anchors.left: parent.left;
		anchors.leftMargin: thumbnailDecoratorContainer.mainMargin;
		anchors.bottom: parent.bottom;
		anchors.bottomMargin: thumbnailDecoratorContainer.mainMargin;
	}
	
	// The pages at the bottom of a narrow window, in the place of the menu panel
	MenuPanelTabBar {
		id: menuTabBar;
		z: 9;

		anchors.left: parent.left;
		anchors.right: parent.right;
		anchors.bottom: parent.bottom;

		menuPanel: menuPanel;
		color: menuPanel.color;
	}
	
	PagesManager {
		id: pagesManager;
		
		anchors.left: menuPanel.visible ? menuPanel.right : parent.left;
		anchors.right: assistantDrawerLoader.visible ? assistantDrawerLoader.left : thumbnailDecoratorContainer.right;
		anchors.top: topPanelLoader_.bottom;
		anchors.bottom: menuTabBar.top;
		
		anchors.topMargin: thumbnailDecoratorContainer.pageMargin;
		anchors.bottomMargin: thumbnailDecoratorContainer.pageMargin;
		anchors.leftMargin: thumbnailDecoratorContainer.pageMargin;
		anchors.rightMargin: thumbnailDecoratorContainer.pageMargin;
		
		activePageIndex: menuPanel.activePageIndex;
	}
	
	// The assistant beside the pages, loaded by URL only while it is enabled: applications without it do not need imtassistgui
	Loader {
		id: assistantDrawerLoader;

		property bool panelVisible: false;

		anchors.right: parent.right;
		anchors.top: topPanelLoader_.bottom;
		anchors.bottom: menuTabBar.top;

		width: Math.min(Math.round(parent.width * 0.4), Style.sizeHintXXL * 0.6);
		visible: active && panelVisible;

		active: false;
		source: "qrc:/qml/imtassistgui/AssistantDrawer.qml";
	}
	
	DrawingContainer{
		id: drawingContainer_;
		z: topPanelLoader_.z + 1;
		anchors.bottom: parent.bottom;
		anchors.bottomMargin: Style.sizePanelsHeight;
		edge: Qt.RightEdge;
	}
	
	// Loaded rather than merely hidden: the panel brings a UserPanel of its own,
	// which would otherwise sit here invisible and repeat every profile request
	// the rail's account row already makes.
	Loader {
		id: topPanelLoader_;
		
		z: 10;
		
		anchors.top: parent.top;
		anchors.topMargin: thumbnailDecoratorContainer.mainMargin;
		
		width: parent.width;
		height: active ? Style.sizePanelsHeight : 0;
		
		active: thumbnailDecoratorContainer.topPanelVisible;
		sourceComponent: thumbnailDecoratorContainer.topPanelComp;
	}
	
	property Component topPanelComp: Component {
		TopPanel {}
	}
	
	// The pages are read again first: changes of other users or of the configurator are shown, not the state of the last time
	property bool preferencePageLoading: false
	
	function showPreferencePage(){
		if (thumbnailDecoratorContainer.preferencePageLoading){
			return
		}
		
		thumbnailDecoratorContainer.preferencePageLoading = true
		thumbnailDecoratorContainer.loadPreferenceData(function(){
			thumbnailDecoratorContainer.preferencePageLoading = false
			thumbnailDecoratorContainer.fillPreferenceParamsSet();
			ModalDialogManager.openDialog(preferenceDialogComp, {"paramsSet": settingsController.createRepresentation()});
		})
	}
	
	// The open settings window shows its pages again, e.g. in a new language; keptData are the pages with unsaved changes
	function updatePreferencePage(keptData){
		thumbnailDecoratorContainer.loadPreferenceData(function(){
			thumbnailDecoratorContainer.fillPreferenceParamsSet();
			settingsController.createRepresentation(keptData);
		})
	}
	
	StackView {
		id: stackView_;
		
		z: topPanelLoader_.z + 1;
		
		anchors.fill: parent;
	}
	
	// The server address is edited in the preferences, and on desktop it has to be
	// reachable before there is a session - sign-in and "no connection" both cover
	// the rail that otherwise carries this button. Same z as the stack view and
	// declared after it, so the dialogs below still come out on top.
	ToolButton {
		id: shellPreferenceButton;
		objectName: "ShellPreferenceButton";
		
		z: stackView_.z;
		
		anchors.top: parent.top;
		anchors.right: parent.right;
		anchors.margins: Style.marginM;
		
		width: Style.controlHeightL;
		height: width;
		
		visible: !thumbnailDecoratorContainer.topPanelVisible
			&& Qt.platform.os !== "web"
			&& stackView_.count > 0;
		
		tooltipText: qsTr("Settings");
		iconSource: "qrc:/" + Style.getIconPath("Icons/Settings", Icon.State.On, Icon.Mode.Normal);
		
		decorator: Component {
			ToolButtonDecorator {
				icon.width: Style.iconSizeM;
				radius: height / 2;
			}
		}
		
		onClicked: {
			Events.sendEvent("ShowPreferencePage");
		}
	}
	
	// Help that floats over every page (e.g. imtdeskgui's SupportAssistant). Declared before the dialogs,
	// so a modal dialog still covers it; the popup messages stay on top of both.
	property Component assistantComp: null;

	Loader {
		id: assistantLoader;

		anchors.fill: parent;
		anchors.bottomMargin: menuTabBar.height;
		z: topPanelLoader_.z + 1;

		active: thumbnailDecoratorContainer.assistantComp !== null;
		// Not over the message that the application waits for a server: it needs the server too
		visible: !ModalDialogManager.suspended;
		sourceComponent: thumbnailDecoratorContainer.assistantComp;
	}

	DialogManagerView {
		anchors.fill: parent;
		
		z: topPanelLoader_.z + 1;
	}
	
	function showPage(pageComp){
		stackView.clear()
		
		if (pageComp){
			stackView.addPage(pageComp)
		}
	}
	
	property Component authorizationPageComp: Component {
		AuthorizationPage {
			id: authorizationPage;
			
			anchors.fill: parent;
			anchors.topMargin: topPanelLoader_.height;
			
			canRecoveryPassword: thumbnailDecoratorContainer.canRecoveryPassword;
			passwordPolicy: passwordPolicyProvider;
			mfaApiClient: gqlMfaApiClient;
			profileApiClient: gqlProfileApiClient;

			GqlBasedMfaApiClient {
				id: gqlMfaApiClient;
			}

			GqlBasedProfileApiClient {
				id: gqlProfileApiClient;
			}
			
			Component.onCompleted: {
				Events.sendEvent("SetUserPanelEnabled", false);
			}
			
			onRegisterUser: {
				AuthorizationController.registerUser(userData);
			}
			
			onLogin: {
				AuthorizationController.login(login, password);
			}
		}
	}
	
	// SuperuserPasswordPage manages its own submitting/error state inline (in-button
	// loading indicator, inline error banner) rather than the startLoading()/
	// stopLoading() full-screen overlay - that used to get stuck on screen forever
	// after a failed CreateSuperuser call, since nothing ever turned it back off.
	property Component superuserPasswordPageComp: Component {
		SuperuserPasswordPage {
			id: superuserPasswordPage;

			anchors.fill: parent;
			anchors.topMargin: topPanelLoader_.height;

			Component.onCompleted: {
				Events.sendEvent("SetUserPanelEnabled", false);
			}

			onPasswordSetted: {
				thumbnailDecoratorContainer.showPage(thumbnailDecoratorContainer.authorizationPageComp);
			}
		}
	}
	
	// The messages stay at the bottom right; over a dialog they go to the top centre, away from its buttons and its title
	PopupContainer {
		id: popupContainer;
		z: 10000
		x: ModalDialogManager.count > 0 ? (parent.width - width) / 2 : parent.width - width - Style.marginM;
		anchors.bottom: parent.bottom;
		anchors.bottomMargin: ModalDialogManager.count > 0 ? Math.max(Style.marginM, parent.height - popupContainer.messagesHeight - Style.marginM) : menuTabBar.height + Style.marginM;
	}
	
	Loader {
		id: loadingPageLoader;
		z: 9999;
		anchors.fill: parent;
	}
	
	property Component loadingPageComp: Component {
		Loading {
			id: loading;
			z: 9999;
			anchors.fill: parent;
		}
	}
	
	function startLoading(){
		loadingPageLoader.sourceComponent = loadingPageComp;
	}
	
	function stopLoading(){
		loadingPageLoader.sourceComponent = undefined;
	}
	
	Component {
		id: preferenceDialogComp;
		PreferenceDialog {
			settingsController: thumbnailDecoratorContainer.settingsController
		}
	}
	
	property Component errorDialog: Component {
		ErrorDialog {
			onFinished: {}
		}
	}
}
