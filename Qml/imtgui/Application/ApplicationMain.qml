import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtguigql 1.0
import imtcontrols 1.0
import imtauthgui 1.0
import imtauthUsersSdl 1.0


Item {
	id: application;

	anchors.fill: parent;

	property Decorators decorators: decorators_

	property alias localSettings: clientSettingsController.json

	property alias thumbDecMenuPanelRadius: thumbnailDecorator.menuPanelRadius;

	property bool serverReady: true; // [deprecated]
	property bool authorizationServerConnected: false;
	property bool useWebSocketSubscription: false;
	// Connect the WebSocket on the page's origin (wss://<host>/<appId>/wssub) when the page is served over HTTPS.
	// Comes from the server's connection settings, an application that is always behind a proxy may set it to true.
	property bool useWebSocketProxy: ApplicationInfoProvider.webSocketSameOrigin;
	
	property bool firstModelsIsInit: false;
	property bool serverConnected: subscriptionManager_.status == 1;

	property alias subscriptionManager: subscriptionManager_;

	property alias loadPageByClick: thumbnailDecorator.loadPageByClick;
	property alias canRecoveryPassword: thumbnailDecorator.canRecoveryPassword;
	property alias canRegisterUser: thumbnailDecorator.canRegisterUser;
	// Floats over every page, below the dialogs: e.g. Component { SupportAssistant {} }
	property alias assistantComp: thumbnailDecorator.assistantComp;

	property alias authConnectionState: connectionState.authConnectionState
	property alias pageAboutProvider: pageAboutProvider

	QtObject {
		id: connectionState
		objectName: "connectionState"

		property int appConnectionState: !application.useWebSocketSubscription ? 1 : (application.webSocketPort < 0 ? 0 : subscriptionManager_.status)
		property int authConnectionState: 1
		property int totalStatus: -1
		property bool wasConnected: false
		property var status: ({
			TRY_CONNECTING_TO_AUTH_SERVER: 0,
			AUTH_SERVER_CONNECTION_ERROR: 1,
			TRY_CONNECTING_TO_APP_SERVER: 2,
			APP_SERVER_CONNECTION_ERROR: 3,
			CONNECTION_SUCCESFUL: 4,
			AUTH_SERVER_NOT_AUTHORIZED: 5
		})
		readonly property bool isConnected: connectionState.totalStatus === connectionState.status.CONNECTION_SUCCESFUL

		onAppConnectionStateChanged: connectionState.checkState()
		onAuthConnectionStateChanged: connectionState.checkState()

		function checkState(){
			if (connectionState.appConnectionState == 1 && connectionState.authConnectionState == 1){
				connectionState.totalStatus = connectionState.status.CONNECTION_SUCCESFUL
			}
			else if (connectionState.appConnectionState == 0){
				connectionState.totalStatus = connectionState.status.TRY_CONNECTING_TO_APP_SERVER
			}
			else if (connectionState.appConnectionState == 3 || connectionState.appConnectionState == 4){
				connectionState.totalStatus = connectionState.status.APP_SERVER_CONNECTION_ERROR
			}
			else if (connectionState.authConnectionState == 0){
				connectionState.totalStatus = connectionState.status.TRY_CONNECTING_TO_AUTH_SERVER
			}
			else if (connectionState.authConnectionState == 2){
				connectionState.totalStatus = connectionState.status.AUTH_SERVER_CONNECTION_ERROR
			}
			else if (connectionState.authConnectionState == 3){
				connectionState.totalStatus = connectionState.status.AUTH_SERVER_NOT_AUTHORIZED
			}
		}

		onTotalStatusChanged: {
			internal.progressText = ""
			if (totalStatus == status.TRY_CONNECTING_TO_AUTH_SERVER){
				internal.errorMessage = qsTr("Connecting to the authorization server...")
				internal.errorDescription = ""
				internal.retryVisible = false
				internal.loadingVisible = true
			}
			else if (totalStatus == status.AUTH_SERVER_CONNECTION_ERROR){
				internal.errorMessage = qsTr("The authorization server is unavailable")
				internal.errorDescription = qsTr("Sign-in, users and permissions come from the authorization server, so the application is paused until it is back. The open pages stay as they are; the server reconnects on its own.")
				internal.retryVisible = false
				internal.loadingVisible = false
			}
			else if (totalStatus == status.AUTH_SERVER_NOT_AUTHORIZED){
				let authServerName = application.getAuthServerName()
				internal.errorMessage = qsTr("%1 is not authorized at %2").arg(context.appName !== "" ? context.appName : qsTr("This server")).arg(authServerName !== "" ? authServerName : qsTr("the authorization server"))
				internal.errorDescription = authServerName !== ""
						? qsTr("Sign-in, users and permissions come from %1. An administrator of %1 has to authorize this server there on the page \"Servers\". The open pages stay as they are; the application goes on by itself after that.").arg(authServerName)
						: qsTr("Sign-in, users and permissions come from the authorization server. Its administrator has to authorize this server there on the page \"Servers\". The open pages stay as they are; the application goes on by itself after that.")
				internal.progressText = qsTr("Waiting for the authorization...")
				internal.retryVisible = false
				internal.loadingVisible = false
			}
			else if (totalStatus == status.TRY_CONNECTING_TO_APP_SERVER && connectionState.wasConnected){
				// Reconnecting after a lost connection: keep the "connection is lost" message, no "Connecting to" window
				internal.errorMessage = qsTr("The connection to the server is lost")
				internal.errorDescription = qsTr("The application is paused until the connection is back. The open pages stay as they are.")
				internal.retryVisible = true
				internal.loadingVisible = false
			}
			else if (totalStatus == status.TRY_CONNECTING_TO_APP_SERVER){
				// The address of the server comes with the client settings, maybe after this state, maybe never (the address is given to the engine).
				// A web client gives the location of the page (an object): the server is its origin, as the address of the client settings
				// (scheme://host:port); the path of the page is not the address of the server
				internal.errorMessage = Qt.binding(function(){
					let serverLocation = application.getServerUrl();
					let serverUrl = (serverLocation && serverLocation.origin) ? serverLocation.origin : String(serverLocation);

					return (serverUrl.indexOf("://:") >= 0) ? qsTr("Connecting to the server...") : qsTr("Connecting to ") + serverUrl + " ...";
				})
				internal.errorDescription = ""
				internal.retryVisible = false
				internal.loadingVisible = true
			}
			else if (totalStatus == status.APP_SERVER_CONNECTION_ERROR){
				internal.errorMessage = qsTr("The connection to the server is lost")
				internal.errorDescription = qsTr("The application is paused until the connection is back. The open pages stay as they are.")
				internal.retryVisible = true
				internal.loadingVisible = false
			}
			else if (totalStatus == status.CONNECTION_SUCCESFUL){
				let isRestored = connectionState.wasConnected
				connectionState.wasConnected = true
				statusTimer.stop()
				thumbnailDecorator.stackView.clear();
				PopupManager.closeMessage("SuperuserCheckFailed");
				ModalDialogManager.suspended = false;
				Events.sendEvent("SearchVisible", true);
				Events.sendEvent("SetUserPanelEnabled", true);
				application.firstModelsInit()
				if (isRestored){
					Events.sendEvent("ServerConnectionRestored")
				}
				return
			}

			statusTimer.interval = totalStatus == status.APP_SERVER_CONNECTION_ERROR ? 3000 : 1000
			statusTimer.restart()
		}
	}

	// The web application loads its icons from the server: the one of the message about the lost connection is needed without it
	Image {
		id: connectionLostIcon
		visible: false
		width: Style.iconSizeM
		height: width
		sourceSize.width: width
		sourceSize.height: height
		source: "../../../" + Style.getIconPath("Icons/Alert", Icon.State.On, Icon.Mode.Normal)
	}

	Timer {
		id: statusTimer
		repeat: false
		onTriggered: {
			if (connectionState.totalStatus == connectionState.status.APP_SERVER_CONNECTION_ERROR){
				Events.sendEvent("ServerConnectionError");
			}

			// Every state of the message page pauses the dialogs: they would cover the message
			ModalDialogManager.suspended = true;

			thumbnailDecorator.stackView.clear();

			Events.sendEvent("SearchVisible", false);
			Events.sendEvent("SetUserPanelEnabled", false);

			// showMessagePage() would assign internal.errorMessage and drop its Qt.binding (the server address may arrive later)
			thumbnailDecorator.stackView.addPage(application.messagePageComp);
		}
	}

	QtObject {
		id: internal
		property string errorMessage: "";
		property string errorDescription: "";
		property bool retryVisible: false;
		property bool loadingVisible: false;
		// What the page waits for instead of the connection
		property string progressText: "";
	}

	// The name the authorization server gave itself, empty while it is not known
	function getAuthServerName(){
		let info = ApplicationInfoProvider.serverApplicationInfo
		let count = info && info.m_dependencies ? info.m_dependencies.getItemsCount() : 0
		for (let i = 0; i < count; ++i){
			let dependency = info.m_dependencies.get(i).item
			if (dependency.m_serviceId === "AuthServer" && dependency.m_applicationName){
				return String(dependency.m_applicationName)
			}
		}

		return ""
	}

	function showMessagePage(message, loadingVisible){
		if (!loadingVisible){
			loadingVisible = false
		}

		internal.errorMessage = message;
		internal.loadingVisible = loadingVisible;

		thumbnailDecorator.stackView.addPage(messagePageComp);
	}

	signal saveSettings(string json);
	signal settingsSaved();
	signal settingsSaveFailed();

	Component.onCompleted: {
		setDecorators()
		timer.onTriggeredFunc();

		// The first state of the connection comes with no change signal: a server that does not answer from the start would leave the window empty
		connectionState.checkState();
	}

	// Dragging a window edge changes width and height on nearly every frame, and each
	// change used to dispatch two global Events immediately - so a resize walked every
	// subscriber list of three event keys, allocating a fresh parameters object each
	// time. Coalesce into one dispatch per event-loop turn instead, and only for the
	// dimension that actually changed.
	onWidthChanged: sizeEventTimer.restart()
	onHeightChanged: sizeEventTimer.restart()

	QtObject {
		id: lastSentSize

		property int width: -1
		property int height: -1
	}

	Timer {
		id: sizeEventTimer

		interval: 0
		repeat: false

		onTriggered: {
			let newWidth = application.width;
			let newHeight = application.height;

			if (newWidth === lastSentSize.width && newHeight === lastSentSize.height){
				return;
			}

			let widthChanged = newWidth !== lastSentSize.width;
			let heightChanged = newHeight !== lastSentSize.height;

			lastSentSize.width = newWidth;
			lastSentSize.height = newHeight;

			Events.sendEvent("AppSizeChanged", {"Width": newWidth, "Height": newHeight})

			if (widthChanged){
				Events.sendEvent("AppWidthChanged", newWidth)
			}

			if (heightChanged){
				Events.sendEvent("AppHeightChanged", newHeight)
			}
		}
	}

	// WebSocket port, resolved from the merged GetApplicationInfo response (see
	// ApplicationInfoProvider / CApplicationInfoControllerComp). -1 means "not known
	// yet"; the retry Timer below re-fetches until it is.
	property int webSocketPort: -1;

	onWebSocketPortChanged: {
		application.connectToWebSocketServer();
	}

	Decorators {
		id: decorators_
	}

	// Exposed like `decorators` so applications that offer a Qt-style theme switch
	// (e.g. ControlsGallery) reuse this instance instead of creating a second full
	// DecoratorsQt tree of their own.
	property DecoratorsQt decoratorsQt: decoratorsQt_

	DecoratorsQt {
		id: decoratorsQt_;
	}

	function setDecorators(){
		Style.setDecorators(decorators)
	}

	function getServerUrl(){
		return clientSettingsController.getServerUrl()
	}

	function reconnect(){
		application.webSocketPort = -1;
		// Without a known port the retries are already running, maybe slowed down: the next one comes soon
		application.timer.interval = application.timer.minInterval;
	}

	function getHeaders(){
		return {"productId": AuthorizationController.productId};
	}

	property alias thumbnailDecoratorGui: thumbnailDecorator;

	// Startup bootstrap data (app metadata, logo, version, WebSocket port) arrives via
	// the shared ApplicationInfoProvider singleton - a single GetApplicationInfo
	// request that also folds in what used to be separate GetWebSocketUrl / GetUserMode /
	// CheckSuperuserExists queries (see CApplicationInfoControllerComp on the server).
	Connections {
		target: ApplicationInfoProvider;

		function onUpdated(){
			let serverApplicationInfo = ApplicationInfoProvider.serverApplicationInfo;
			if (serverApplicationInfo){
				context.appId = serverApplicationInfo.m_applicationId;
				context.appName = serverApplicationInfo.m_applicationName;
				Style.logoIconName = serverApplicationInfo.m_logoIconName;

				// make the application version kind (e.g. "Beta Version") and the build time visible in the UI
				// services the server depends on (e.g. the authorization server) with their runtime status
				pageAboutProvider.setServerInfo(
					serverApplicationInfo.m_applicationName,
					pageAboutProvider.formatVersion(serverApplicationInfo.m_version, serverApplicationInfo.m_versionKind, serverApplicationInfo.m_buildTime),
					serverApplicationInfo.m_dependencies ? serverApplicationInfo.m_dependencies : null)

				AuthorizationController.productId = serverApplicationInfo.m_applicationId
			}

			if (ApplicationInfoProvider.webSocketPort >= 0){
				application.webSocketPort = ApplicationInfoProvider.webSocketPort;
			}
		}
	}

	property DesignSchemaProvider designProvider : DesignSchemaProvider
	{
	}

	property LanguageProvider languageProvider : LanguageProvider
	{
	}

	ClientSettingsController {
		id: clientSettingsController

		onSaveSettings: {
			application.saveSettings(paramsSet.toJson())
		}

		onUrlChanged: {
			// AuthorizationController.logout();
			application.reconnect();
		}
	}

	UserSettingsController {
		id: userSettingsController

		onParamModelCreated: {
			let languageSelectionParam = application.languageProvider.selectionParam;
			let languageParamter = getParameterById(application.languageProvider.typeId);
			if (languageParamter.m_data !== languageSelectionParam.toJson()){
				application.languageProvider.selectionParam.createFromJson(languageParamter.m_data)
			}

			let designSelectionParam = application.designProvider.selectionParam;
			let designParamter = getParameterById(application.designProvider.typeId)
			if (designParamter.m_data !== designSelectionParam.toJson()){
				application.designProvider.selectionParam.createFromJson(designParamter.m_data)
			}
		}
	}

	PageAboutProvider {
		id: pageAboutProvider
	}

	// Settings of the server for all users, only for the superuser
	GqlBasedServerSettingsController {
		id: serverSettingsController
	}

	SubscriptionManager {
		id: subscriptionManager_;
		active: application.useWebSocketSubscription;
	}

	property Component messagePageComp: Component {
		ServerNoConnectionView {
			z: 5;
			anchors.fill: parent;
			anchors.topMargin: thumbnailDecorator.topPanel ? thumbnailDecorator.topPanel.height : 0;
			loadingVisible: internal.loadingVisible;
			text: internal.errorMessage;
			description: internal.errorDescription;
			retryVisible: internal.retryVisible;
			progressText: internal.progressText;

			onRetryClicked: {
				application.reconnect();
			}
		}
	}

	function getWebSocketUrl(serverUrl){
		try {
			let url = new URL(serverUrl);

			let isHttpsConnection = url.protocol === "https:"
			let protocol = isHttpsConnection ? "wss" : "ws"
			let shouldUseWebSocketProxy = isHttpsConnection && application.useWebSocketProxy

			url.protocol = protocol

			if (!shouldUseWebSocketProxy){
				if (application.webSocketPort >= 0){
					url.port = application.webSocketPort;
				}
				else{
					console.error("WebSocket port provider has invalid port!");
				}
			}

			if (context.appId && context.appId !== ""){
				url.pathname = "/" + context.appId + "/wssub";
			}

			return String(url)
		}
		catch(error){
			console.error(error);
			return "";
		}
	}

	Component {
		id: serverLogProviderComp
		ServerLogProvider {}
	}

	Component {
		id: serviceDependencyViewComp
		ServiceDependencyView {}
	}

	Component {
		id: testMailPanelComp
		TestMailPanel {
			mailSender: serverSettingsController
		}
	}

	ThumbnailDecorator {
		id: thumbnailDecorator;

		anchors.fill: parent;
		Component.onCompleted: {
			settingsController.registerParamEditor("ServerLog", serverLogProviderComp)
			settingsController.registerParamEditor("ServiceDependency", serviceDependencyViewComp)
		}

		function fillPreferenceParamsSet(){
			if (Qt.platform.os !== "web"){
				settingsController.registerParamsSetController("Network", qsTr("Network"), clientSettingsController)
			}

			if (application.serverConnected){
				settingsController.registerParamsSetController("General", qsTr("General"), userSettingsController)
			}
			else{
				settingsController.unregisterParamsSetController("General")
			}

			if (connectionState.isConnected && serverSettingsController.available){
				settingsController.registerParamsSetController("Server", qsTr("Server"), serverSettingsController)
				settingsController.registerPageExtension("Server/SmtpServer", testMailPanelComp)
			}
			else{
				settingsController.unregisterParamsSetController("Server")
			}

			// About is the last page: registered again after the pages that may come later
			settingsController.unregisterParamsSetController("About")
			if (application.serverConnected){
				settingsController.registerParamsSetController("About", qsTr("About"), pageAboutProvider)
			}
		}

		// The settings of the user and of the server are read again, in the current language
		function loadPreferenceData(callback){
			let state = {"pendingCount": 2}
			let finishOne = function(){
				state.pendingCount--
				if (state.pendingCount === 0){
					callback()
				}
			}

			if (application.serverConnected){
				userSettingsController.getSettings(finishOne)
			}
			else{
				finishOne()
			}

			// Without a connection the settings open at once, not after the timeout of a request
			if (connectionState.isConnected && serverSettingsController.available){
				serverSettingsController.load(finishOne)
			}
			else{
				finishOne()
			}
		}
	}

	// The pages and the views behind them depend on the language of the user, which comes with the settings,
	// so they are updated after the settings are applied, not beside them.
	function updateAllModels(){
		userSettingsController.getSettings(function(){
			thumbnailDecorator.updateModels();
		})
	}

	function showApplication(){
		thumbnailDecorator.drawingContainer.content = Style.drawingContainerDecorator;
		thumbnailDecorator.showPage(undefined)
		thumbnailDecorator.updateModels();
	}

	function onSimpleUserManagement(){
		application.updateAllModels();
	}

	// After forced logout (session/refresh expired) open the login UI immediately
	// instead of leaving the user on a connection-status overlay.
	function enterLoggedOutUi(){
		statusTimer.stop();
		Events.sendEvent("SearchVisible", false);
		Events.sendEvent("SetUserPanelEnabled", false);

		if (AuthorizationController.isStrongUserManagement()){
			// Show login right away; superuser probe may still switch to setup page.
			thumbnailDecorator.showPage(thumbnailDecorator.authorizationPageComp);
			AuthorizationController.updateSuperuserModel();
			return;
		}

		if (AuthorizationController.isSimpleUserManagement()){
			application.onSimpleUserManagement();
			return;
		}

		// User mode unknown — re-detect (async). Still show login so the UI is not blank.
		thumbnailDecorator.showPage(thumbnailDecorator.authorizationPageComp);
		AuthorizationController.updateUserManagementModel();
	}

	function firstModelsInit(force){
		if (!force){
			force = false
		}

		// The message about the lost connection has replaced the sign-in page: it is shown again, not only at the start
		let loggedUserId = AuthorizationController.getLoggedUserId();
		if (!force && firstModelsIsInit && loggedUserId !== ""){
			return
		}

		// No explicit updateUserManagementModel() call here: by the time this runs
		// (WS reaches CONNECTION_SUCCESSFUL, which itself requires a WebSocket port
		// obtained from the very first ApplicationInfoProvider fetch at startup),
		// userMode/superuser status have already arrived from that same merged
		// GetApplicationInfo response - just apply the routing decision now that
		// the connection overlay machinery has settled (see routeUserManagementUi).
		if (loggedUserId === ""){
			if (ApplicationInfoProvider.superuserStatus === "UNKNOWN"){
				// Read while the authorization server could not answer: the new answer shows the sign-in or restores the session
				ApplicationInfoProvider.updateModel();
			}
			else{
				application.routeUserManagementUi();
			}
		}

		firstModelsIsInit = true;
	}

	function connectToWebSocketServer(){
		if (!application.useWebSocketSubscription){
			return;
		}

		subscriptionManager_.active = false;
		let serverUrl = getServerUrl();
		let webSocketServerUrl = getWebSocketUrl(serverUrl);
		subscriptionManager_.url = webSocketServerUrl;
		subscriptionManager_.active = true;
	}

	// Applies the login / superuser-setup / simple-dashboard routing decision from
	// the latest known userMode + superuser status (both arrive together in the
	// merged ApplicationInfoProvider response - see CApplicationInfoControllerComp).
	//
	// Guarded on CONNECTION_SUCCESFUL: the connection-status overlay machinery
	// (statusTimer / onTotalStatusChanged) clears thumbnailDecorator.stackView
	// whenever it is not yet in the "connected" state, and again exactly once when
	// it *reaches* that state. Routing before that point means the login page gets
	// shown and then immediately wiped by that clear() - login page flashes, then
	// a blank/gray screen. So this only acts once the overlay machinery has
	// settled; firstModelsInit() (called from the CONNECTION_SUCCESFUL branch)
	// re-applies it at that point using the already-cached data (no extra fetch).
	function routeUserManagementUi(){
		if (connectionState.totalStatus !== connectionState.status.CONNECTION_SUCCESFUL){
			return;
		}

		if (AuthorizationController.isSimpleUserManagement()){
			application.onSimpleUserManagement();
			return;
		}

		if (!AuthorizationController.isStrongUserManagement()){
			return;
		}

		let status = ApplicationInfoProvider.superuserStatus;
		let message = ApplicationInfoProvider.superuserMessage;

		// Stays until closed or until the check succeeds: the reason, such as a missing connection, is long to read
		if (status === "EXISTS" || status === "NOT_EXISTS"){
			PopupManager.closeMessage("SuperuserCheckFailed")
		}

		if (AuthorizationController.getLoggedUserId() !== ""){
			// Already logged in - a background refresh (e.g. on WebSocket reconnect)
			// must not disturb the current session/page.
			if (status === "UNKNOWN" && message){
				console.warn("Superuser check failed:", message)
				PopupManager.addWarningMessage(message, false, "SuperuserCheckFailed")
			}
			return;
		}

		if (status === "EXISTS"){
			thumbnailDecorator.showPage(thumbnailDecorator.authorizationPageComp)
		}
		else if (status === "NOT_EXISTS"){
			thumbnailDecorator.showPage(thumbnailDecorator.superuserPasswordPageComp)
		}
		else{
			// UNKNOWN / network error (e.g. database unreachable - see
			// CApplicationInfoControllerComp::FillSuperuserStatus): prefer the login
			// page over a sticky "Try connecting..." message after session expiry,
			// but surface *why* to the user instead of only logging it - a login
			// attempt here is likely to fail too, and a silent redirect would look
			// like the click just did nothing.
			thumbnailDecorator.showPage(thumbnailDecorator.authorizationPageComp)
			if (message){
				console.warn("Superuser check failed:", message)
				PopupManager.addErrorMessage(message, false, "SuperuserCheckFailed")
			}
		}
	}

	Connections {
		target: AuthorizationController;

		function onUserModeChanged(userMode){
			application.routeUserManagementUi();
		}

		function onSuperuserExistResult(status, message){
			application.routeUserManagementUi();
		}

		function onLoggedIn(){
			userSettingsController.getSettings(application.showApplication)

			if (AuthorizationController.loggedUserIsSuperuser()){
				serverSettingsController.load()
			}
		}

		function onTenantSelected(tenantId){
			application.updateAllModels();
		}

		// The pages and commands the permissions open are read again; a change that leaves them keeps the open editors
		function onAccessChanged(){
			if (thumbnailDecorator.pagesPermissionsChanged()){
				PopupManager.addInfoMessage(qsTr("Your permissions have been changed. Pages and commands are updated."), true);
				application.updateAllModels();
			}
		}

		function onLoggedOut(){
			serverSettingsController.reset();
			thumbnailDecorator.stopLoading();
			// The dialogs of the session do not come back over the login page
			ModalDialogManager.closeAllDialogs();
			ModalDialogManager.suspended = false;
			NavigationController.clear();
			subscriptionManager_.clear();
			// Force login UI after session/refresh death (do not wait on connection state).
			application.enterLoggedOutUi();
			application.firstModelsIsInit = false;
		}
	}

	// Retries the bootstrap fetch until a WebSocket port is known. The first retry is
	// deliberately quick (a cold start that just lost a race with the server should
	// not cost three seconds), then backs off so an unreachable server is not polled
	// at a fixed 3s forever. ApplicationInfoProvider is single-flight, so a slow
	// response never stacks duplicate requests.
	property Timer timer: Timer{
		readonly property int minInterval: 1000;
		readonly property int maxInterval: 15000;

		interval: minInterval;
		repeat: true;
		running: application.useWebSocketSubscription && application.webSocketPort == -1;
		onTriggered: {
			interval = Math.min(interval * 2, maxInterval);

			onTriggeredFunc();
		}

		onRunningChanged: {
			if (running){
				interval = minInterval;
			}
		}

		function onTriggeredFunc(){
			if (!application.useWebSocketSubscription){
				return;
			}

			if (application.webSocketPort == -1){
				ApplicationInfoProvider.updateModel();
			}
		}
	}
}


