// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Qt5Compat.GraphicalEffects 6.0
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtguigql 1.0
import imtauthgui 1.0
import imtdeskImtDeskSdl 1.0

/**
 * SupportAssistant
 *
 * "Get help" for every page of an application: a floating button in the
 * bottom-right corner opens a chat-like side panel (in the spirit of the
 * assistant panels of GitHub and the like). The user just writes what went
 * wrong; the panel attaches what they are looking at - the open document,
 * the selected row or the page (see EntityContext) - and turns the message
 * into a support ticket of the desk (CreateEntityContextTicket).
 *
 * The flow has three steps, each with exactly one obvious action:
 *  1. compose - write the problem (or pick a suggestion), press Enter;
 *  2. review  - a ticket card shows title, kind and the attached context: "Send to support";
 *  3. done    - the ticket number, with "Open ticket" and "New request".
 *
 * Give it to the application once; it is shown over every page, below the dialogs:
 *
 *     ApplicationMain {
 *         assistantComp: Component { SupportAssistant {} }
 *     }
 */
Item {
	id: root

	property string permissionPath: ""

	// Only signed-in users can create tickets; "enabled: false" switches the assistant off.

	//! Route that opens a ticket; the link is offered only if the application has such a page.
	property string ticketRoute: "Tickets/Ticket/"

	readonly property bool available: root.enabled && internal.loggedIn
	readonly property bool opened: internal.opened

	readonly property string accentColor: Style.imagingToolsAccentColor
	readonly property int panelMargin: Style.marginM
	readonly property int panelWidth: Math.min(420, Math.max(0, root.width - 2 * root.panelMargin))

	// The window stays usable while the panel is open: only the button and the panel take the mouse.
	visible: root.available

	function open(){
		if (!root.available){
			return
		}

		// The previous request is with support already: the next opening is about something new
		if (internal.step === "done"){
			internal.restart()
		}

		internal.opened = true
		composerInput.forceActiveFocus()
	}

	function close(){
		internal.opened = false
	}

	function toggle(){
		if (internal.opened){
			root.close()
		}
		else {
			root.open()
		}
	}

	readonly property TicketEnumNames enumNames: TicketEnumNames {}

	QtObject {
		id: internal

		property bool loggedIn: AuthorizationController.isLoggedIn()
		property bool opened: false

		// compose | review | sending | done | error
		property string step: "compose"

		// Conversation shown in the panel: {role: "assistant" | "user", text}
		property var messages: []

		// The ticket being prepared: {title, text, ticketType, context}
		property var draft: null

		// The created ticket: {id, number}
		property var created: null

		// Item the user removed from the context ("<entityType>/<entityId>"); the page stays attached.
		// Selecting another item attaches that one again.
		property string detachedKey: ""

		// Kind picked from a suggestion before writing
		property string presetType: ""

		// The words the picked suggestion began the text with
		property string presetStart: ""

		// The context follows the user while they click around the application.
		readonly property var liveContext: {
			EntityContext.revision
			return EntityContext.current()
		}

		readonly property var attachedContext: internal.detachedKey !== "" && internal.detachedKey === internal.keyOf(internal.liveContext)
			? internal.pageOnly(internal.liveContext) : internal.liveContext

		function keyOf(context){
			return context ? context.entityType + "/" + context.entityId : ""
		}

		function copyDraft(){
			let draft = {}
			for (let key in internal.draft){
				draft[key] = internal.draft[key]
			}

			return draft
		}

		function pageOnly(context){
			if (!context || context.kind === "page" || context.kind === ""){
				return context
			}

			let pagePath = context.pageId
			return {
				kind: "page",
				pageId: context.pageId,
				pageName: context.pageName,
				entityType: "Page",
				entityId: pagePath,
				typeId: "",
				displayName: context.pageName,
				entityUrl: pagePath
			}
		}

		function contextLabel(context){
			if (!context || context.kind === ""){
				return qsTr("This application")
			}

			if (context.kind === "page"){
				return qsTr("Page: %1").arg(internal.contextName(context))
			}

			return internal.contextName(context)
		}

		// The name the user sees in the application; type ids are technical and stay out.
		function contextName(context){
			if (context.kind === "page"){
				return context.displayName || context.pageName
			}

			return context.displayName !== "" ? context.displayName : context.entityId
		}

		function contextHint(context){
			if (!context || context.kind === "page" || context.kind === ""){
				return ""
			}

			return qsTr("on page %1").arg(context.pageName)
		}

		// First sentence or line, cut at a word, so the ticket list stays readable.
		function makeTitle(text){
			let line = text.trim().split(/\r?\n/)[0].trim()
			let sentenceEnd = line.search(/[.!?](\s|$)/)
			if (sentenceEnd > 15){
				line = line.substring(0, sentenceEnd + 1)
			}

			const maxLength = 80
			if (line.length > maxLength){
				// A clause reads better than a word cut off: prefer the last comma, then the last space.
				let comma = line.lastIndexOf(",", maxLength - 1)
				let cut = comma > 30 ? comma : line.lastIndexOf(" ", maxLength - 1)
				line = line.substring(0, cut > 30 ? cut : maxLength - 1).trim() + "…"
			}

			return line
		}

		function guessType(text){
			if (internal.presetType !== ""){
				return internal.presetType
			}

			let lowered = text.toLowerCase()
			if (lowered.indexOf("?") >= 0){
				return "SupportRequest"
			}

			return "BugReport"
		}

		function addMessage(role, text){
			let list = internal.messages.slice()
			list.push({role: role, text: text})
			internal.messages = list
			conversationFlick.scrollToEnd()
		}

		function submitText(){
			let text = composerInput.text.trim()
			if (text === "" || internal.step !== "compose"){
				return
			}

			internal.addMessage("user", text)
			internal.addMessage("assistant", qsTr("Thank you! This is what support will get. Check it and press \"Send to support\"."))
			internal.draft = {
				text: text,
				ticketType: internal.guessType(text),
				context: internal.attachedContext
			}
			draftTitleInput.text = internal.makeTitle(text)
			composerInput.text = ""
			internal.step = "review"
			conversationFlick.scrollToEnd()
		}

		function editDraft(){
			if (!internal.draft){
				return
			}

			composerInput.text = internal.draft.text
			// The confirmation and the message it confirmed go; the text is back in the input.
			let list = internal.messages.slice()
			if (list.length > 0 && list[list.length - 1].role === "assistant"){
				list.pop()
			}
			if (list.length > 0 && list[list.length - 1].role === "user"){
				list.pop()
			}
			internal.messages = list
			internal.draft = null
			internal.step = "compose"
			composerInput.forceActiveFocus()
			composerInput.cursorPosition = composerInput.text.length
		}

		function setDraftType(ticketType){
			if (!internal.draft){
				return
			}

			let draft = internal.copyDraft()
			draft.ticketType = ticketType
			internal.draft = draft
		}

		// In words only: the ticket is linked to the item, its ID and path say nothing to a reader
		function describeContext(context){
			let lines = []
			if (context.pageName){
				lines.push(qsTr("Page") + ": " + context.pageName)
			}
			if (context.kind === "document" || context.kind === "selection"){
				lines.push(internal.contextName(context))
			}

			return lines.join("\n")
		}

		function send(){
			if (!internal.draft || internal.step === "sending"){
				return
			}

			let draft = internal.draft
			let title = draftTitleInput.text.trim() !== "" ? draftTitleInput.text.trim() : internal.makeTitle(draft.text)
			let context = draft.context
			let entityType = context && context.entityType ? context.entityType : "Page"
			let entityId = context && context.entityId ? context.entityId : "Application"

			createInput.m_entityType = entityType
			createInput.m_entityId = entityId
			createInput.m_entityDisplayName = context && context.kind ? internal.contextName(context) : ""
			createInput.m_entityUrl = context ? context.entityUrl : ""
			createInput.m_title = title
			createInput.m_ticketType = draft.ticketType
			createInput.m_description = draft.text + "\n\n---\n" + internal.describeContext(context || {})

			internal.step = "sending"
			createRequest.send(createInput)
		}

		function onCreated(ticketId, ticketNumber){
			internal.created = {id: ticketId, number: ticketNumber}
			internal.step = "done"
			internal.addMessage("assistant", ticketNumber > 0
				? qsTr("Done! Your request #%1 is with support now. You will be notified when it is answered.").arg(ticketNumber)
				: qsTr("Done! Your request is with support now. You will be notified when it is answered."))
		}

		function onFailed(){
			internal.step = "error"
			conversationFlick.scrollToEnd()
		}

		function restart(){
			internal.messages = []
			internal.draft = null
			internal.created = null
			internal.presetType = ""
			internal.presetStart = ""
			internal.detachedKey = ""
			internal.step = "compose"
			composerInput.text = ""
			composerInput.forceActiveFocus()
		}

		function canOpenTicket(){
			if (!internal.created || !internal.created.id){
				return false
			}

			let segment = root.ticketRoute.split("/")[0]
			let items = NavigationController.navigableItems
			for (let i = 0; i < items.length; i++){
				if (items[i].segmentIsSupported && items[i].segmentIsSupported(segment)){
					return true
				}
			}

			return false
		}

		function openTicket(){
			if (internal.canOpenTicket()){
				NavigationController.navigate(root.ticketRoute + internal.created.id)
				root.close()
			}
		}
	}

	Connections {
		target: AuthorizationController

		function onLoggedIn(){
			internal.loggedIn = true
		}

		function onLoggedOut(){
			internal.loggedIn = false
			internal.opened = false
			internal.restart()
		}
	}

	CreateEntityContextTicketInput {
		id: createInput
	}

	GqlSdlRequestSender {
		id: createRequest
		permissionPath: root.permissionPath
		gqlCommandId: ImtdeskImtDeskSdlCommandIds.s_createEntityContextTicket
		requestType: 1

		sdlObjectComp: Component {
			CreateEntityContextTicketPayload {
				onFinished: {
					internal.onCreated(m_id ? String(m_id) : "", m_number ? Number(m_number) : 0)
				}
			}
		}

		onFinished: {
			if (status < 0){
				internal.onFailed()
			}
		}
	}

	// ---------------------------------------------------------------- floating button

	Item {
		id: launcher

		anchors.right: parent.right
		anchors.bottom: parent.bottom
		anchors.margins: Style.marginXL
		width: launcherButton.width
		height: launcherButton.height
		visible: !internal.opened

		// Says what the button is for before the first click.
		Rectangle {
			id: launcherHint
			anchors.right: launcherButton.left
			anchors.rightMargin: Style.marginM
			anchors.verticalCenter: launcherButton.verticalCenter
			width: launcherHintText.implicitWidth + 2 * Style.marginL
			height: launcherHintText.implicitHeight + Style.marginM
			radius: height / 2
			color: Style.baseColor
			border.width: 1
			border.color: Style.borderColor
			opacity: launcherMouse.containsMouse || launcherMouse.activeFocus ? 1 : 0
			visible: opacity > 0

			Behavior on opacity { NumberAnimation { duration: 150 } }

			Text {
				id: launcherHintText
				anchors.centerIn: parent
				text: qsTr("Something wrong? Ask support")
				font.pixelSize: Style.fontSizeM
				font.family: Style.fontFamily
				color: Style.textColor
			}
		}

		Rectangle {
			id: launcherShadowSource
			anchors.fill: launcherButton
			radius: launcherButton.radius
			color: Style.shadowColor
			visible: false
		}

		DropShadow {
			anchors.fill: launcherButton
			horizontalOffset: 0
			verticalOffset: Style.spacingXS
			radius: Style.marginM
			color: Style.shadowColor
			source: launcherShadowSource
		}

		Rectangle {
			id: launcherButton
			width: Style.controlHeightL + Style.marginL
			height: width
			radius: width / 2
			color: root.accentColor
			scale: launcherMouse.pressed ? 0.94 : (launcherMouse.containsMouse ? 1.06 : 1)

			Behavior on scale { NumberAnimation { duration: 120 } }

			SupportAssistantGlyph {
				anchors.centerIn: parent
				anchors.verticalCenterOffset: 1
				width: Style.iconSizeM + Style.marginXS
				height: width
				color: Style.highlightedTextColor
				dotColor: root.accentColor
			}

			ClickArea {
				id: launcherMouse
				anchors.fill: parent
				anchors.margins: -Style.spacingXS
				radius: width / 2
				onClicked: root.open()
			}
		}
	}

	// ---------------------------------------------------------------- panel

	Rectangle {
		id: panelShadowSource
		anchors.fill: panel
		radius: panel.radius
		color: Style.shadowColor
		visible: false
	}

	DropShadow {
		anchors.fill: panel
		visible: panel.visible
		horizontalOffset: 0
		verticalOffset: Style.spacingXS
		radius: Style.marginXL
		color: Style.shadowColor
		source: panelShadowSource
	}

	Rectangle {
		id: panel

		y: root.panelMargin
		x: internal.opened ? root.width - width - root.panelMargin : root.width + Style.marginXL
		width: root.panelWidth
		height: Math.max(0, root.height - 2 * root.panelMargin)
		visible: internal.opened || panelSlide.running
		radius: Style.radiusL
		color: Style.baseColor
		border.width: 1
		border.color: Style.borderColor
		clip: true

		Behavior on x { NumberAnimation { id: panelSlide; duration: 180; easing.type: Easing.OutCubic } }

		// Clicks on the panel must not reach the page below.
		MouseArea {
			anchors.fill: parent
			acceptedButtons: Qt.AllButtons
			onWheel: wheel.accepted = true
		}

		Keys.onEscapePressed: {
			root.close()
			launcherMouse.forceActiveFocus()
		}

		// -------- header

		Item {
			id: header
			anchors.left: parent.left
			anchors.right: parent.right
			anchors.top: parent.top
			height: Style.controlHeightL + Style.marginXL

			Rectangle {
				id: avatar
				anchors.left: parent.left
				anchors.leftMargin: Style.marginL
				anchors.verticalCenter: parent.verticalCenter
				width: Style.controlHeightM + Style.spacingXS
				height: width
				radius: width / 2
				color: root.accentColor

				SupportAssistantGlyph {
					anchors.centerIn: parent
					anchors.verticalCenterOffset: 1
					width: Style.iconSizeM
					height: Style.iconSizeM
					color: Style.highlightedTextColor
					dotColor: root.accentColor
				}
			}

			Column {
				anchors.left: avatar.right
				anchors.leftMargin: Style.marginM
				anchors.right: closeButton.left
				anchors.rightMargin: Style.marginM
				anchors.verticalCenter: parent.verticalCenter
				spacing: 2

				Text {
					width: parent.width
					text: qsTr("Support")
					font.pixelSize: Style.fontSizeL
					font.family: Style.fontFamilyBold
					font.bold: true
					color: Style.textColor
					elide: Text.ElideRight
				}

				Text {
					width: parent.width
					text: qsTr("Tell us what went wrong")
					font.pixelSize: Style.fontSizeS
					font.family: Style.fontFamily
					color: Style.inactiveTextColor
					elide: Text.ElideRight
				}
			}

			Rectangle {
				id: closeButton
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				anchors.verticalCenter: parent.verticalCenter
				width: Style.controlHeightM
				height: Style.controlHeightM
				radius: Style.radiusM
				color: closeMouse.containsMouse ? Style.selectedColor : "transparent"

				Image {
					anchors.centerIn: parent
					width: Style.iconSizeS
					height: Style.iconSizeS
					sourceSize.width: width
					sourceSize.height: height
					source: "qrc:/" + Style.getIconPath("Icons/Close", Icon.State.On, Icon.Mode.Normal)
				}

				ClickArea {
					id: closeMouse
					anchors.fill: parent
					radius: parent.radius
					onClicked: root.close()
				}
			}

			Rectangle {
				anchors.left: parent.left
				anchors.right: parent.right
				anchors.bottom: parent.bottom
				height: 1
				color: Style.borderColor
			}
		}

		// -------- conversation

		Flickable {
			id: conversationFlick
			anchors.left: parent.left
			anchors.right: parent.right
			anchors.top: header.bottom
			anchors.bottom: composer.top
			contentWidth: width
			contentHeight: conversation.height + 2 * Style.marginL
			clip: true
			boundsBehavior: Flickable.StopAtBounds

			function scrollToEnd(){
				scrollTimer.restart()
			}

			Timer {
				id: scrollTimer
				interval: 30
				onTriggered: conversationFlick.contentY = Math.max(0, conversationFlick.contentHeight - conversationFlick.height)
			}

			Column {
				id: conversation
				x: Style.marginL
				y: Style.marginL
				width: conversationFlick.width - 2 * Style.marginL
				spacing: Style.marginL

				// Greeting
				SupportAssistantBubble {
					width: parent.width
					assistant: true
					text: qsTr("Hi! Describe the problem in your own words, the way you would tell a colleague.")
						+ "\n" + qsTr("I will attach what you are looking at, so support sees exactly where it happened.")
				}

				// Suggestions: a start for users who do not know how to begin
				Flow {
					width: parent.width
					spacing: Style.marginS
					visible: internal.step === "compose" && internal.messages.length === 0

					Repeater {
						model: [
							{type: "BugReport", label: qsTr("Something does not work"), start: qsTr("When I ")},
							{type: "SupportRequest", label: qsTr("I have a question"), start: qsTr("How can I ")},
							{type: "FeatureRequest", label: qsTr("I have an idea"), start: qsTr("It would help if ")}
						]

						delegate: Rectangle {
							width: suggestionText.implicitWidth + 2 * Style.marginL
							height: Style.controlHeightM
							radius: height / 2
							color: suggestionMouse.containsMouse ? Style.selectedColor : Style.baseColor
							border.width: 1
							border.color: internal.presetType === modelData.type ? root.accentColor : Style.borderColor

							Text {
								id: suggestionText
								anchors.centerIn: parent
								text: modelData.label
								font.pixelSize: Style.fontSizeM
								font.family: Style.fontFamily
								color: Style.textColor
							}

							ClickArea {
								id: suggestionMouse
								anchors.fill: parent
								radius: parent.radius
								onClicked: {
									internal.presetType = modelData.type
									if (composerInput.text.trim() === "" || composerInput.text === internal.presetStart){
										composerInput.text = modelData.start
									}
									internal.presetStart = modelData.start
									composerInput.forceActiveFocus()
									composerInput.cursorPosition = composerInput.text.length
								}
							}
						}
					}
				}

				Repeater {
					model: internal.messages

					delegate: SupportAssistantBubble {
						width: conversation.width
						assistant: modelData.role === "assistant"
						text: modelData.text
					}
				}

				// The ticket card: one look at what support will get, one button to send it.
				Rectangle {
					id: draftCard
					width: parent.width
					height: draftColumn.height + 2 * Style.marginL
					visible: internal.draft !== null && (internal.step === "review" || internal.step === "sending" || internal.step === "error")
					radius: Style.radiusL
					color: Style.baseColor
					border.width: 1
					border.color: Style.borderColor

					Column {
						id: draftColumn
						x: Style.marginL
						y: Style.marginL
						width: parent.width - 2 * Style.marginL
						spacing: Style.marginM

						Row {
							spacing: Style.marginS

							Image {
								anchors.verticalCenter: parent.verticalCenter
								width: Style.iconSizeS
								height: Style.iconSizeS
								sourceSize.width: width
								sourceSize.height: height
								source: "qrc:/" + Style.getIconPath("Icons/Ticket", Icon.State.On, Icon.Mode.Normal)
							}

							Text {
								anchors.verticalCenter: parent.verticalCenter
								text: qsTr("Your request to support")
								font.pixelSize: Style.fontSizeS
								font.family: Style.fontFamilyBold
								font.bold: true
								color: Style.inactiveTextColor
							}
						}

						// Title, editable in place
						Rectangle {
							width: parent.width
							height: Math.max(Style.controlHeightM, draftTitleInput.contentHeight + Style.marginM)
							radius: Style.radiusM
							color: draftTitleInput.activeFocus ? Style.baseColor : "transparent"
							border.width: draftTitleInput.activeFocus || draftTitleMouse.containsMouse ? 1 : 0
							border.color: draftTitleInput.activeFocus ? root.accentColor : Style.borderColor

							TextEdit {
								id: draftTitleInput
								anchors.left: parent.left
								anchors.right: parent.right
								anchors.verticalCenter: parent.verticalCenter
								anchors.leftMargin: Style.marginS
								anchors.rightMargin: Style.marginS
								font.pixelSize: Style.fontSizeL
								font.family: Style.fontFamilyBold
								font.bold: true
								color: Style.textColor
								wrapMode: TextEdit.Wrap
								readOnly: internal.step === "sending"
								selectByMouse: true
								activeFocusOnTab: !draftTitleInput.readOnly
								Keys.onReturnPressed: draftSendButton.forceActiveFocus()

								// Tab leaves the text instead of typing a tab character
								Keys.onTabPressed: {
									let next = draftTitleInput.nextItemInFocusChain(true)
									if (next) {
										event.accepted = true
										next.forceActiveFocus()
									}
								}
							}

							MouseArea {
								id: draftTitleMouse
								anchors.fill: parent
								hoverEnabled: true
								acceptedButtons: Qt.NoButton
								cursorShape: Qt.IBeamCursor
							}
						}

						// Kind of request
						Row {
							spacing: Style.marginS

							Repeater {
								model: [
									{type: "BugReport", label: qsTr("Problem")},
									{type: "SupportRequest", label: qsTr("Question")},
									{type: "FeatureRequest", label: qsTr("Idea")}
								]

								delegate: Rectangle {
									readonly property bool checked: internal.draft !== null && internal.draft.ticketType === modelData.type

									width: typeText.implicitWidth + 2 * Style.marginM
									height: Style.buttonHeightS
									radius: height / 2
									color: checked ? root.accentColor : (typeMouse.containsMouse ? Style.selectedColor : Style.baseColor)
									border.width: checked ? 0 : 1
									border.color: Style.borderColor

									Text {
										id: typeText
										anchors.centerIn: parent
										text: modelData.label
										font.pixelSize: Style.fontSizeS
										font.family: Style.fontFamily
										color: parent.checked ? Style.highlightedTextColor : Style.textColor
									}

									ClickArea {
										id: typeMouse
										anchors.fill: parent
										radius: parent.radius
										enabled: internal.step !== "sending"
										onClicked: internal.setDraftType(modelData.type)
									}
								}
							}
						}

						SupportAssistantContextChip {
							width: parent.width
							label: internal.draft ? internal.contextLabel(internal.draft.context) : ""
							hint: internal.draft ? internal.contextHint(internal.draft.context) : ""
							removable: false
						}

						Text {
							width: parent.width
							visible: internal.step === "error"
							text: qsTr("The request could not be sent. Check the connection and try again.")
							font.pixelSize: Style.fontSizeS
							font.family: Style.fontFamily
							color: Style.dangerColor
							wrapMode: Text.WordWrap
						}

						Flow {
							width: parent.width
							spacing: Style.marginS

							SupportAssistantButton {
								id: draftSendButton
								primary: true
								text: internal.step === "sending" ? qsTr("Sending…")
									: (internal.step === "error" ? qsTr("Try again") : qsTr("Send to support"))
								enabled: internal.step !== "sending" && internal.draft !== null && internal.draft.text.trim() !== ""
								onClicked: internal.send()
							}

							SupportAssistantButton {
								text: qsTr("Change text")
								enabled: internal.step !== "sending"
								onClicked: internal.editDraft()
							}
						}
					}
				}

				// After sending: the number to refer to, and what next
				Rectangle {
					width: parent.width
					height: doneRow.height + 2 * Style.marginL
					visible: internal.step === "done" && internal.created !== null
					radius: Style.radiusL
					color: Style.baseColor
					border.width: 1
					border.color: Style.successColor

					Row {
						id: doneRow
						x: Style.marginL
						y: Style.marginL
						width: parent.width - 2 * Style.marginL
						spacing: Style.marginM

						// Check mark
						Rectangle {
							width: 32
							height: 32
							radius: width / 2
							color: Style.successColor

							Rectangle {
								x: 9; y: 16
								width: 7; height: 2.5; radius: 1
								rotation: 45
								transformOrigin: Item.Left
								color: Style.highlightedTextColor
							}

							Rectangle {
								x: 13; y: 20
								width: 12; height: 2.5; radius: 1
								rotation: -50
								transformOrigin: Item.Left
								color: Style.highlightedTextColor
							}
						}

						Column {
							width: parent.width - 32 - Style.marginM
							spacing: 2

							Text {
								width: parent.width
								text: internal.created && internal.created.number > 0
									? qsTr("Request #%1 created").arg(internal.created.number)
									: qsTr("Request created")
								font.pixelSize: Style.fontSizeL
								font.family: Style.fontFamilyBold
								font.bold: true
								color: Style.textColor
								elide: Text.ElideRight
							}

							Text {
								width: parent.width
								textFormat: Text.PlainText
								text: draftTitleInput.text
								font.pixelSize: Style.fontSizeS
								font.family: Style.fontFamily
								color: Style.inactiveTextColor
								elide: Text.ElideRight
							}
						}
					}
				}

				Row {
					spacing: Style.marginS
					visible: internal.step === "done"

					SupportAssistantButton {
						primary: true
						text: qsTr("Open ticket")
						visible: internal.step === "done" && internal.canOpenTicket()
						onClicked: internal.openTicket()
					}

					SupportAssistantButton {
						text: qsTr("New request")
						onClicked: internal.restart()
					}
				}
			}
		}

		CustomScrollbar {
			anchors.right: conversationFlick.right
			anchors.top: conversationFlick.top
			anchors.bottom: conversationFlick.bottom
			anchors.margins: 2
			secondSize: Style.marginS
			targetItem: conversationFlick
			visible: conversationFlick.contentHeight > conversationFlick.height
		}

		// -------- composer

		Item {
			id: composer
			anchors.left: parent.left
			anchors.right: parent.right
			anchors.bottom: parent.bottom
			height: internal.step === "compose" ? Style.marginM + composerBox.height + Style.marginXS + composerFooter.height + Style.marginS : 0
			visible: internal.step === "compose"

			Rectangle {
				id: composerBox
				anchors.left: parent.left
				anchors.right: parent.right
				anchors.top: parent.top
				anchors.margins: Style.marginM
				height: composerColumn.height + 2 * Style.marginM
				radius: Style.radiusL
				color: Style.baseColor
				border.width: composerInput.activeFocus ? 2 : 1
				border.color: composerInput.activeFocus ? root.accentColor : Style.borderColor

				Column {
					id: composerColumn
					x: Style.marginM
					y: Style.marginM
					width: parent.width - 2 * Style.marginM
					spacing: Style.marginS

					// What will be attached; the item can be removed, the page always stays.
					SupportAssistantContextChip {
						width: parent.width
						label: internal.contextLabel(internal.attachedContext)
						hint: internal.contextHint(internal.attachedContext)
						removable: internal.attachedContext.kind === "document" || internal.attachedContext.kind === "selection"
						onRemoveClicked: internal.detachedKey = internal.keyOf(internal.liveContext)
					}

					Item {
						width: parent.width
						height: Math.min(Style.sizeHintXXXS, Math.max(Style.controlHeightL, composerInput.contentHeight))

						Flickable {
							id: composerFlick
							anchors.left: parent.left
							anchors.right: sendButton.left
							anchors.rightMargin: Style.marginS
							anchors.top: parent.top
							anchors.bottom: parent.bottom
							contentWidth: width
							contentHeight: composerInput.height
							// Without it a text that fits is not put back after the input got its height
							flickableDirection: Flickable.VerticalFlick
							clip: true
							boundsBehavior: Flickable.StopAtBounds

							TextEdit {
								id: composerInput
								width: composerFlick.width
								height: Math.max(composerFlick.height, contentHeight)
								font.pixelSize: Style.fontSizeM
								font.family: Style.fontFamily
								color: Style.textColor
								wrapMode: TextEdit.Wrap
								textFormat: TextEdit.PlainText
								selectByMouse: true

								onCursorRectangleChanged: {
									let cy = cursorRectangle.y
									let ch = cursorRectangle.height
									if (cy < composerFlick.contentY){
										composerFlick.contentY = cy
									}
									else if (cy + ch > composerFlick.contentY + composerFlick.height){
										composerFlick.contentY = cy + ch - composerFlick.height
									}
								}

								activeFocusOnTab: true

								// Tab leaves the text instead of typing a tab character
								Keys.onTabPressed: {
									let next = composerInput.nextItemInFocusChain(true)
									if (next) {
										event.accepted = true
										next.forceActiveFocus()
									}
								}

								// Enter sends, Shift+Enter starts a new line - as in every chat.
								Keys.onPressed: {
									if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && !(event.modifiers & Qt.ShiftModifier)){
										internal.submitText()
										event.accepted = true
									}
								}

								Text {
									anchors.fill: parent
									text: qsTr("Describe the problem…")
									font.pixelSize: Style.fontSizeM
									font.family: Style.fontFamily
									color: Style.inactiveTextColor
									visible: composerInput.text.length === 0
								}
							}
						}

						Rectangle {
							id: sendButton
							readonly property bool canSend: composerInput.text.trim().length > 0

							anchors.right: parent.right
							anchors.bottom: parent.bottom
							width: Style.controlHeightM
							height: Style.controlHeightM
							radius: width / 2
							color: canSend ? root.accentColor : Style.selectedColor
							opacity: canSend && sendMouse.containsMouse ? 0.85 : 1

							// Arrow up, as in the chat inputs people know
							Item {
								anchors.centerIn: parent
								width: 14
								height: 14

								Rectangle {
									anchors.horizontalCenter: parent.horizontalCenter
									y: 2
									width: 2
									height: parent.height - 2
									radius: 1
									color: sendButton.canSend ? Style.highlightedTextColor : Style.inactiveTextColor
								}

								Rectangle {
									x: parent.width / 2 - width + 1.5
									y: 1
									width: 9
									height: 2
									radius: 1
									rotation: -45
									transformOrigin: Item.Right
									color: sendButton.canSend ? Style.highlightedTextColor : Style.inactiveTextColor
								}

								Rectangle {
									x: parent.width / 2 - 1.5
									y: 1
									width: 9
									height: 2
									radius: 1
									rotation: 45
									transformOrigin: Item.Left
									color: sendButton.canSend ? Style.highlightedTextColor : Style.inactiveTextColor
								}
							}

							ClickArea {
								id: sendMouse
								anchors.fill: parent
								radius: parent.radius
								enabled: sendButton.canSend
								onClicked: internal.submitText()
							}
						}
					}
				}
			}

			Text {
				id: composerFooter
				anchors.top: composerBox.bottom
				anchors.topMargin: Style.marginXS
				anchors.left: parent.left
				anchors.right: parent.right
				anchors.leftMargin: Style.marginL
				anchors.rightMargin: Style.marginL
				height: implicitHeight + Style.marginS
				text: qsTr("Enter to send · Shift+Enter for a new line")
				font.pixelSize: Style.fontSizeXS
				font.family: Style.fontFamily
				color: Style.inactiveTextColor
				horizontalAlignment: Text.AlignHCenter
				elide: Text.ElideRight
			}
		}
	}
}
