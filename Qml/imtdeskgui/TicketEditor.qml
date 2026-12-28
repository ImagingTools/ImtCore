// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Qt5Compat.GraphicalEffects 6.0
import QtGraphicalEffects 1.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0
import imtguigql 1.0
import imtdocgui 1.0
import imtcolgui 1.0
import imtdeskImtDeskSdl 1.0
import imtdeskTicketCollectionDocumentServiceSdl 1.0
import Qt.labs.platform 1.1 as QLP

DocumentViewBase {
	id: ticketEditor
	
	anchors.fill: parent
	contentColor: Style.baseColor
	
	property TicketData ticketData: model
	property bool isNewIssue: ticketData ? (ticketData.m_number === 0) : true
	// Component factory for creating TicketComment instances
	property Component commentComp: Component { TicketComment {} }
	
	// Current user ID for chat-style alignment
	readonly property string currentUserId: AuthorizationController.getUserId()
	
	// Permission flags derived from server-supplied accessLevel
	// FullAccess: admin/reporter — can edit everything
	// LimitedAccess: assignee — can change status, comment, add context
	// CommentOnly: same-group viewer — can view and comment only
	// ViewOnly: pure read-only
	readonly property string accessLevel: {
		if (ticketEditor.accessLost) return "ViewOnly"
		return isNewIssue ? "FullAccess" : (ticketData ? (ticketData.m_accessLevel || "ViewOnly") : "ViewOnly")
	}
	readonly property bool canEdit: accessLevel === "FullAccess" || accessLevel === "LimitedAccess"
	readonly property bool canLock: accessLevel === "FullAccess"
	readonly property bool canComment: accessLevel !== "ViewOnly"
	readonly property bool canEditCoreTicketFields: isNewIssue || accessLevel === "FullAccess"

	// The assignees are users of the authorization server of the desk; hidden where another one is used
	property bool showAssignees: true
	// Start and due dates belong to the work on a ticket (tasks), not to the customer request.
	// Hidden fields are not written back, so the stored dates stay as they are.
	property bool showSchedule: false
	// Folding the description and the history keeps the comments in sight
	property bool descriptionExpanded: true

	// List commands of the projects and the installed products a ticket may be about; empty hides the choice
	property string projectsCommandId: ""
	property string projectsTitleField: "name"
	property string installedProductsCommandId: ""
	// An installed product is referred to by its catalog ID <ProductId>-<ClientId>
	property string installedProductsIdField: "productId"
	property string installedProductsTitleField: "productId"
	// Field of an installed product holding its project; when set, the project follows the chosen installed product
	property string installedProductsProjectField: ""
	readonly property bool projectFromInstalledProduct: installedProductsProjectField !== "" && projectsCommandId !== ""
														&& editInstalledProductCB.selectedId !== ""
	
	// Pending image attachments for comment being composed
	// Each element: {id: "uuid.ext", preview: "localPreviewUrl"}
	property var pendingAttachments: []
	// Number of uploads currently in progress
	property int uploadsInProgress: 0
	// Pending entity references for the ticket
	// Each element: {entityType, entityId, displayName, entityLinkPath, typeId}
	property var pendingEntityRefs: []
	// Track whether entity refs changed to avoid unnecessary emplace calls
	property bool _entityRefsChanged: false
	// Title inline edit mode (display vs edit)
	property bool _titleEditing: ticketEditor.isNewIssue
	// Guard flag: set briefly when entering title edit so the activeFocus blur
	// handler does not immediately cancel edit mode while the focus is being
	// transferred to the input.
	property bool __titleEditOpening: false
	// Pending assignees for multi-select
	property var pendingAssignees: []
	property bool _assigneesChanged: false
	// User name cache: id → name (populated from representation model and FilterableSelectPopup)
	property var __userNameCache: ({})
	// Reply-to message context (null = not replying)
	property var _replyToMessage: null
	// The comment that is being saved: {id, text, attachments, replyTo}. A refused one goes back into the input
	property var _sentComment: null
	// Highlighted message (temporarily set when scrolling to a reply-to source)
	property string _highlightedMessageId: ""
	// ID of message currently being edited inline ("" = none)
	property string _editingMessageId: ""
	// Attachment ids marked for removal while editing a comment, but not yet
	// committed - applied on Save, discarded on Cancel so a stray click on
	// the "x" icon does not permanently delete the attachment.
	property var _editPendingRemovedAttachmentIds: []
	// Guards the programmatic checkState flips used to show a confirmation
	// dialog before locking a ticket (see editLockedCB.onCheckStateChanged),
	// so those flips don't re-enter the same handler.
	property bool __lockCheckboxSuppressHandler: false
	// Transient "Saved" feedback next to the Properties header - field
	// changes there (type/priority/status/assignees/lock) push instantly
	// with no other feedback, so users can't tell if a click registered.
	property string _propsSavedHint: ""
	// Chat feedback
	property string _chatActionHint: ""
	property bool _exportChatCopiedState: false
	readonly property int chatHintDurationMs: 2000
	readonly property int chatHintHeightPx: 28
	readonly property int minCommentInputHeightPx: Style.controlHeightM - 10
	// Messages an author writes shortly one after another share the header with the name and the time
	readonly property int groupedMessagesIntervalMs: 5 * 60 * 1000
	
	// The ticket is not open to the user any more: what was read before stays visible, nothing can be changed
	// The ticket in front of the user, empty while it is hidden: its notifications are read at once and do not pop up
	readonly property string shownTicketId: ticketEditor.visible && Qt.application.state === Qt.ApplicationActive && !ticketEditor.isNewIssue ? String(ticketEditor.ticketData.m_id) : ""
	property string __toldTicketId: ""

	onShownTicketIdChanged: ticketEditor.__tellShownTicket(ticketEditor.shownTicketId)
	Component.onDestruction: ticketEditor.__tellShownTicket("")

	function __tellShownTicket(ticketId) {
		if (ticketEditor.__toldTicketId !== "") {
			Events.sendEvent("NotificationSubjectShown", {"subjectTypeId": "SupportTicket", "subjectId": ticketEditor.__toldTicketId, "shown": false})
		}
		ticketEditor.__toldTicketId = ticketId
		if (ticketId !== "") {
			Events.sendEvent("NotificationSubjectShown", {"subjectTypeId": "SupportTicket", "subjectId": ticketId, "shown": true})
		}
	}

	readonly property bool accessLost: !!ticketEditor.representationController && ticketEditor.representationController.accessLost === true
	// The last ticket read named the user as an assignee
	property bool __isAssigned: false
	readonly property string __accessLostText: ticketEditor.__isAssigned
			? qsTr("You are no longer assigned to this ticket, so it is not open to you any more.")
			: qsTr("This ticket is no longer open to you.")
	
	signal commentSubmitted(string commentText)

	// Every saved change of the ticket, own or of another user, may add entries to its history
	Connections {
		target: ticketEditor.representationController

		function onUpdateDocumentFailed(documentId, message){
			ticketEditor.__takeBackComment()
		}

		function onDocumentUpdated(documentId){
			ticketEditor._sentComment = null
			historyPanel.refresh()
			ticketEditor.__checkAssignment(ticketEditor.ticketData)

			// New tickets are not persisted until explicitly saved (see
			// OnUpdateTicketFromRepresentation on the server), so "Saved" would
			// be misleading here - only show it once the ticket actually exists.
			if (!ticketEditor.isNewIssue) {
				ticketEditor._propsSavedHint = qsTr("Saved")
				propsSavedHintTimer.restart()
			}
		}

		function onRepresentationUpdated(documentId, representation){
			historyPanel.refresh()
			ticketEditor.__checkAssignment(representation)
		}
	}

	onAccessLostChanged: {
		if (ticketEditor.accessLost) {
			PopupManager.addWarningMessage(ticketEditor.__accessLostText, true)
		}
	}

	// Tells an assignee who was removed that the ticket can only be read and commented now
	function __checkAssignment(ticket) {
		let assigneeIds = ticket.m_assigneeIds || []
		let isAssigned = false
		for (let i = 0; i < assigneeIds.length; ++i) {
			if (ticketEditor.isSameUserId(assigneeIds[i], ticketEditor.currentUserId)) {
				isAssigned = true
			}
		}

		if (ticketEditor.__isAssigned && !isAssigned && !ticketEditor.canEdit) {
			PopupManager.addInfoMessage(qsTr("You are no longer assigned to this ticket. You can still read it and comment on it."), true)
		}
		ticketEditor.__isAssigned = isAssigned
	}

	function __readOnlyNotice() {
		if (ticketEditor.canComment) {
			return qsTr("This ticket is locked. Comments cannot be added or changed.")
		}
		if (ticketEditor.accessLost) {
			return ticketEditor.__accessLostText + " " + qsTr("You see it as it was before.")
		}
		return qsTr("You have read-only access to this ticket. Only the reporter, assignees, and administrators can edit.")
	}

	onTicketDataChanged: {
		descriptionAutoSaveTimer.stop()
		// Typing before updateGui must already be bound to the new ticket, else updateModel skips it.
		editDescriptionInput.syncFromTicket()
		try {
			commentsFlick.showTicket(ticketData ? String(ticketData.m_id || "") : "")
		}
		catch (err) {
			console.warn("TicketEditor: Failed to place the comments after ticket refresh:", err)
		}
	}
	
	onIsNewIssueChanged: {
		doUpdateGui()
	}
	
	function formatTimestamp(isoStr) {
		if (!isoStr) return ""
		var d = new Date(isoStr)
		if (isNaN(d.getTime())) return isoStr
		return d.toLocaleDateString(Qt.locale(), "d MMM yyyy") + " " + d.toLocaleTimeString(Qt.locale(), "HH:mm")
	}
	
	function formatCommentHtml(content) {
		if (!content) return ""
		return content
		.replace(/&/g, "&amp;")
		.replace(/</g, "&lt;")
		.replace(/>/g, "&gt;")
		.replace(/"/g, "&quot;")
		.replace(/'/g, "&#39;")
		.replace(/\\n/g, "<br>")
		.replace(/\n/g, "<br>")
	}

	// Convert literal \n sequences to real newlines (for plain-text editing)
	function __unescapeNewlines(content) {
		if (!content) return ""
		return String(content).replace(/\\n/g, "\n")
	}

	// Convert real newlines back to literal \n sequences (for server storage)
	function __escapeNewlines(text) {
		if (!text) return ""
		return String(text).replace(/\n/g, "\\n")
	}

	function normalizeUserId(userId) {
		if (userId === undefined || userId === null)
			return ""
		return String(userId).trim().replace(/[{}]/g, "").toLowerCase()
	}

	function isSameUserId(leftId, rightId) {
		return normalizeUserId(leftId) === normalizeUserId(rightId)
	}

	function isImageAttachment(fileName) {
		if (!fileName) return false
		var lower = String(fileName).toLowerCase()
		return lower.endsWith(".png") || lower.endsWith(".jpg") || lower.endsWith(".jpeg")
				|| lower.endsWith(".gif") || lower.endsWith(".bmp") || lower.endsWith(".webp")
				|| lower.endsWith(".svg")
	}

	function copyTextToClipboard(text, successHint) {
		if (!text || String(text).length === 0) return
		clipboardProxy.text = String(text)
		clipboardProxy.selectAll()
		clipboardProxy.copy()
		clipboardProxy.select(0, 0)
		ticketEditor._chatActionHint = successHint || qsTr("Copied to clipboard")
		chatHintTimer.restart()
	}

	function getCollectionCount(collection) {
		if (!collection) return 0
		if (collection.length !== undefined) return collection.length
		if (collection.count !== undefined) return collection.count
		return 0
	}

	function getCollectionItem(collection, index) {
		if (!collection) return null
		if (collection.length !== undefined) return collection[index]
		if (collection.get) {
			var wrapped = collection.get(index)
			return wrapped && wrapped.item ? wrapped.item : wrapped
		}
		return null
	}

	function formatChatExportText() {
		var tabSep = "\t"
		var lines = []
		lines.push(qsTr("Ticket Comments Export"))
		if (ticketData && ticketData.m_number) {
			lines.push(qsTr("Ticket #") + String(ticketData.m_number))
		}
		lines.push("")
		if (!ticketData || !ticketData.m_comments) {
			lines.push(qsTr("No comments"))
			return lines.join("\n")
		}

		for (var i = 0; i < ticketData.m_comments.count; i++) {
			var wrapper = ticketData.m_comments.get(i)
			var item = wrapper ? wrapper.item : null
			if (!item) continue

			var linePrefix = String(i + 1) + "."
			lines.push(linePrefix + tabSep + ticketEditor.formatTimestamp(item.m_timestamp) + tabSep + (item.m_userName || qsTr("Unknown")))
			var contentText = String(item.m_content || "")
			var contentLines = contentText.replace(/\r\n/g, "\n").replace(/\r/g, "\n").split("\n")
			var isContentEmpty = contentLines.length === 0 || (contentLines.length === 1 && contentLines[0].length === 0)
			if (isContentEmpty) {
				lines.push(tabSep + qsTr("Message") + tabSep)
			} else {
				lines.push(tabSep + qsTr("Message") + tabSep + contentLines[0])
				for (var c = 1; c < contentLines.length; c++) {
					lines.push(tabSep + tabSep + contentLines[c])
				}
			}

			if (item.m_replyToId && item.m_replyToId.length > 0) {
				lines.push(tabSep + "↳" + tabSep + (item.m_replyToUserName || qsTr("Unknown")) + tabSep + (item.m_replyToContent || ""))
			}

			var attachments = item.m_attachments || []
			var attachmentCount = ticketEditor.getCollectionCount(attachments)
			for (var a = 0; a < attachmentCount; a++) {
				var att = ticketEditor.getCollectionItem(attachments, a)
				if (!att) continue
				lines.push(tabSep + qsTr("Attachment") + tabSep + (att.m_fileName || qsTr("file")) + tabSep + (att.m_preview || ""))
			}
			lines.push("")
		}

		return lines.join("\n")
	}

	// commentsThread.count reflects the raw m_comments model, which still
	// contains soft-deleted items (deleteComment() only sets m_deleted, it
	// never removes the element) - the header badge/label and the "no
	// comments" placeholder need the count of comments actually shown.
	// What a quote shows of a message: its text, or the names of its files if it has none
	function __quotedText(message) {
		if (message.m_content) return String(message.m_content)

		let names = []
		let count = message.m_attachments ? message.m_attachments.count : 0
		for (let i = 0; i < count; ++i) {
			names.push(message.m_attachments.get(i).item.m_fileName || qsTr("file"))
		}
		return names.join(", ")
	}

	function __replyQuote(message) {
		if (message.m_replyToContent) return String(message.m_replyToContent)

		for (let i = 0; i < ticketData.m_comments.count; ++i) {
			let source = ticketData.m_comments.get(i).item
			if (source.m_id === message.m_replyToId && source.m_deleted !== true) return ticketEditor.__quotedText(source)
		}
		return qsTr("The message was deleted")
	}

	// An edited message has a header of its own, it carries the mark
	function isGroupedWithPrevious(messageIndex) {
		if (!ticketData || !ticketData.m_comments) return false
		let message = ticketData.m_comments.get(messageIndex).item
		if (!message || message.m_edited === true) return false

		for (let i = messageIndex - 1; i >= 0; --i) {
			let previous = ticketData.m_comments.get(i).item
			if (!previous || previous.m_deleted === true) continue

			return ticketEditor.isSameUserId(previous.m_userId, message.m_userId)
					&& new Date(message.m_timestamp) - new Date(previous.m_timestamp) < ticketEditor.groupedMessagesIntervalMs
		}
		return false
	}

	function visibleCommentsCount() {
		if (!ticketData || !ticketData.m_comments) return 0
		var n = 0
		for (var i = 0; i < ticketData.m_comments.count; i++) {
			var item = ticketData.m_comments.get(i).item
			if (item && !item.m_deleted) n++
		}
		return n
	}

	function chatParticipants() {
		var out = []
		var seen = {}
		if (!ticketData || !ticketData.m_comments) return out
		for (var i = 0; i < ticketData.m_comments.count; i++) {
			var item = ticketData.m_comments.get(i).item
			if (!item) continue
			var uid = String(item.m_userId || "")
			if (!uid || seen[uid]) continue
			seen[uid] = true
			out.push({ id: uid, name: String(item.m_userName || "") })
		}
		return out
	}
	
	function __takeBackComment() {
		let sent = ticketEditor._sentComment
		ticketEditor._sentComment = null
		if (!sent) return

		setBlockingUpdateModel(true)
		for (let i = 0; ticketData && ticketData.m_comments && i < ticketData.m_comments.count; ++i) {
			let comment = ticketData.m_comments.get(i).item
			if (comment.m_id === sent.id) {
				comment.enableNotifications = false
				comment.m_deleted = true
				comment.enableNotifications = true
			}
		}
		setBlockingUpdateModel(false)

		if (commentInputField.text === "") {
			commentInputField.text = sent.text
		}
		ticketEditor.pendingAttachments = sent.attachments.concat(ticketEditor.pendingAttachments)
		ticketEditor._replyToMessage = sent.replyTo
	}

	function addComment(commentText, attachmentsList) {
		if ((!commentText || commentText.length === 0) && (!attachmentsList || attachmentsList.length === 0))
			return
		if (!ticketData)
			return
		
		commentsFlick.followsEnd = true
		setBlockingUpdateModel(true)
		var userId = AuthorizationController.getUserId()
		var userName = AuthorizationController.userTokenProvider.login || ""
		var now = new Date().toISOString()
		
		if (!ticketData.hasComments()){
			ticketData.emplaceComments()
		}
		
		let newItem = ticketData.createCommentsArrayElement()
		if (!newItem){
			setBlockingUpdateModel(false)
			return
		}
		
		newItem.m_userId = userId
		newItem.m_userName = userName
		newItem.m_timestamp = now
		newItem.m_content = commentText || ""
		newItem.m_reactions = []
		// Set replyToId if replying to a message
		if (ticketEditor._replyToMessage && ticketEditor._replyToMessage.id) {
			newItem.m_replyToId = String(ticketEditor._replyToMessage.id)
			newItem.m_replyToContent = String(ticketEditor._replyToMessage.content || "")
			newItem.m_replyToUserName = String(ticketEditor._replyToMessage.userName || "")
		}
		if (attachmentsList && attachmentsList.length > 0) {
			newItem.emplaceAttachments()
			for (var i = 0; i < attachmentsList.length; i++) {
				var attObj = attachmentsList[i]
				var att = newItem.createAttachmentsArrayElement()
				att.m_id = String(attObj.id || "")
				att.m_fileName = String(attObj.fileName || "")
				att.m_preview = "../../files/" + String(attObj.id || "")
				newItem.m_attachments.addElement(att)
			}
		}
		ticketData.m_comments.addElement(newItem)

		let localId = "local-" + Date.now().toString(36) + Math.random().toString(36).slice(2, 8)
		ticketEditor._sentComment = {"id": localId, "text": commentText || "", "attachments": attachmentsList || [], "replyTo": ticketEditor._replyToMessage}
		
		setBlockingUpdateModel(false)
		ticketData.modelChanged([])

		// Assign a temporary local ID to the newly-added comment so that
		// subsequent doUpdateModel() calls (e.g. assignee change) do not
		// re-send it as a new message. The server skips comments that
		// already have an ID set.
		// Suppress notifications during this assignment to avoid triggering
		// a second UpdateTicketFromRepresentation request.
		setBlockingUpdateModel(true)
		newItem.enableNotifications = false
		newItem.m_id = localId
		newItem.enableNotifications = true
		setBlockingUpdateModel(false)
		ticketEditor.commentSubmitted(commentText)
	}

	// Edit an existing comment in-place. The comment is located by its
	// server-assigned id; the new content and an "edited" marker are written
	// to the in-memory model, and modelChanged() pushes the change to the
	// server which performs the actual edit via IChatService::EditMessage.
	function editComment(messageId, newContent) {
		if (!messageId || !ticketData || !ticketData.m_comments) return
		setBlockingUpdateModel(true)
		for (var i = 0; i < ticketData.m_comments.count; i++) {
			var item = ticketData.m_comments.get(i).item
			if (!item) continue
			if (String(item.m_id || "") === String(messageId)) {
				item.m_content = String(newContent || "")
				item.m_edited = true
				break
			}
		}
		setBlockingUpdateModel(false)
		ticketData.modelChanged([])
	}

	// Mark an existing comment as deleted. The deleted flag is propagated to
	// the server via modelChanged() → updateDocumentFromRepresentation(),
	// where IChatService::DeleteMessage physically removes the message;
	// locally the message is hidden immediately so the UI feels responsive.
	function deleteComment(messageId) {
		if (!messageId || !ticketData || !ticketData.m_comments) return
		setBlockingUpdateModel(true)
		for (var i = 0; i < ticketData.m_comments.count; i++) {
			var item = ticketData.m_comments.get(i).item
			if (!item) continue
			if (String(item.m_id || "") === String(messageId)) {
				item.m_deleted = true
				break
			}
		}
		setBlockingUpdateModel(false)
		ticketData.modelChanged([])
	}

	// Remove an attachment from an existing comment by attachment id. The
	// change is local-only; the server update happens when the user clicks
	// Save in the inline editor, which calls editComment() → modelChanged().
	// Called once per pending removal when the user confirms Save (see the
	// inline comment editor below) - never directly from the "x" icon,
	// so that Cancel can discard pending removals without having touched
	// the actual model.
	function removeCommentAttachment(messageId, attachmentId) {
		if (!messageId || !attachmentId || !ticketData || !ticketData.m_comments) return
		setBlockingUpdateModel(true)
		for (var i = 0; i < ticketData.m_comments.count; i++) {
			var item = ticketData.m_comments.get(i).item
			if (!item) continue
			if (String(item.m_id || "") === String(messageId)) {
				if (item.m_attachments) {
					for (var j = 0; j < item.m_attachments.count; j++) {
						var att = item.m_attachments.get(j).item
						if (att && String(att.m_id || "") === String(attachmentId)) {
							item.m_attachments.removeElement(j)
							item.m_edited = true
							break
						}
					}
				}
				break
			}
		}
		setBlockingUpdateModel(false)
	}
	
	// Upload attachment file to the server via HTTP POST.
	// On success, adds {id, preview} to pendingAttachments.
	// The types the attach dialog offers; a browser lets the user choose any other file too
	readonly property var attachmentExtensions: ["png", "jpg", "jpeg", "gif", "bmp", "svg", "webp"]

	function canAttach(fileName) {
		let extension = String(fileName).split(".").pop().toLowerCase()
		return ticketEditor.attachmentExtensions.indexOf(extension) >= 0
	}

	function __attachmentRefused(fileName, status) {
		console.error("Attachment upload failed: " + status)
		if (status === 413) {
			PopupManager.addErrorMessage(qsTr("\"%1\" is too large to be attached. Attach a smaller picture.").arg(fileName), true)
		} else {
			PopupManager.addErrorMessage(qsTr("\"%1\" could not be attached. Please try again.").arg(fileName), true)
		}
	}

	function uploadAttachment(fileObj, fileName, localPreview) {
		if (!ticketEditor.canAttach(fileName)) {
			PopupManager.addWarningMessage(qsTr("\"%1\" cannot be attached. Only pictures can: PNG, JPG, GIF, BMP, SVG or WebP.").arg(fileName), true)
			return
		}

		ticketEditor.uploadsInProgress++
		
		if (Qt.platform.os === "web") {
			// Web: read binary data with FileReader and POST to /files/<name>
			var reader = new FileReader()
			reader.readAsArrayBuffer(fileObj)
			reader.onload = function() {
				var xhr = new XMLHttpRequest()
				xhr.open("POST", "../../files/" + encodeURIComponent(fileName))
				xhr.onreadystatechange = function() {
					if (xhr.readyState === XMLHttpRequest.DONE) {
						ticketEditor.uploadsInProgress--
						if (xhr.status === 200) {
							var attachmentId = xhr.responseText.trim()
							var arr = ticketEditor.pendingAttachments.slice()
							arr.push({id: attachmentId, fileName: fileName, preview: "../../files/" + attachmentId})
							ticketEditor.pendingAttachments = arr
						} else {
							ticketEditor.__attachmentRefused(fileName, xhr.status)
						}
					}
				}
				xhr.send(reader.result)
			}
			reader.onerror = function() {
				ticketEditor.uploadsInProgress--
				console.error("Failed to read attachment file: " + fileName)
				PopupManager.addErrorMessage(qsTr("\"%1\" could not be read.").arg(fileName), true)
			}
		} else {
			// Native: read file with FileIO and POST binary data
			attachmentFileIO.source = localPreview
			var fileData = attachmentFileIO.read()
			var xhr = new XMLHttpRequest()
			xhr.open("POST", "../../files/" + encodeURIComponent(fileName))
			xhr.onreadystatechange = function() {
				if (xhr.readyState === XMLHttpRequest.DONE) {
					ticketEditor.uploadsInProgress--
					if (xhr.status === 200) {
						var attachmentId = xhr.responseText.trim()
						var arr = ticketEditor.pendingAttachments.slice()
						arr.push({id: attachmentId, fileName: fileName, preview: "../../files/" + attachmentId})
						ticketEditor.pendingAttachments = arr
					} else {
						ticketEditor.__attachmentRefused(fileName, xhr.status)
					}
				}
			}
			xhr.send(fileData)
		}
	}
	
	// Display name of a context entity type ("Devices" -> "Hardware"); the id when it is unknown.
	function entityTypeName(typeId) {
		for (var i = 0; i < entityTypeModel.getItemsCount(); i++) {
			if (String(entityTypeModel.getData("id", i)) === String(typeId)) {
				return String(entityTypeModel.getData("name", i))
			}
		}
		return String(typeId)
	}

	// --- Helper: find ComboBox index by "id" field ---
	function findComboIndex(combo, targetId, fallback) {
		if (combo.model) {
			for (let i = 0; i < combo.model.getItemsCount(); i++) {
				if (combo.model.getData("id", i) === targetId) {
					return i
				}
			}
		}
		return fallback
	}

	// Server ISO timestamp -> "dd.MM.yyyy" for DateInput; only the date part is meaningful.
	function isoToInputDate(isoStr) {
		if (!isoStr || String(isoStr).length < 10) return ""
		var s = String(isoStr)
		return s.slice(8, 10) + "." + s.slice(5, 7) + "." + s.slice(0, 4)
	}

	// "dd.MM.yyyy" -> UTC midnight ISO, so the stored date does not shift with the client time zone.
	// The project of a ticket about an installed product is the project of that product, not a choice.
	// Returns true if the shown project was changed.
	function applyProjectOfInstalledProduct() {
		if (!ticketEditor.projectFromInstalledProduct) {
			return false
		}
		var projectId = editInstalledProductCB.getFieldValue(editInstalledProductCB.selectedId, ticketEditor.installedProductsProjectField)
		if (projectId === undefined || projectId === editProjectCB.selectedId) {
			return false
		}
		editProjectCB.selectedId = projectId
		return true
	}

	function inputDateToIso(dateStr) {
		if (!dateStr || String(dateStr).length !== 10) return ""
		var s = String(dateStr)
		return s.slice(6, 10) + "-" + s.slice(3, 5) + "-" + s.slice(0, 2) + "T00:00:00.000Z"
	}

	function setScheduleInput(dateInputItem, isoStr) {
		var value = isoToInputDate(isoStr)
		if (value === "") {
			dateInputItem.inputItem.text = ""
			dateInputItem.dateStr = ""
		}
		else {
			dateInputItem.setDateAsString(value)
		}
	}
	
	function updateGui() {
		// Not while the title is being edited: updateGui runs on every model change, and
		// assigning here mid-edit throws away what is being typed.
		if (!ticketEditor._titleEditing){
			editTitleInput.text = ticketData.m_title || ""
		}
		editDescriptionInput.syncFromTicket()
		editTypeCB.currentIndex = findComboIndex(editTypeCB, ticketData.m_ticketType, 1)
		editPriorityCB.currentIndex = findComboIndex(editPriorityCB, ticketData.m_priority, 1)
		editStatusCB.currentIndex = findComboIndex(editStatusCB, ticketData.m_status, 0)
		editWorkflowStatusCB.currentIndex = findComboIndex(editWorkflowStatusCB, ticketData.m_workflowStatus, 0)
		setScheduleInput(editStartDateInput, ticketData.m_startDate)
		setScheduleInput(editDueDateInput, ticketData.m_dueDate)
		editProjectCB.selectedId = ticketData.m_projectId ? String(ticketData.m_projectId) : ""
		editInstalledProductCB.selectedId = ticketData.m_installedProductId ? String(ticketData.m_installedProductId) : ""
		applyProjectOfInstalledProduct()
		editStateReasonCB.currentIndex = findComboIndex(editStateReasonCB, ticketData.m_stateReason, 0)
		editLockReasonInput.text = ticketData.m_lockReason || ""
		// Model-driven flip: must not raise the lock confirmation dialog.
		ticketEditor.__lockCheckboxSuppressHandler = true
		editLockedCB.checkState = ticketData.m_locked ? Qt.Checked : Qt.Unchecked
		ticketEditor.__lockCheckboxSuppressHandler = false
		
		// Populate entity type model from server-provided data
		entityTypeModel.clear()
		if (ticketData && ticketData.m_entityTypes) {
			var types = ticketData.m_entityTypes
			for (var t = 0; t < types.count; t++) {
				var typeItem = types.get(t).item
				if (typeItem) {
					var idx = entityTypeModel.insertNewItem()
					entityTypeModel.setData("id", typeItem.m_id, idx)
					entityTypeModel.setData("name", typeItem.m_name, idx)
				}
			}
		}
		
		// Load entity references from ticket data
		var refs = []
		if (ticketData.hasEntityReferences && ticketData.hasEntityReferences()) {
			var entityRefs = ticketData.m_entityReferences
			if (entityRefs) {
				for (var r = 0; r < entityRefs.count; r++) {
					var refItem = entityRefs.get(r).item
					if (refItem) {
						var linkPath = ""
						if (refItem.m_entityLink && refItem.m_entityLink.m_url && refItem.m_entityLink.m_url.m_path) {
							linkPath = String(refItem.m_entityLink.m_url.m_path)
						}
						refs.push({
									  entityType: String(refItem.m_entityType || ""),
									  entityId: String(refItem.m_entityId || ""),
									  displayName: String(refItem.m_displayName || ""),
									  entityLinkPath: linkPath
								  })
					}
				}
			}
		}
		ticketEditor.pendingEntityRefs = refs
		ticketEditor._entityRefsChanged = true
		
		// Load assignees from ticket data (carrying id and name directly from server)
		var assigns = []
		if (ticketData.hasAssignees && ticketData.hasAssignees()) {
			var assigneesModel = ticketData.m_assignees
			if (assigneesModel) {
				for (var a = 0; a < assigneesModel.count; a++) {
					var item = assigneesModel.get(a).item
					if (item) {
						var aId = String(item.m_id || "")
						var aName = String(item.m_name || "")
						if (aName !== "" && aName !== aId) {
							ticketEditor.__userNameCache[aId] = aName
						}
						assigns.push({id: aId, name: aName || aId})
					}
				}
			}
		}
		else if (ticketData.m_assigneeIds) {
			var aIds = ticketData.m_assigneeIds || []
			for (var a = 0; a < aIds.length; a++) {
				var aId = aIds[a]
				var cachedName = ticketEditor.__userNameCache[aId]
				assigns.push({id: aId, name: cachedName || aId})
			}
		}
		ticketEditor.pendingAssignees = assigns
		ticketEditor._assigneesChanged = false
	}
	
	function updateModel() {
		ticketData.m_title = editTitleInput.text
		editDescriptionInput.writeToTicket()
		ticketData.m_locked = editLockedCB.checkState === Qt.Checked
		ticketData.m_lockReason = editLockReasonInput.text
		ticketData.emplaceAssignees()
		for (var a = 0; a < ticketEditor.pendingAssignees.length; a++) {
			var assigneeItem = ticketData.createAssigneesArrayElement()
			assigneeItem.m_id = String(ticketEditor.pendingAssignees[a].id || "")
			assigneeItem.m_name = String(ticketEditor.pendingAssignees[a].name || "")
			ticketData.m_assignees.addElement(assigneeItem)
		}
		ticketData.m_assigneeIds = ticketEditor.pendingAssignees.map(function(a) { return a.id })
		
		if (ticketEditor.isNewIssue) {
			ticketData.m_reporterId = AuthorizationController.getUserId()
		}
		
		if (editTypeCB.model && editTypeCB.currentIndex >= 0) {
			ticketData.m_ticketType = editTypeCB.model.getData("id", editTypeCB.currentIndex)
		}
		if (editPriorityCB.model && editPriorityCB.currentIndex >= 0) {
			ticketData.m_priority = editPriorityCB.model.getData("id", editPriorityCB.currentIndex)
		}
		if (editStatusCB.model && editStatusCB.currentIndex >= 0) {
			ticketData.m_status = editStatusCB.model.getData("id", editStatusCB.currentIndex)
		}
		if (editWorkflowStatusCB.model && editWorkflowStatusCB.currentIndex >= 0) {
			ticketData.m_workflowStatus = editWorkflowStatusCB.model.getData("id", editWorkflowStatusCB.currentIndex)
		}
		if (ticketEditor.showSchedule){
			ticketData.m_startDate = inputDateToIso(editStartDateInput.inputItem.text)
			ticketData.m_dueDate = inputDateToIso(editDueDateInput.inputItem.text)
		}
		if (ticketEditor.projectsCommandId !== ""){
			ticketData.m_projectId = editProjectCB.selectedId
		}
		if (ticketEditor.installedProductsCommandId !== ""){
			ticketData.m_installedProductId = editInstalledProductCB.selectedId
		}
		if (editStateReasonCB.model && editStateReasonCB.currentIndex >= 0) {
			ticketData.m_stateReason = editStateReasonCB.model.getData("id", editStateReasonCB.currentIndex)
		}

		// Save entity references to ticket data only when they actually changed
		if (ticketEditor._entityRefsChanged) {
			ticketEditor._entityRefsChanged = false
			ticketData.emplaceEntityReferences()
			for (var r = 0; r < ticketEditor.pendingEntityRefs.length; r++) {
				var ref = ticketEditor.pendingEntityRefs[r]
				var refItem = ticketData.createEntityReferencesArrayElement()
				refItem.m_entityType = String(ref.entityType || "")
				refItem.m_entityId = String(ref.entityId || "")
				refItem.m_displayName = String(ref.displayName || "")
				// Build ObjectLink with navigation path
				refItem.emplaceEntityLink()
				refItem.m_entityLink.m_id = String(ref.entityId || "")
				refItem.m_entityLink.m_typeId = String(ref.typeId || ref.entityType || "")
				refItem.m_entityLink.m_name = String(ref.displayName || "")
				refItem.m_entityLink.emplaceUrl()
				refItem.m_entityLink.m_url.m_scheme = "applink"
				refItem.m_entityLink.m_url.m_path = String(ref.entityLinkPath || "")
				ticketData.m_entityReferences.addElement(refItem)
			}
		}
	}
	
	// --- Shared data providers and models ---

	TextEdit {
		id: clipboardProxy
		width: 0
		height: 0
		visible: false
		readOnly: true
	}

	Timer {
		id: chatHintTimer
		interval: ticketEditor.chatHintDurationMs
		repeat: false
		onTriggered: ticketEditor._chatActionHint = ""
	}

	Timer {
		id: propsSavedHintTimer
		interval: ticketEditor.chatHintDurationMs
		repeat: false
		onTriggered: ticketEditor._propsSavedHint = ""
	}

	Timer {
		id: exportChatBtnStateTimer
		interval: 2000
		repeat: false
		onTriggered: ticketEditor._exportChatCopiedState = false
	}
	
	readonly property TicketEnumNames enumNames: TicketEnumNames {}

	TreeItemModel {
		id: ticketTypeModel
		Component.onCompleted: enumNames.fillModel(ticketTypeModel, enumNames.ticketTypes)
	}

	TreeItemModel {
		id: priorityModel
		Component.onCompleted: enumNames.fillModel(priorityModel, enumNames.priorities)
	}

	TreeItemModel {
		id: statusModel
		Component.onCompleted: enumNames.fillModel(statusModel, enumNames.statuses)
	}

	TreeItemModel {
		id: workflowStatusModel
		Component.onCompleted: enumNames.fillModel(workflowStatusModel, enumNames.workflowStatuses)
	}

	TreeItemModel {
		id: stateReasonModel
		Component.onCompleted: enumNames.fillModel(stateReasonModel, enumNames.stateReasons)
	}

	TreeItemModel {
		id: entityTypeModel
	}
	
	// ================================================================
	// Modern SaaS-level 2-column layout: LEFT (3 cards) + RIGHT (chat)
	// Chat dominates; left panel is compact and structured
	// ================================================================

	Item {
		id: editView
		anchors.fill: parent
		
		// Layout constants
		readonly property real contentMaxWidth: 800
		readonly property real cardPadding: 16
		readonly property real cardRadius: Style.radiusM
		readonly property string cardColor: Style.baseColor
		readonly property string cardBorderColor: Style.borderColor
		// Unfocused input border. Appending an alpha to "#rrggbb" gave "#rrggbbaa", which Qt reads
		// as "#aarrggbb" - a yellow border.
		readonly property string cardBorderColorFaded: Style.inputBorderColor
		readonly property string pageBgColor: Style.backgroundColor2
		readonly property string accentColor: Style.imagingToolsAccentColor
		readonly property string labelColor: Style.textColor
		readonly property real avatarSize: 36
		readonly property real accentDividerHeight: 2
		readonly property real badgeHeight: 22
		// Tag/chip fill: neutral, so link text in a chip keeps its contrast on both themes.
		readonly property string accentBgLight: Style.neutralSubtleColor
		readonly property string accentBorderLight: Style.borderColor
		readonly property string accentBadgeBg: Style.selectedColor
		readonly property string chatBgColor: Style.baseColor
		readonly property string bubbleColor: Style.selectedColor
		readonly property string otherBubbleColor: Style.alternateBaseColor
		readonly property string myBubbleColor: Style.selectedColor
		readonly property string sectionLabelColor: Style.subtitleColor
		readonly property string timestampColor: Style.inactiveTextColor
		readonly property real columnGap: Style.spacingL
		readonly property real avatarOverlap: -8
		readonly property int maxVisibleParticipants: 5
		readonly property real bubbleWidthRatio: 0.86
		readonly property real bubbleMaxWidth: 680
		readonly property real imageAttachmentWidth: 132
		readonly property real imageAttachmentHeight: 96
		readonly property real fileAttachmentMaxWidth: 240
		readonly property real fileAttachmentHeight: 44
		readonly property string focusedAttachmentBgColor: Style.selectedColor
		readonly property string imageAttachmentBgColor: Style.alternateBaseColor
		readonly property string fileAttachmentBgColor: Style.alternateBaseColor
		readonly property string chatHintBgColor: editView.cardColor
		// A long history or description pushes the comments down, they keep a usable height and the page scrolls
		readonly property real commentsMinHeight: 320
		// Fixed widths for top groups (left = Title/Desc/Context and Messages, right = Properties)
		readonly property real detailsWidth: 700
		readonly property real propertiesWidth: 320

		// ==================== LEFT-ALIGNED CONTAINER ====================
		CustomScrollbar {
			id: pageScrollbar
			z: parent.z + 1
			anchors.right: parent.right
			anchors.top: pageFlickable.top
			anchors.bottom: pageFlickable.bottom
			secondSize: Style.marginM
			targetItem: pageFlickable
		}

		Flickable {
			id: pageFlickable
			anchors.fill: parent
			contentWidth: width
			contentHeight: panelsContainer.height + Style.marginXL * 2
			flickableDirection: Flickable.VerticalFlick
			boundsBehavior: Flickable.StopAtBounds
			clip: true
		}

		Item {
			id: panelsContainer
			parent: pageFlickable.contentItem
			readonly property real requiredHeight: ticketEditor.isNewIssue
				? topRow.height
				: Math.max(topRow.height + editView.columnGap + editView.commentsMinHeight, propertiesCard.height)
			x: Style.marginXL
			y: Style.marginXL
			width: pageFlickable.width - Style.marginXL * 2
			height: Math.max(pageFlickable.height - Style.marginXL * 2, requiredHeight)
			
			// ==================== TOP ROW: Title/Desc + Properties (independent heights) ====================
			Item {
				id: topRow
				anchors.top: parent.top
				anchors.left: parent.left
				anchors.right: parent.right
				// Height = only detailsCard (Title/Desc). Properties is independent and may extend below.
				// For new tickets: stack properties below details (single left-aligned group), so include both heights.
				height: ticketEditor.isNewIssue ? (detailsCard.height + editView.columnGap + propertiesCard.height) : detailsCard.height
				
				// LEFT: Title + Description (Context moved to Properties card)
				Item {
					id: leftTopWrapper
					anchors.left: parent.left
					anchors.top: parent.top
					readonly property real _propW: Math.min(editView.propertiesWidth, Math.max(220, parent.width * 0.4))
					width: ticketEditor.isNewIssue
						? Math.min(editView.detailsWidth, Math.max(280, parent.width))
						: Math.min(editView.detailsWidth, Math.max(280, parent.width - _propW - editView.columnGap))
					height: detailsCard.height
					
					Rectangle {
						id: detailsCard
						width: parent.width
						height: detailsCardCol.height + editView.cardPadding * 2
						radius: editView.cardRadius
						color: editView.cardColor
						border.color: editView.cardBorderColor
						border.width: 1
						
						Column {
							id: detailsCardCol
							x: editView.cardPadding
							y: editView.cardPadding
							width: parent.width - editView.cardPadding * 2
							spacing: Style.spacingM
							
							// Title display/edit row — H1, page anchor
							Row {
								id: titleDisplayRow
								visible: !ticketEditor._titleEditing
								width: parent.width
								spacing: Style.spacingS
								
								Text {
									textFormat: Text.PlainText
									text: ticketEditor.isNewIssue ? qsTr("New Ticket") : "#" + (ticketEditor.ticketData ? ticketEditor.ticketData.m_number : "") + "  " + editTitleInput.text
									font.pixelSize: Style.fontSizeXXL
									font.bold: true
									color: Style.textColor
									elide: Text.ElideRight
									width: parent.width - titleEditBtn.width - titleBadgeRow.width - Style.spacingS * 3
									anchors.verticalCenter: parent.verticalCenter
								}
								
								Row {
									id: titleBadgeRow
									spacing: Style.spacingXS
									anchors.verticalCenter: parent.verticalCenter
									
									TicketBadge {
										visible: !ticketEditor.isNewIssue
										badgeType: "status"
										value: editStatusCB.currentIndex
									}
									
									TicketBadge {
										visible: !ticketEditor.isNewIssue && editStateReasonCB.currentIndex > 0
										badgeType: "stateReason"
										value: editStateReasonCB.currentIndex
									}
								}
								
								ToolButton {
									id: titleEditBtn
									objectName: "EditTitleButton"
									visible: ticketEditor.canEditCoreTicketFields
									width: visible ? 28 : 0
									height: width
									anchors.verticalCenter: parent.verticalCenter
									tooltipText: qsTr("Edit title")
									iconSource: "qrc:/" + Style.getIconPath("Icons/Edit", Icon.State.On, Icon.Mode.Normal)
									onClicked: {
										editTitleInput.oldText = editTitleInput.text
										ticketEditor.__titleEditOpening = true
										ticketEditor._titleEditing = true
										titleEditFocusTimer.start()
									}

									Timer {
										id: titleEditFocusTimer
										interval: 1
										repeat: false
										onTriggered: {
											editTitleInput.forceActiveFocus()
											ticketEditor.__titleEditOpening = false
										}
									}
								}
							}
							
							// Title edit row
							Row {
								id: titleEditRow
								visible: ticketEditor._titleEditing
								width: parent.width
								spacing: Style.spacingS
								
								Column {
									id: titleColumn
									width: ticketEditor.isNewIssue ? parent.width : parent.width - titleConfirmBtn.width - titleCloseBtn.width - 2*Style.spacingS
									spacing: 4

									Text {
										text: qsTr("Title") + " *"
										font.pixelSize: Style.fontSizeM
										font.bold: true
										color: editView.sectionLabelColor
										visible: ticketEditor.isNewIssue
									}
									
									CustomTextField {
										id: editTitleInput
										objectName: "TitleInput"
										width: titleColumn.width
										height: Style.controlHeightM
										placeHolderText: qsTr("Enter ticket title...")
										readOnly: !ticketEditor.canEditCoreTicketFields
										onActiveFocusChanged: {
											// Only auto-close on blur if nothing was typed - never silently
											// discard an in-progress edit; that requires the explicit
											// Close (x) or Confirm (✓) button below.
											if (!activeFocus && ticketEditor._titleEditing && !ticketEditor.isNewIssue && !ticketEditor.__titleEditOpening
													&& !titleCloseBtn.activeFocus && !titleConfirmBtn.activeFocus
													&& editTitleInput.text === editTitleInput.oldText) {
												ticketEditor._titleEditing = false
											}
										}
										onAccepted: {
											editTitleInput.closeEditing()
											ticketEditor.doUpdateModel()
										}
										onCancelled: editTitleInput.closeEditing()
										onEditingFinished: {
											if (ticketEditor.isNewIssue){
												ticketEditor.doUpdateModel()
											}
										}

										property string oldText

										// The title of a new ticket stays editable
										function closeEditing() {
											if (ticketEditor.isNewIssue) {
												return
											}
											ticketEditor._titleEditing = false
											titleEditBtn.forceActiveFocus()
										}
									}
								}

								ToolButton {
									id: titleCloseBtn
									objectName: "CancelTitleButton"
									visible: !ticketEditor.isNewIssue
									width: visible ? 28 : 0
									height: width
									anchors.verticalCenter: parent.verticalCenter
									tooltipText: qsTr("Cancel")
									iconSource: "qrc:/" + Style.getIconPath("Icons/Close", Icon.State.On, Icon.Mode.Normal)
									onClicked: {
										editTitleInput.text = ticketEditor.ticketData ? ticketEditor.ticketData.m_title : editTitleInput.oldText
										editTitleInput.oldText = ""
										editTitleInput.cancelled()
									}
								}

								ToolButton {
									id: titleConfirmBtn
									objectName: "ConfirmTitleButton"
									visible: !ticketEditor.isNewIssue
									width: visible ? 28 : 0
									height: width
									anchors.verticalCenter: parent.verticalCenter
									tooltipText: qsTr("Apply")
									iconSource: "qrc:/" + Style.getIconPath("Icons/Ok", Icon.State.On, Icon.Mode.Normal)
									onClicked: {
										editTitleInput.accepted()
									}
								}
							}
							
							// ---------- Description ----------
							Column {
								width: parent.width
								spacing: 4
								
								CollapsibleSectionHeader {
									title: qsTr("Description")
									textColor: editView.sectionLabelColor
									expanded: ticketEditor.descriptionExpanded
									onToggled: ticketEditor.descriptionExpanded = !ticketEditor.descriptionExpanded
								}

								// Folded: the first line only; a click unfolds it
								Text {
									visible: !ticketEditor.descriptionExpanded
									width: parent.width
									text: editDescriptionInput.text.length > 0 ? editDescriptionInput.text.split("\n")[0] : qsTr("No description")
									elide: Text.ElideRight
									maximumLineCount: 1
									textFormat: Text.PlainText
									font.pixelSize: Style.fontSizeM
									color: Style.inactiveTextColor

									MouseArea {
										anchors.fill: parent
										cursorShape: Qt.PointingHandCursor
										onClicked: ticketEditor.descriptionExpanded = true
									}
								}

								Rectangle {
									visible: ticketEditor.descriptionExpanded
									// Test instrumentation: this bordered box (Flickable+raw TextEdit, not
									// the standard CustomTextField wrapper) had no objectName pair at all;
									// the container needs one so gui.fill()'s own container-then-nested-
									// TextInput lookup can resolve it (see editDescriptionInput's own
									// "TextInput" objectName below). Inert.
									objectName: "DescriptionInput"
									id: descriptionBox
									width: parent.width
									height: Math.min(220, Math.max(50, editDescriptionInput.contentHeight)) + Style.paddingM * 2
									radius: Style.textFieldRadius
									border.color: editDescriptionInput.activeFocus ? Style.focusRingColor : editView.cardBorderColorFaded
									border.width: 1
									color: ticketEditor.canEditCoreTicketFields ? Style.inputBackgroundColor : Style.alternateBaseColor

									Image {
										z: 2
										anchors.top: parent.top
										anchors.right: parent.right
										anchors.topMargin: Style.paddingS
										anchors.rightMargin: Style.paddingS
										width: Style.iconSizeS
										height: width
										source: "qrc:/" +Style.getIconPath("Icons/Lock", Icon.State.On, Icon.Mode.Normal)
										sourceSize.width: width
										sourceSize.height: height
										visible: !ticketEditor.canEditCoreTicketFields
									}
									
									Flickable {
										id: descriptionFlick
										anchors.fill: parent
										anchors.margins: Style.paddingM
										anchors.rightMargin: Style.paddingM + Style.marginM
										contentWidth: width
										contentHeight: editDescriptionInput.height
										clip: true
										boundsBehavior: Flickable.StopAtBounds
										onHeightChanged: Qt.callLater(editDescriptionInput.ensureCursorVisible)
										
										TextEdit {
											id: editDescriptionInput
											objectName: "TextInput"
											width: descriptionFlick.width
											height: Math.max(50, contentHeight)
											font.pixelSize: Style.fontSizeM
											color: Style.textColor
											wrapMode: TextEdit.Wrap
											textFormat: TextEdit.PlainText
											readOnly: ticketEditor.readOnly || !ticketEditor.canEditCoreTicketFields
											onEditingFinished: editDescriptionInput.saveDraft()
											activeFocusOnTab: !editDescriptionInput.readOnly
											onActiveFocusChanged: {
												if (editDescriptionInput.activeFocus) {
													Functions.showInView(descriptionBox, Style.marginM)
												}
											}

											// Tab leaves the text instead of typing a tab character
											Keys.onTabPressed: {
												let next = editDescriptionInput.nextItemInFocusChain(true)
												if (next) {
													event.accepted = true
													next.forceActiveFocus()
												}
											}

											property var loadedTicket: null
											property string loadedText: ""

											Component.onCompleted: editDescriptionInput.syncFromTicket()

											function hasDraft() {
												return editDescriptionInput.loadedTicket !== null && editDescriptionInput.loadedTicket === ticketEditor.ticketData && editDescriptionInput.text !== editDescriptionInput.loadedText
											}

											function syncFromTicket() {
												let ticket = ticketEditor.ticketData
												if (!ticket) {
													return
												}

												let description = ticket.m_description || ""
												// A representation refresh can arrive while the autosave debounce is running.
												if (!editDescriptionInput.readOnly && editDescriptionInput.hasDraft() && description !== editDescriptionInput.text) {
													return
												}

												descriptionAutoSaveTimer.stop()
												editDescriptionInput.loadedTicket = ticket
												editDescriptionInput.loadedText = description
												if (editDescriptionInput.text !== description) {
													editDescriptionInput.text = description
												}
											}

											function writeToTicket() {
												if (editDescriptionInput.readOnly || !editDescriptionInput.hasDraft()) {
													return
												}

												descriptionAutoSaveTimer.stop()
												editDescriptionInput.loadedText = editDescriptionInput.text
												ticketEditor.ticketData.m_description = editDescriptionInput.loadedText
											}

											function saveDraft() {
												if (!editDescriptionInput.readOnly && editDescriptionInput.hasDraft()) {
													ticketEditor.doUpdateModel()
												}
											}

											onTextChanged: {
												if (!ticketEditor.guiIsBlocked() && !editDescriptionInput.readOnly && editDescriptionInput.hasDraft()) {
													descriptionAutoSaveTimer.restart()
												} else {
													descriptionAutoSaveTimer.stop()
												}
											}

											Timer {
												id: descriptionAutoSaveTimer
												interval: 1000
												repeat: false
												onTriggered: editDescriptionInput.saveDraft()
											}

											onCursorRectangleChanged: Qt.callLater(editDescriptionInput.ensureCursorVisible)
											onActiveFocusChanged: Qt.callLater(editDescriptionInput.ensureCursorVisible)

											function ensureCursorVisible() {
												if (!editDescriptionInput.activeFocus || descriptionFlick.height <= 0) {
													return
												}

												let cursor = editDescriptionInput.cursorRectangle
												let offset = descriptionFlick.contentY
												if (cursor.y < offset) {
													offset = cursor.y
												} else if (cursor.y + cursor.height > offset + descriptionFlick.height) {
													offset = cursor.y + cursor.height - descriptionFlick.height
												}

												let maximum = Math.max(0, descriptionFlick.contentHeight - descriptionFlick.height)
												descriptionFlick.contentY = Math.max(0, Math.min(offset, maximum))
											}

											Text {
												anchors.fill: parent
												text: qsTr("Describe the issue...")
												color: Style.inactiveTextColor
												font.pixelSize: Style.fontSizeM
												visible: editDescriptionInput.text.length === 0
											}
										}
									}
									
									CustomScrollbar {
										id: descriptionScrollV
										z: parent.z + 1
										anchors.right: parent.right
										anchors.rightMargin: 2
										anchors.top: parent.top
										anchors.bottom: parent.bottom
										anchors.topMargin: 2
										anchors.bottomMargin: 2
										secondSize: Style.marginM
										targetItem: descriptionFlick
										visible: descriptionFlick.contentHeight > descriptionFlick.height
									}
								}
							}

							TicketHistoryPanel {
								id: historyPanel
								visible: !ticketEditor.isNewIssue
								width: parent.width
								ticketId: (ticketEditor.ticketData && !ticketEditor.isNewIssue) ? String(ticketEditor.ticketData.m_id || "") : ""
								canAddResult: ticketEditor.canEdit
								onResultAdded: {
									if (!ticketEditor.ticketData){
										return
									}

									// The mutation already saved these fields. Update only those fields, without
									// saving the document again or replacing any unsaved edits from this editor.
									ticketEditor.setBlockingUpdateModel(true)
									try {
										if (workflowStatus !== ""){
											ticketEditor.ticketData.m_workflowStatus = workflowStatus
											editWorkflowStatusCB.currentIndex = ticketEditor.findComboIndex(editWorkflowStatusCB, workflowStatus, editWorkflowStatusCB.currentIndex)
										}
										if (ticketStatus !== ""){
											ticketEditor.ticketData.m_status = ticketStatus
											editStatusCB.currentIndex = ticketEditor.findComboIndex(editStatusCB, ticketStatus, editStatusCB.currentIndex)
										}
										if (stateReason !== ""){
											ticketEditor.ticketData.m_stateReason = stateReason
											editStateReasonCB.currentIndex = ticketEditor.findComboIndex(editStateReasonCB, stateReason, editStateReasonCB.currentIndex)
										}
									}
									finally {
										ticketEditor.setBlockingUpdateModel(false)
									}
								}
							}
							
						}
					}
				} // leftTopWrapper
				
				// RIGHT: Properties (top-right group, narrow, attached to leftTopWrapper.right)
				// For new tickets: stacked below leftTopWrapper at same width, left-aligned (single group).
				Item {
					id: rightTopWrapper
					anchors.left: ticketEditor.isNewIssue ? parent.left : leftTopWrapper.right
					anchors.leftMargin: ticketEditor.isNewIssue ? 0 : editView.columnGap
					anchors.top: ticketEditor.isNewIssue ? leftTopWrapper.bottom : parent.top
					anchors.topMargin: ticketEditor.isNewIssue ? editView.columnGap : 0
					width: ticketEditor.isNewIssue
						? leftTopWrapper.width
						: Math.min(editView.propertiesWidth, Math.max(220, parent.width - leftTopWrapper.width - editView.columnGap))
					height: propertiesCard.height
					
					Rectangle {
						id: propertiesCard
						width: parent.width
						height: propsCardCol.height + editView.cardPadding * 2
						radius: editView.cardRadius
						color: editView.cardColor
						border.color: editView.cardBorderColor
						border.width: 1
						
						Column {
							id: propsCardCol
							x: editView.cardPadding
							y: editView.cardPadding
							width: parent.width - editView.cardPadding * 2
							spacing: Style.spacingL
							
							Row {
								width: parent.width
								spacing: Style.spacingS

								Text {
									text: qsTr("Properties")
									font.pixelSize: Style.fontSizeL
									font.bold: true
									color: Style.textColor
								}

								Text {
									visible: ticketEditor._propsSavedHint.length > 0
									anchors.verticalCenter: parent.verticalCenter
									text: ticketEditor._propsSavedHint
									font.pixelSize: Style.fontSizeS
									color: Style.inactiveTextColor
								}
							}

							// Row 1: Type then Priority (stacked vertically in narrow Properties card)
							Column {
								width: parent.width
								spacing: Style.spacingL
								
								Column {
									width: parent.width
									spacing: 4
									
									Text {
										text: qsTr("Type")
										font.pixelSize: Style.fontSizeM
										color: editView.sectionLabelColor
									}
									
									ComboBox {
										id: editTypeCB
										objectName: "TicketTypeCombo"
										width: parent.width
										height: Style.buttonHeightM
										currentIndex: 1
										model: ticketTypeModel
										changeable: ticketEditor.canEditCoreTicketFields
										onCurrentIndexChanged: ticketEditor.doUpdateModel()
									}
								}
								
								Column {
									width: parent.width
									spacing: 4
									
									Text {
										text: qsTr("Priority")
										font.pixelSize: Style.fontSizeM
										color: editView.sectionLabelColor
									}
									
									ComboBox {
										id: editPriorityCB
										objectName: "TicketPriorityCombo"
										width: parent.width
										height: Style.buttonHeightM
										currentIndex: 1
										model: priorityModel
										changeable: ticketEditor.canEditCoreTicketFields
										onCurrentIndexChanged: ticketEditor.doUpdateModel()
									}
								}

								Column {
									// Kept for the status badge; the workflow status below drives Open/Closed on the server.
									visible: false
									width: parent.width
									spacing: 4
									
									Text {
										text: qsTr("Status")
										font.pixelSize: Style.fontSizeM
										color: editView.sectionLabelColor
									}
									
									ComboBox {
										id: editStatusCB
										objectName: "TicketStatusCombo"
										width: parent.width
										height: Style.buttonHeightM
										currentIndex: 0
										model: statusModel
										changeable: false
									}
								}

								Column {
									visible: !ticketEditor.isNewIssue
									width: parent.width
									spacing: 4

									Text {
										text: qsTr("Status")
										font.pixelSize: Style.fontSizeM
										color: editView.sectionLabelColor
									}

									ComboBox {
										id: editWorkflowStatusCB
										objectName: "TicketWorkflowStatusCombo"
										width: parent.width
										height: Style.buttonHeightM
										currentIndex: 0
										model: workflowStatusModel
										changeable: ticketEditor.canEdit
										onCurrentIndexChanged: ticketEditor.doUpdateModel()
									}
								}

								Column {
									visible: ticketEditor.showSchedule
									width: parent.width
									spacing: 4

									Text {
										text: qsTr("Start date")
										font.pixelSize: Style.fontSizeM
										color: editView.sectionLabelColor
									}

									DateInput {
										id: editStartDateInput
										objectName: "TicketStartDateInput"
										width: parent.width
										hasTitle: false
										canShowCurrentDate: false
										readOnly: !ticketEditor.canEditCoreTicketFields
										onDateChanged: ticketEditor.doUpdateModel()
									}

									Text {
										text: qsTr("Due date")
										font.pixelSize: Style.fontSizeM
										color: editView.sectionLabelColor
									}

									DateInput {
										id: editDueDateInput
										objectName: "TicketDueDateInput"
										width: parent.width
										hasTitle: false
										canShowCurrentDate: false
										readOnly: !ticketEditor.canEditCoreTicketFields
										onDateChanged: ticketEditor.doUpdateModel()
									}
								}
							}
						
							// What the ticket is about: a project and an installed product
							Column {
								visible: ticketEditor.projectsCommandId !== "" || ticketEditor.installedProductsCommandId !== ""
								width: parent.width
								spacing: 4

								Text {
									visible: editProjectCB.visible
									text: qsTr("Project")
									font.pixelSize: Style.fontSizeM
									color: editView.sectionLabelColor
								}

								CollectionComboBox {
									id: editProjectCB
									objectName: "TicketProjectCombo"
									visible: ticketEditor.projectsCommandId !== ""
									width: parent.width
									height: Style.buttonHeightM
									commandId: ticketEditor.projectsCommandId
									titleField: ticketEditor.projectsTitleField
									changeable: ticketEditor.canEditCoreTicketFields && !ticketEditor.projectFromInstalledProduct
									onEdited: ticketEditor.doUpdateModel()
								}

								Text {
									visible: editProjectCB.visible && ticketEditor.projectFromInstalledProduct
									width: parent.width
									text: qsTr("Set by the installed product")
									wrapMode: Text.Wrap
									font.pixelSize: Style.fontSizeS
									color: Style.inactiveTextColor
								}

								Text {
									visible: editInstalledProductCB.visible
									text: qsTr("Installed product")
									font.pixelSize: Style.fontSizeM
									color: editView.sectionLabelColor
								}

								CollectionComboBox {
									id: editInstalledProductCB
									objectName: "TicketInstalledProductCombo"
									visible: ticketEditor.installedProductsCommandId !== ""
									width: parent.width
									height: Style.buttonHeightM
									commandId: ticketEditor.installedProductsCommandId
									idField: ticketEditor.installedProductsIdField
									titleField: ticketEditor.installedProductsTitleField
									extraFields: ticketEditor.installedProductsProjectField !== "" ? [ticketEditor.installedProductsProjectField] : []
									changeable: ticketEditor.canEditCoreTicketFields
									onEdited: {
										ticketEditor.applyProjectOfInstalledProduct()
										ticketEditor.doUpdateModel()
									}
									// The list arrives after the ticket: take the project of its product then
									onLoaded: {
										if (ticketEditor.applyProjectOfInstalledProduct() && ticketEditor.canEditCoreTicketFields && !ticketEditor.guiIsBlocked()) {
											ticketEditor.doUpdateModel()
										}
									}
								}
							}

							// Row 2: Assignees (multi-select with chips)
							Column {
								visible: ticketEditor.showAssignees
								width: parent.width
								spacing: 4
								
								Item {
									width: parent.width
									height: Math.max(assigneesHeaderRow.height, addAssigneeBtn.height)
									
									Row {
										id: assigneesHeaderRow
										anchors.left: parent.left
										anchors.verticalCenter: parent.verticalCenter
										spacing: Style.spacingS
										
										Text {
											id: assigneesLabelText
											text: qsTr("Assignees")
											font.pixelSize: Style.fontSizeM
											font.bold: true
											color: editView.sectionLabelColor
											anchors.verticalCenter: parent.verticalCenter
										}
										
										Rectangle {
											visible: ticketEditor.pendingAssignees.length > 0
											width: assigneeCountLabel.contentWidth + Style.paddingS * 2
											height: editView.badgeHeight - 2
											radius: (editView.badgeHeight - 2) / 2
											color: editView.accentColor
											anchors.verticalCenter: parent.verticalCenter
											
											Text {
												id: assigneeCountLabel
												anchors.centerIn: parent
												text: ticketEditor.pendingAssignees.length
												font.pixelSize: Style.fontSizeM - 1
												font.bold: true
												color: Style.baseColor
											}
										}
									}
									
									LinkButton {
										id: addAssigneeBtn
										objectName: "AddAssigneeButton"
										anchors.right: parent.right
										anchors.verticalCenter: parent.verticalCenter
										visible: ticketEditor.canEditCoreTicketFields
										text: "+ " + qsTr("Add assignee")
										linkColor: editView.accentColor
										onClicked: {
											var known = []
											for (var j = 0; j < ticketEditor.pendingAssignees.length; j++) {
												var assignee = ticketEditor.pendingAssignees[j]
												known.push({ id: assignee.id, title: assignee.name || assignee.id })
											}
											var ids = []
											for (var i = 0; i < ticketEditor.pendingAssignees.length; i++)
												ids.push(ticketEditor.pendingAssignees[i].id)
											var point = addAssigneeBtn.mapToItem(null, 0, addAssigneeBtn.height)
											ModalDialogManager.openDialog(assigneeSelectComp, {
												"x": point.x,
												"y": point.y,
												"knownItems": known,
												"preselectedIds": ids
											})
										}
									}
								}
								
								Flow {
									id: assigneesFlow

									// Rows counted out rather than read from implicitHeight, which a Repeater-filled
									// positioner reports as zero in the web build.
									readonly property int chipHeight: 28
									readonly property int chipMaxWidth: 200
									readonly property int perRow: Math.max(1, Math.floor((width + spacing) / (chipMaxWidth + spacing)))
									readonly property int rows: Math.max(1, Math.ceil(ticketEditor.pendingAssignees.length / perRow))

									width: parent.width
									height: assigneesFlow.visible ? assigneesFlow.rows * assigneesFlow.chipHeight + (assigneesFlow.rows - 1) * spacing : 0
									clip: true
									spacing: Style.spacingXS
									visible: ticketEditor.pendingAssignees.length > 0
									
									Repeater {
										model: ticketEditor.pendingAssignees
										delegate: Rectangle {
											objectName: "AssigneeChip_" + index
											width: Math.min(assigneeChipText.implicitWidth + assigneeChipRemove.width + Style.paddingS * 3, assigneesFlow.chipMaxWidth)
											height: assigneesFlow.chipHeight
											radius: Style.radiusM
											color: editView.accentBgLight
											
											Text {
												id: assigneeChipText
												anchors.left: parent.left
												anchors.leftMargin: Style.paddingS + 2
												anchors.right: assigneeChipRemove.visible ? assigneeChipRemove.left : parent.right
												anchors.rightMargin: 2
												anchors.verticalCenter: parent.verticalCenter
												textFormat: Text.PlainText
												text: modelData.name || modelData.id
												font.pixelSize: Style.fontSizeM
												color: Style.textColor
												elide: Text.ElideRight
												maximumLineCount: 1
											}

											ToolButton {
												id: assigneeChipRemove
												objectName: "RemoveButton"
												visible: ticketEditor.canEditCoreTicketFields
												anchors.right: parent.right
												anchors.rightMargin: Style.spacingXS
												anchors.verticalCenter: parent.verticalCenter
												width: Style.iconSizeM
												height: width
												tooltipText: qsTr("Remove assignee")
												iconSource: "qrc:/" +Style.getIconPath("Icons/Close", Icon.State.On, Icon.Mode.Normal)
												decorator: Component {
													ToolButtonDecorator {
														radius: Style.buttonRadius
														icon.width: Style.iconSizeXXS
													}
												}
												onClicked: {
													ModalDialogManager.openDialog(confirmRemoveAssigneeDialogComp, {
														"assigneeIndex": index,
														"assigneeName": modelData.name || modelData.id
													})
												}
											}
										}
									}

									Component {
										id: confirmRemoveAssigneeDialogComp
										MessageDialog {
											title: qsTr("Remove assignee?")
											message: qsTr("%1 will be unassigned from this ticket.").arg(assigneeName)

											property int assigneeIndex: -1
											property string assigneeName: ""

											onFinished: {
												if (buttonId === Enums.yes && assigneeIndex >= 0 && assigneeIndex < ticketEditor.pendingAssignees.length) {
													var arr = ticketEditor.pendingAssignees.slice()
													arr.splice(assigneeIndex, 1)
													ticketEditor.pendingAssignees = arr
													ticketEditor._assigneesChanged = true
													ticketEditor.doUpdateModel()
												}
											}
										}
									}
								}
								
								Text {
									visible: ticketEditor.pendingAssignees.length === 0
									width: parent.width
									text: qsTr("No assignees")
									font.pixelSize: Style.fontSizeM
									color: Style.inactiveTextColor
									wrapMode: Text.WordWrap
								}
								
								// Assignee picker Component — opened via ModalDialogManager
								Component {
									id: assigneeSelectComp
									
									FilterableSelectPopup {
										dataProvider: FilterableSelectGqlDataProvider {
											collectionId: "Users"
											multiSelect: true
										}

										itemWidth: 280
										showCheckBox: true
										showSelectedGroup: true
										filterPlaceholder: qsTr("Type or choose a user")
										
										onSelectionChanged: {
											var arr = []
											for (var i = 0; i < selectedIds.length; i++) {
												var selId = selectedIds[i]
												var selName = dataProvider ? dataProvider.getSelectedItemText(selId) : ""
												if (!selName)
													selName = selId
												// Cache resolved name
												if (selName !== selId) ticketEditor.__userNameCache[selId] = selName
												arr.push({id: selId, name: selName})
											}
											ticketEditor.pendingAssignees = arr
											ticketEditor._assigneesChanged = true
										}
										
										Component.onDestruction: {
											if (ticketEditor._assigneesChanged) {
												ticketEditor.doUpdateModel()
											}
										}
									}
								}
							}
							
							// Hidden State Reason (data still tracked for model)
							ComboBox {
								id: editStateReasonCB
								visible: false
								width: 0
								height: 0
								currentIndex: 0
								model: stateReasonModel
								onCurrentIndexChanged: ticketEditor.doUpdateModel()
							}
							
							// ---------- Context / Entity References (in properties card) ----------
							Rectangle { width: parent.width; height: 1; color: editView.cardBorderColor; opacity: 0.4 }
							
							Column {
								id: contextCardCol
								width: parent.width
								spacing: Style.spacingS
								
								Item {
									width: parent.width
									height: Math.max(contextLabelText.height, addContextBtn.height)
									
									Row {
										anchors.left: parent.left
										anchors.verticalCenter: parent.verticalCenter
										spacing: Style.spacingS
									
										Text {
											id: contextLabelText
											text: qsTr("Context")
											font.pixelSize: Style.fontSizeM
											font.bold: true
											color: editView.sectionLabelColor
											anchors.verticalCenter: parent.verticalCenter
										}
										
										Rectangle {
											visible: ticketEditor.pendingEntityRefs.length > 0
											width: refCountLabel.contentWidth + Style.paddingS * 2
											height: editView.badgeHeight - 2
											radius: (editView.badgeHeight - 2) / 2
											color: editView.accentColor
											anchors.verticalCenter: parent.verticalCenter
									
											Text {
												id: refCountLabel
												anchors.centerIn: parent
												text: ticketEditor.pendingEntityRefs.length
												font.pixelSize: Style.fontSizeM - 1
												font.bold: true
												color: Style.baseColor
											}
										}
									}
									
									LinkButton {
										id: addContextBtn
										objectName: "AddContextButton"
										anchors.right: parent.right
										anchors.verticalCenter: parent.verticalCenter
										visible: ticketEditor.canEdit
										text: "+ " + qsTr("Add context")
										linkColor: editView.accentColor
										onClicked: {
											// Hangs under the link, right-aligned to it, so it does not cover the card.
											var point = addContextBtn.mapToItem(null, addContextBtn.width, addContextBtn.height + Style.spacingXS)
											var popupWidth = 320 + 2 * Style.marginL
											ModalDialogManager.openDialog(contextPickerDialogComp, {
												"x": Math.max(Style.marginS, point.x - popupWidth),
												"y": point.y
											})
										}
									}
								}
								
								// Entity chips (tags-style)
								Flow {
									id: contextFlow

									// Rows counted out rather than read from implicitHeight - see assigneesFlow above.
									readonly property int chipHeight: 28
									readonly property int chipMaxWidth: 260
									readonly property int perRow: Math.max(1, Math.floor((width + spacing) / (chipMaxWidth + spacing)))
									readonly property int rows: Math.max(1, Math.ceil(ticketEditor.pendingEntityRefs.length / perRow))

									width: parent.width
									height: contextFlow.visible ? contextFlow.rows * contextFlow.chipHeight + (contextFlow.rows - 1) * spacing : 0
									clip: true
									spacing: Style.spacingXS
									visible: ticketEditor.pendingEntityRefs.length > 0
									
									Repeater {
										model: ticketEditor.pendingEntityRefs
										delegate: Rectangle {
											objectName: "ContextChip_" + index
											readonly property int removeWidth: refRemoveBtn.visible ? refRemoveBtn.width + Style.paddingS : Style.spacingXS

											width: refLabelText.width + removeWidth + Style.paddingS * 2
											height: contextFlow.chipHeight
											radius: Style.radiusM
											color: editView.accentBgLight

											LinkButton {
												id: refLabelText
												anchors.left: parent.left
												anchors.leftMargin: Style.paddingS + 2
												anchors.verticalCenter: parent.verticalCenter
												enabled: !!modelData.entityLinkPath
												maximumWidth: contextFlow.chipMaxWidth - refRemoveBtn.width - Style.paddingS * 3
												text: (modelData.entityType ? ticketEditor.entityTypeName(modelData.entityType) + ": " : "") + (modelData.displayName || modelData.entityId || "")
												onClicked: NavigationController.navigate(modelData.entityLinkPath)
											}
											
											ToolButton {
												id: refRemoveBtn
												objectName: "RemoveButton"
												visible: ticketEditor.canEdit
												anchors.right: parent.right
												anchors.rightMargin: Style.spacingXS
												anchors.verticalCenter: parent.verticalCenter
												width: Style.iconSizeM
												height: width
												tooltipText: qsTr("Unlink")
												iconSource: "qrc:/" +Style.getIconPath("Icons/Close", Icon.State.On, Icon.Mode.Normal)
												decorator: Component {
													ToolButtonDecorator {
														radius: Style.buttonRadius
														icon.width: Style.iconSizeXXS
													}
												}
												onClicked: {
													ModalDialogManager.openDialog(confirmRemoveContextRefDialogComp, {
														"refIndex": index,
														"refName": modelData.displayName || modelData.entityId || ""
													})
												}
											}
										}
									}

									Component {
										id: confirmRemoveContextRefDialogComp
										MessageDialog {
											title: qsTr("Remove linked entity?")
											message: qsTr("%1 will be unlinked from this ticket.").arg(refName)

											property int refIndex: -1
											property string refName: ""

											onFinished: {
												if (buttonId === Enums.yes && refIndex >= 0 && refIndex < ticketEditor.pendingEntityRefs.length) {
													var arr = ticketEditor.pendingEntityRefs.slice()
													arr.splice(refIndex, 1)
													ticketEditor.pendingEntityRefs = arr
													ticketEditor._entityRefsChanged = true
													ticketEditor.doUpdateModel()
												}
											}
										}
									}
								}

								// Empty context placeholder
								Text {
									visible: ticketEditor.pendingEntityRefs.length === 0
									width: parent.width
									text: qsTr("No linked entities")
									font.pixelSize: Style.fontSizeM
									color: Style.inactiveTextColor
									wrapMode: Text.WordWrap
								}
							
								// Context picker — ComboBox + per-entity FilterableSelectPopup via Loader
								Component {
									id: contextPickerDialogComp

									PopupView {
										id: ctxWrapper

										property string selectedEntityTypeId: ""
										property bool __ctxReady: false
										readonly property int __popupWidth: 320
										readonly property int __maxHeight: 600

										width: __popupWidth + 2 * Style.marginL
										height: Math.min(ctxPopupItem.y + ctxPopupItem.height + Style.marginL, __maxHeight)
										readonly property bool hasTypes: entityTypeModel.getItemsCount() > 0
										// Content can be taller than __maxHeight once the combo box and
										// margins are subtracted; clip here (the common parent of ctxBg
										// and ctxPopupItem) so any overflow is cut at the rounded card's
										// edge instead of spilling past it.
										clip: true

										function started() {
											ctxWrapper.__ctxReady = false
											if (entityTypeModel.getItemsCount() > 0) {
												ctxWrapper.selectedEntityTypeId = entityTypeModel.getData("id", 0)
												ctxTypeCB.currentIndex = 0
											}
											ctxWrapper.__ctxReady = true
											// Trigger Loader (re)creation via sourceComponent swap
											if (ctxWrapper.selectedEntityTypeId !== "") {
												ctxPopupLoader.sourceComponent = null
												ctxPopupLoader.sourceComponent = ctxPopupComp
											}
										}

										function closePopup() {
											ModalDialogManager.closeDialog()
										}

										// Lifted when the list would run past the bottom of the window.
										function fitIntoWindow() {
											if (!ModalDialogManager.activeView) return
											var maxY = ModalDialogManager.activeView.height - ctxWrapper.height - Style.marginS
											if (ctxWrapper.y > maxY) {
												ctxWrapper.y = Math.max(Style.marginS, maxY)
											}
										}

										onHeightChanged: ctxWrapper.fitIntoWindow()
										onYChanged: ctxWrapper.fitIntoWindow()

										onSelectedEntityTypeIdChanged: {
											if (ctxWrapper.__ctxReady) {
												ctxPopupLoader.sourceComponent = null
												ctxPopupLoader.sourceComponent = ctxPopupComp
											}
										}

										// Unified background
										Rectangle {
											id: ctxBg
											anchors.fill: parent
											color: Style.baseColor
											radius: Style.radiusM
											border.width: 1
											border.color: Style.borderColor
										}

										MouseArea {
											anchors.fill: ctxBg
											onWheel: { wheel.accepted = true }
											onClicked: { mouse.accepted = true }
											onReleased: {}
											onPressAndHold: {}
											onPressed: {}
											onPositionChanged: {}
										}

										// Unified shadow
										DropShadow {
											anchors.fill: ctxBg
											z: ctxBg.z - 1
											horizontalOffset: 3
											verticalOffset: 3
											radius: Style.radiusM
											color: Style.shadowColor
											source: ctxBg
										}

										Item {
											id: ctxHeader
											anchors.left: parent.left
											anchors.leftMargin: Style.marginL
											anchors.right: parent.right
											anchors.rightMargin: Style.marginS
											anchors.top: parent.top
											anchors.topMargin: Style.marginS
											height: Style.controlHeightM

											Text {
												anchors.left: parent.left
												anchors.verticalCenter: parent.verticalCenter
												text: qsTr("Link context")
												font.family: Style.fontFamilyBold
												font.pixelSize: Style.fontSizeL
												color: Style.titleColor
											}

											ToolButton {
												objectName: "CloseContextPickerButton"
												anchors.right: parent.right
												anchors.verticalCenter: parent.verticalCenter
												width: Style.controlHeightS
												height: width
												tooltipText: qsTr("Close")
												iconSource: "qrc:/" + Style.getIconPath("Icons/Close", Icon.State.On, Icon.Mode.Normal)
												decorator: Component {
													ToolButtonDecorator {
														radius: Style.buttonRadius
														icon.width: Style.iconSizeXS
													}
												}
												onClicked: ctxWrapper.closePopup()
											}
										}

										Text {
											id: ctxTypeLabel
											anchors.left: parent.left
											anchors.leftMargin: Style.marginL
											anchors.right: parent.right
											anchors.rightMargin: Style.marginL
											anchors.top: ctxHeader.bottom
											anchors.topMargin: Style.marginS
											text: ctxWrapper.hasTypes ? qsTr("Entity type") : qsTr("No entity types can be linked to tickets yet.")
											font.pixelSize: Style.fontSizeS
											color: Style.subtitleColor
											wrapMode: Text.WordWrap
										}

										ComboBox {
											id: ctxTypeCB
											objectName: "ContextEntityTypeCombo"
											anchors.left: parent.left
											anchors.leftMargin: Style.marginL
											anchors.right: parent.right
											anchors.rightMargin: Style.marginL
											anchors.top: ctxTypeLabel.bottom
											anchors.topMargin: Style.spacingXS
											height: ctxWrapper.hasTypes ? Style.controlHeightM : 0
											visible: ctxWrapper.hasTypes
											model: entityTypeModel
											currentIndex: 0
											onCurrentIndexChanged: {
												if (!ctxWrapper.__ctxReady) return
												if (entityTypeModel.getItemsCount() > currentIndex && currentIndex >= 0) {
													var newTypeId = entityTypeModel.getData("id", currentIndex)
													if (ctxWrapper.selectedEntityTypeId !== newTypeId) {
														ctxWrapper.selectedEntityTypeId = newTypeId
													}
												}
											}
										}

										// Per-entity FilterableSelectPopup (recreated on entity type change)
										Component {
											id: ctxPopupComp

											FilterableSelectPopup {
												id: ctxInnerPopup

												embedded: true

												dataProvider: FilterableSelectGqlDataProvider {
													collectionId: ctxWrapper.selectedEntityTypeId
													multiSelect: true
												}

												itemWidth: ctxWrapper.__popupWidth
												showCheckBox: true
												showSelectedGroup: true
												filterPlaceholder: qsTr("Search entities...")

												onRequestClose: ctxWrapper.closePopup()

												onSelectionChanged: {
													var otherRefs = []
													for (var j = 0; j < ticketEditor.pendingEntityRefs.length; j++) {
														if (ticketEditor.pendingEntityRefs[j].entityType !== ctxWrapper.selectedEntityTypeId) {
															otherRefs.push(ticketEditor.pendingEntityRefs[j])
														}
													}
													for (var i = 0; i < selectedIds.length; i++) {
														var selId = selectedIds[i]
														var selName = dataProvider ? dataProvider.getSelectedItemText(selId) : ""
														if (!selName)
															selName = selId
														var selTypeId = dataProvider ? dataProvider.getSelectedItemTypeId(selId) : ""
														var linkPath = ctxWrapper.selectedEntityTypeId
																+ (selTypeId ? "/" + selTypeId : "")
																+ "/" + selId
														otherRefs.push({
															entityType: ctxWrapper.selectedEntityTypeId,
															entityId: selId,
															displayName: selName,
															entityLinkPath: linkPath,
															typeId: selTypeId
														})
													}
													ticketEditor.pendingEntityRefs = otherRefs
													ticketEditor._entityRefsChanged = true
													ticketEditor.doUpdateModel()
												}
											}
										}

										Item {
											id: ctxPopupItem
											anchors.left: parent.left
											anchors.leftMargin: Style.marginL
											anchors.right: parent.right
											anchors.rightMargin: Style.marginL
											anchors.top: ctxTypeCB.bottom
											anchors.topMargin: ctxWrapper.hasTypes ? Style.marginM : 0

											Loader {
												id: ctxPopupLoader
												width: parent.width
												onLoaded: {
													var preIds = []
													var knownItms = []
													for (var i = 0; i < ticketEditor.pendingEntityRefs.length; i++) {
														var ref = ticketEditor.pendingEntityRefs[i]
														if (ref.entityType === ctxWrapper.selectedEntityTypeId) {
															preIds.push(ref.entityId)
															knownItms.push({
																id: ref.entityId,
																title: ref.displayName || ref.entityId
															})
														}
													}
													ctxPopupItemConnections.target = item
													ctxPopupItem.height = item.height
													item.knownItems = knownItms
													item.preselectedIds = preIds
													item.started()
												}
											}
											Connections {
												id:ctxPopupItemConnections
												function onHeightChanged(){
													ctxPopupItem.height = ctxPopupLoader.item.height
												}
											}
										}

										Shortcut {
											sequence: "Escape"
											onActivated: ctxWrapper.closePopup()
										}
									}
								}
							}
							// Lock section (existing tickets only, reporter/admin only)
							Column {
								visible: !ticketEditor.isNewIssue && ticketEditor.canLock
								width: parent.width
								spacing: Style.spacingS
								
								Rectangle { width: parent.width; height: 1; color: editView.cardBorderColor; opacity: 0.4 }
								
								CheckBox {
									id: editLockedCB
									objectName: "LockIssueCheckBox"
									text: qsTr("Lock issue")
									enabled: ticketEditor.canLock
									onCheckStateChanged: {
										if (ticketEditor.__lockCheckboxSuppressHandler || ticketEditor.guiIsBlocked()) return
										if (checkState === Qt.Checked) {
											// Ask for confirmation before locking: revert the visual
											// state now, re-apply it if the user confirms.
											ticketEditor.__lockCheckboxSuppressHandler = true
											checkState = Qt.Unchecked
											ticketEditor.__lockCheckboxSuppressHandler = false
											ModalDialogManager.openDialog(confirmLockTicketDialogComp, {})
											return
										}
										ticketEditor.doUpdateModel()
									}
								}

								Component {
									id: confirmLockTicketDialogComp
									MessageDialog {
										title: qsTr("Lock this ticket?")
										message: qsTr("Locked tickets can no longer receive new comments. You can unlock it again later.")

										onFinished: {
											if (buttonId === Enums.yes) {
												ticketEditor.__lockCheckboxSuppressHandler = true
												editLockedCB.checkState = Qt.Checked
												ticketEditor.__lockCheckboxSuppressHandler = false
												ticketEditor.doUpdateModel()
											}
										}
									}
								}
								
								Column {
									width: parent.width
									spacing: 4
									visible: editLockedCB.checkState === Qt.Checked
									
									Text {
										text: qsTr("Lock Reason")
										font.pixelSize: Style.fontSizeM
										color: editView.sectionLabelColor
									}
									
									CustomTextField {
										id: editLockReasonInput
										objectName: "LockReasonInput"
										width: parent.width
										height: Style.controlHeightM
										placeHolderText: qsTr("Reason for locking")
										readOnly: !ticketEditor.canLock
										onEditingFinished: ticketEditor.doUpdateModel()
									}
								}
							}
						}
					}
				} // rightTopWrapper
			} // topRow
			
			// ==================== BOTTOM: Chat (same width as Title/Desc, below topRow) ====================
			Rectangle {
				id: commentsPanel
				visible: !ticketEditor.isNewIssue
				anchors.top: topRow.bottom
				anchors.topMargin: editView.columnGap
				anchors.bottom: parent.bottom
				anchors.left: parent.left
				width: leftTopWrapper.width
				radius: editView.cardRadius
				color: editView.cardColor
				border.color: editView.cardBorderColor
				border.width: 1
				clip: true
				
				// Chat header
				Rectangle {
					id: chatHeader
					anchors.top: parent.top
					anchors.topMargin: 1
					anchors.left: parent.left
					anchors.leftMargin: 1
					anchors.right: parent.right
					anchors.rightMargin: 1
					height: 48
					color: editView.cardColor
					radius: editView.cardRadius - 1
					
					// Bottom edge square-off
					Rectangle {
						anchors.left: parent.left
						anchors.right: parent.right
						anchors.bottom: parent.bottom
						height: editView.cardRadius
						color: editView.cardColor
					}
					
					Row {
						anchors.verticalCenter: parent.verticalCenter
						anchors.left: parent.left
						anchors.leftMargin: editView.cardPadding
						spacing: Style.spacingS
						
						Text {
							text: qsTr("Comments")
							font.pixelSize: Style.fontSizeL
							font.bold: true
							color: Style.textColor
							anchors.verticalCenter: parent.verticalCenter
						}
						
						Rectangle {
							visible: ticketEditor.visibleCommentsCount() > 0
							width: chatCountLabel.contentWidth + Style.paddingS * 2
							height: editView.badgeHeight
							radius: editView.badgeHeight / 2
							color: editView.accentColor
							anchors.verticalCenter: parent.verticalCenter
							
							Text {
								id: chatCountLabel
								anchors.centerIn: parent
								text: ticketEditor.visibleCommentsCount()
								font.pixelSize: Style.fontSizeM
								font.bold: true
								color: Style.baseColor
							}
						}
					}

					Row {
						anchors.right: parent.right
						anchors.rightMargin: editView.cardPadding
						anchors.verticalCenter: parent.verticalCenter
						spacing: Style.spacingL
						
						Row {
							id: participantsRow
							anchors.verticalCenter: parent.verticalCenter
							spacing: editView.avatarOverlap
							
							Repeater {
								model: ticketEditor.chatParticipants().slice(0, editView.maxVisibleParticipants)
								delegate: Rectangle {
									width: 26
									height: 26
									radius: 13
									border.width: 2
									border.color: editView.cardColor
									color: modelData.id === ticketEditor.currentUserId ? editView.accentColor : Style.inactiveTextColor
									
									Text {
										anchors.centerIn: parent
										textFormat: Text.PlainText
										text: modelData.name ? modelData.name.charAt(0).toUpperCase() : "?"
										font.pixelSize: Style.fontSizeM - 1
										font.bold: true
										color: Style.highlightedTextColor
									}
								}
							}
						}
						
						ToolButton {
							id: exportChatBtn
							anchors.verticalCenter: parent.verticalCenter
							tooltipText: qsTr("Copy the discussion")
							enabled: !ticketEditor._exportChatCopiedState
							iconSource: ticketEditor._exportChatCopiedState
										? "qrc:/" +Style.getIconPath("Icons/Ok", Icon.State.On, Icon.Mode.Normal)
										: "qrc:/" +Style.getIconPath("Icons/Copy", Icon.State.On, Icon.Mode.Normal)
							decorator: Component {
								ToolButtonDecorator {
									color: "transparent"
									icon.width: Style.iconSizeM
								}
							}
							onClicked: {
								ticketEditor.copyTextToClipboard(ticketEditor.formatChatExportText(), qsTr("Chat export copied"))
								ticketEditor._exportChatCopiedState = true
								exportChatBtnStateTimer.restart()
							}
						}
					}
				}
				
				CustomScrollbar {
					id: commentsScrollV
					z: parent.z + 1
					anchors.right: parent.right
					anchors.rightMargin: 2
					anchors.top: commentsFlick.top
					anchors.bottom: commentsFlick.bottom
					secondSize: Style.marginM
					targetItem: commentsFlick
					visible: commentsPanel.visible
				}

				Rectangle {
					visible: ticketEditor._chatActionHint.length > 0
					anchors.top: chatHeader.bottom
					anchors.topMargin: Style.spacingS
					anchors.horizontalCenter: parent.horizontalCenter
					radius: Style.radiusL
					height: ticketEditor.chatHintHeightPx
					width: chatHintText.contentWidth + Style.paddingM * 2
					color: editView.chatHintBgColor
					border.color: editView.cardBorderColor
					border.width: 1
					opacity: 0.97
					z: 3

					Text {
						id: chatHintText
						anchors.centerIn: parent
						text: ticketEditor._chatActionHint
						font.pixelSize: Style.fontSizeM - 1
						color: Style.textColor
					}
				}
				
				// Chat area with subtle tint
				Rectangle {
					anchors.top: chatHeader.bottom
					anchors.bottom: addCommentSection.visible ? addCommentSection.top
															  : lockNoticeRow.visible ? lockNoticeRow.top
																					  : parent.bottom
					anchors.left: parent.left
					anchors.leftMargin: 1
					anchors.right: parent.right
					anchors.rightMargin: 1
					color: editView.chatBgColor
				}
				
				Flickable {
					id: commentsFlick
					anchors.top: chatHeader.bottom
					anchors.topMargin: Style.spacingS
					anchors.bottom: addCommentSection.visible ? addCommentSection.top
															  : lockNoticeRow.visible ? lockNoticeRow.top
																					  : parent.bottom
					anchors.bottomMargin: Style.spacingS
					anchors.left: parent.left
					anchors.right: commentsScrollV.left
					anchors.rightMargin: Style.spacingS
					anchors.leftMargin: editView.cardPadding
					contentHeight: commentsMainCol.height + Style.spacingL
					boundsBehavior: Flickable.StopAtBounds
					clip: true

					// The newest message stays in view; a user who scrolled up to read keeps the place instead
					property bool followsEnd: true
					property real readingY: 0
					property string placedTicketId: ""

					// What keepPlace() did last: moves of the view that come from it or from a changed size are not the user's
					property real placedY: -1
					property real placedHeight: 0
					property real placedContentHeight: 0

					function showTicket(ticketId) {
						if (ticketId !== placedTicketId) {
							placedTicketId = ticketId
							followsEnd = true
						}
						keepPlace()
					}

					function keepPlace() {
						let end = Math.max(0, contentHeight - height)
						placedHeight = height
						placedContentHeight = contentHeight
						placedY = followsEnd ? end : Math.min(readingY, end)
						contentY = placedY
					}
					
					function scrollToMessage(msgId) {
						if (!msgId) return
						for (var i = 0; i < commentsThread.count; i++) {
							var item = commentsThread.itemAt(i)
							if (item && item.dataModel && item.dataModel.m_id === msgId) {
								var pos = item.mapToItem(commentsFlick.contentItem, 0, 0)
								var targetY = pos.y
								var maxY = Math.max(0, contentHeight - height)
								contentY = Math.min(Math.max(0, targetY - 20), maxY)
								ticketEditor._highlightedMessageId = msgId
								highlightClearTimer.restart()
								return
							}
						}
					}

					Timer {
						id: highlightClearTimer
						interval: 1500
						onTriggered: ticketEditor._highlightedMessageId = ""
					}

					onHeightChanged: keepPlace()
					onContentHeightChanged: keepPlace()
					onContentYChanged: {
						if (contentY === placedY || height !== placedHeight || contentHeight !== placedContentHeight) {
							return
						}

						placedY = -1
						readingY = contentY
						followsEnd = contentY >= contentHeight - height - 1
					}

					Column {
						id: commentsMainCol
						width: parent.width
						spacing: Style.spacingM
						
						Column {
							id: commentsListCol
							width: parent.width
							spacing: Style.spacingS
							
							Repeater {
								id: commentsThread
								model: ticketEditor.ticketData ? ticketEditor.ticketData.m_comments : 0
								
								delegate: Item {
									id: commentDelegate
									width: commentsListCol.width
									height: visible ? (commentBubbleCol.height + topGap) : 0
									visible: !(model.item.m_deleted === true)
									
									readonly property bool isMe: ticketEditor.isSameUserId(model.item.m_userId, ticketEditor.currentUserId)
									readonly property var dataModel: model.item
									readonly property bool isGroupedWithPrev: ticketEditor.isGroupedWithPrevious(index)
									readonly property int topGap: index === 0 ? 0 : (isGroupedWithPrev ? 2 : Style.spacingS)
									readonly property bool isEditingThis: ticketEditor._editingMessageId.length > 0
																		  && String(model.item.m_id || "") === ticketEditor._editingMessageId
									readonly property bool canEditOrDelete: isMe
																			&& ticketEditor.canComment
																			&& String(model.item.m_id || "").length > 0
																			&& !(ticketEditor.ticketData && ticketEditor.ticketData.m_locked)
									
									Column {
										id: commentBubbleCol
										y: commentDelegate.topGap
										width: parent.width
										spacing: 4
										
										// Chat bubble (contains avatar + name + timestamp + content)
										Rectangle {
											id: chatBubbleRect
											readonly property real maxBubbleWidth: Math.min(parent.width * editView.bubbleWidthRatio, editView.bubbleMaxWidth)
											readonly property bool isHighlighted: ticketEditor._highlightedMessageId.length > 0 && commentDelegate.dataModel.m_id === ticketEditor._highlightedMessageId
											width: maxBubbleWidth
											anchors.right: commentDelegate.isMe ? parent.right : undefined
											anchors.left: commentDelegate.isMe ? undefined : parent.left
											height: bubbleContent.height + Style.paddingM * 2
											radius: 12
											color: commentDelegate.isMe ? editView.myBubbleColor : editView.otherBubbleColor
											border.width: isHighlighted ? 2 : 0
											border.color: editView.accentColor

											// Highlight overlay when scrolling to a reply-to source
											Rectangle {
												anchors.fill: parent
												radius: parent.radius
												color: editView.accentColor
												opacity: chatBubbleRect.isHighlighted ? 0.15 : 0.0
											}
											
											Column {
												id: bubbleContent
												x: Style.paddingM
												y: Style.paddingM
												width: parent.width - Style.paddingM * 2
												spacing: Style.spacingS
												
												// Avatar + Name + Timestamp — for first message of group
												Row {
													spacing: Style.spacingS
													visible: !commentDelegate.isGroupedWithPrev
													height: visible ? editView.avatarSize : 0
													
													Rectangle {
														width: editView.avatarSize
														height: editView.avatarSize
														radius: editView.avatarSize / 2
														color: commentDelegate.isMe ? editView.accentColor : Style.inactiveTextColor
														
														Text {
															anchors.centerIn: parent
															textFormat: Text.PlainText
															text: model.item.m_userName ? model.item.m_userName.charAt(0).toUpperCase() : "?"
															font.pixelSize: Style.fontSizeM
															font.bold: true
															color: Style.highlightedTextColor
															font.family: Style.fontFamily
														}
													}
													
													Column {
														anchors.top: parent.top
														anchors.topMargin: 2
														width: bubbleContent.width - editView.avatarSize - Style.spacingS
														clip: true
														spacing: 2
														
														Text {
															width: parent.width
															textFormat: Text.PlainText
															text: commentDelegate.isMe ? qsTr("You") : (model.item.m_userName || qsTr("Unknown"))
															font.pixelSize: Style.fontSizeM
															font.bold: true
															color: Style.textColor
															elide: Text.ElideRight
														}
														
														Row {
															spacing: Style.spacingXS
															Text {
																objectName: "CommentTimestamp_" + index
																text: ticketEditor.formatTimestamp(model.item.m_timestamp)
																font.pixelSize: Style.fontSizeM - 1
																color: editView.timestampColor
															}
															Text {
																visible: model.item.m_edited === true
																text: "· " + qsTr("edited")
																font.pixelSize: Style.fontSizeM - 1
																font.italic: true
																color: editView.timestampColor
															}
														}
													}
												}
												
												// Reply-to indicator inside bubble (clickable to scroll to source)
												Rectangle {
													id: replyIndicator
													visible: (model.item.m_replyToId && model.item.m_replyToId.length > 0)
													width: parent.width
													height: replyBubbleCol.height + Style.paddingS
													radius: Style.radiusM
															color: replyIndicatorMA.containsMouse ? Style.selectedColor : Style.backgroundColor2
													MouseArea {
														id: replyIndicatorMA
														anchors.fill: parent
														hoverEnabled: true
														cursorShape: Qt.PointingHandCursor
														onClicked: commentsFlick.scrollToMessage(model.item.m_replyToId)
													}
													
													Column {
														id: replyBubbleCol
														x: Style.paddingS + 4
														y: Style.paddingS / 2
														width: parent.width - Style.paddingS * 2 - 4
														spacing: 1
														
														Row {
															spacing: Style.spacingXS
															
															Rectangle {
																width: 2
																height: parent.height
																radius: 1
																color: editView.accentColor
															}
															
															Column {
																spacing: 1
																
																Text {
																	textFormat: Text.PlainText
																	text: model.item.m_replyToUserName || ""
																	font.pixelSize: Style.fontSizeM - 1
																	font.bold: true
																	color: editView.accentColor
																	elide: Text.ElideRight
																}
																
																Text {
																	textFormat: Text.PlainText
																	text: replyIndicator.visible ? ticketEditor.__replyQuote(model.item) : ""
																	font.pixelSize: Style.fontSizeM - 1
																	color: Style.inactiveTextColor
																	elide: Text.ElideRight
																	maximumLineCount: 1
																	width: bubbleContent.width - Style.paddingS * 3
																}
															}
														}
													}
												}
												
												Text {
													id: commentBodyText
													width: parent.width
													textFormat: Text.StyledText
													text: ticketEditor.formatCommentHtml(model.item.m_content)
													font.pixelSize: Style.fontSizeM
													color: Style.textColor
													wrapMode: Text.Wrap
													visible: String(model.item.m_content || "").length > 0 && !commentDelegate.isEditingThis
													lineHeight: 1.45
												}

												// Inline edit field (replaces the body when editing this message)
												Column {
													visible: commentDelegate.isEditingThis
													width: parent.width
													spacing: Style.spacingXS

													Rectangle {
														width: parent.width
														height: Math.max(40, editMessageInput.contentHeight + Style.paddingS * 2)
														radius: Style.radiusM
														color: Style.baseColor
														border.width: 1
														border.color: editMessageInput.activeFocus ? Style.focusRingColor : Style.inputBorderColor

														TextEdit {
															id: editMessageInput
															anchors.fill: parent
															anchors.margins: Style.paddingS
															font.pixelSize: Style.fontSizeM
															color: Style.textColor
															wrapMode: TextEdit.Wrap
															textFormat: TextEdit.PlainText
															activeFocusOnTab: true
															text: ticketEditor.__unescapeNewlines(model.item.m_content)

															property string originalText: ""

															// Tab leaves the text instead of typing a tab character
															Keys.onTabPressed: {
																let next = editMessageInput.nextItemInFocusChain(true)
																if (next) {
																	event.accepted = true
																	next.forceActiveFocus()
																}
															}

															onVisibleChanged: {
																if (visible) {
																	text = ticketEditor.__unescapeNewlines(model.item.m_content)
																	originalText = text
																	editMessageFocusTimer.start()
																}
															}
															onActiveFocusChanged: {
																if (!activeFocus && commentDelegate.isEditingThis) {
																	editCancelOnBlurTimer.start()
																}
															}

															Timer {
																id: editMessageFocusTimer
																interval: 1
																repeat: false
																onTriggered: editMessageInput.forceActiveFocus()
															}

															// Close an untouched edit when focus leaves; short delay lets
															// Save/Cancel click handlers fire first. Typed text is never discarded silently.
															Timer {
																id: editCancelOnBlurTimer
																interval: 50
																repeat: false
																onTriggered: {
																	if (saveMessageButton.activeFocus || cancelMessageButton.activeFocus
																			|| editMessageInput.text !== editMessageInput.originalText || ticketEditor._editPendingRemovedAttachmentIds.length > 0) {
																		return
																	}
																	if (ticketEditor._editingMessageId.length > 0) {
																		ticketEditor._editingMessageId = ""
																		ticketEditor._editPendingRemovedAttachmentIds = []
																	}
																}
															}
														}
													}

													Row {
														spacing: Style.spacingS
														LinkButton {
															id: saveMessageButton
															objectName: "SaveCommentButton"
															text: qsTr("Save")
															font.bold: true
															linkColor: editView.accentColor
															onClicked: {
																editCancelOnBlurTimer.stop()
																var newText = ticketEditor.__escapeNewlines(editMessageInput.text)
																var msgId = model.item.m_id
																for (var i = 0; i < ticketEditor._editPendingRemovedAttachmentIds.length; i++) {
																	ticketEditor.removeCommentAttachment(msgId, ticketEditor._editPendingRemovedAttachmentIds[i])
																}
																ticketEditor._editPendingRemovedAttachmentIds = []
																ticketEditor._editingMessageId = ""
																ticketEditor.editComment(msgId, newText)
																commentInputField.forceActiveFocus()
															}
														}
														LinkButton {
															id: cancelMessageButton
															objectName: "CancelCommentButton"
															text: qsTr("Cancel")
															linkColor: Style.inactiveTextColor
															onClicked: {
																editCancelOnBlurTimer.stop()
																ticketEditor._editingMessageId = ""
																ticketEditor._editPendingRemovedAttachmentIds = []
																commentInputField.forceActiveFocus()
															}
														}
													}
												}
												
												Flow {
													width: parent.width
													spacing: Style.spacingS
													visible: (commentDelegate.dataModel.m_attachments && commentDelegate.dataModel.m_attachments.count > 0)

													Repeater {
														model: commentDelegate.dataModel.m_attachments || []
														delegate: Row {
															id: attachmentDelegate
															spacing: Style.spacingS
															readonly property string attachmentUrl: model.item.m_preview || ""
															// Hide attachments marked for removal in the current edit draft;
															// the actual removal only happens on Save (see ticketEditor._editPendingRemovedAttachmentIds).
															visible: ticketEditor._editPendingRemovedAttachmentIds.indexOf(String(model.item.m_id || "")) < 0

															LinkButton {
																text: model.item.m_fileName || qsTr("file")
																enabled: attachmentDelegate.attachmentUrl.length > 0
																linkColor: editView.accentColor
																onClicked: Qt.openUrlExternally(attachmentDelegate.attachmentUrl)
															}

															LinkButton {
																visible: commentDelegate.isEditingThis
																text: "\u2715"
																linkColor: Style.inactiveTextColor
																onClicked: {
																	var attId = String(model.item.m_id || "")
																	if (attId && ticketEditor._editPendingRemovedAttachmentIds.indexOf(attId) < 0) {
																		var arr = ticketEditor._editPendingRemovedAttachmentIds.slice()
																		arr.push(attId)
																		ticketEditor._editPendingRemovedAttachmentIds = arr
																	}
																}
															}
														}
													}
												}
												
												Row {
													spacing: Style.spacingM
													visible: !commentDelegate.isEditingThis

													LinkButton {
														objectName: "ReplyCommentButton"
														visible: ticketEditor.canComment
														text: qsTr("Reply")
														linkColor: Style.inactiveTextColor
														onClicked: {
															ticketEditor._replyToMessage = {
																id: model.item.m_id || "",
																userName: model.item.m_userName || qsTr("Unknown"),
																content: ticketEditor.__quotedText(model.item)
															}
															commentInputField.forceActiveFocus()
														}
													}

													LinkButton {
														objectName: "CopyCommentButton"
														visible: commentBodyText.text.length > 0
														text: qsTr("Copy")
														linkColor: Style.inactiveTextColor
														onClicked: ticketEditor.copyTextToClipboard(model.item.m_content || "", qsTr("Message copied"))
													}

													LinkButton {
														objectName: "EditCommentButton"
														visible: commentDelegate.canEditOrDelete
														text: qsTr("Edit")
														linkColor: Style.inactiveTextColor
														onClicked: {
															ticketEditor._editPendingRemovedAttachmentIds = []
															ticketEditor._editingMessageId = String(model.item.m_id || "")
														}
													}

													LinkButton {
														objectName: "DeleteCommentButton"
														visible: commentDelegate.canEditOrDelete
														text: qsTr("Delete")
														linkColor: Style.errorColor
														onClicked: ModalDialogManager.openDialog(confirmDeleteCommentDialogComp, {"messageId": String(model.item.m_id || "")})
													}
												}
											}
										}
									}
								}
							}

							Component {
								id: confirmDeleteCommentDialogComp
								MessageDialog {
									title: qsTr("Delete comment?")
									message: qsTr("This comment will be permanently deleted. You cannot undo this action.")

									property string messageId

									onFinished: {
										if (buttonId === Enums.yes && messageId !== "")
											ticketEditor.deleteComment(messageId)
									}
								}
							}

							// Empty comments placeholder
							Item {
								visible: ticketEditor.visibleCommentsCount() === 0
								width: parent.width
								height: commentsFlick.height - Style.spacingL * 2
								
								Column {
									anchors.centerIn: parent
									spacing: Style.spacingS
									
									Text {
										anchors.horizontalCenter: parent.horizontalCenter
										text: qsTr("No comments yet")
										font.pixelSize: Style.fontSizeL
										font.bold: true
										color: Style.inactiveTextColor
									}
									
									Text {
										anchors.horizontalCenter: parent.horizontalCenter
										text: qsTr("Be the first to leave a comment.")
										font.pixelSize: Style.fontSizeM
										color: Style.inactiveTextColor
									}
								}
							}
						}
					}
				}

				
				// ---- Fixed bottom: Add comment input ----
				Rectangle {
					id: addCommentSection
					visible: ticketEditor.canComment && (!ticketEditor.ticketData || !ticketEditor.ticketData.m_locked)
					anchors.bottom: parent.bottom
					anchors.bottomMargin: 1
					anchors.left: parent.left
					anchors.leftMargin: 1
					anchors.right: parent.right
					anchors.rightMargin: 1
					height: addCommentInnerCol.height + editView.cardPadding + 12
					color: editView.cardColor
					radius: editView.cardRadius - 1
					
					// Square-off top edge
					Rectangle {
						anchors.left: parent.left
						anchors.right: parent.right
						anchors.top: parent.top
						height: editView.cardRadius
						color: editView.cardColor
					}
					
					// Top border
					Rectangle {
						anchors.top: parent.top
						anchors.left: parent.left
						anchors.leftMargin: Style.marginL
						anchors.right: parent.right
						anchors.rightMargin: Style.marginL
						height: 1
						color: editView.cardBorderColor
						opacity: 0.4
					}
					
					Column {
						id: addCommentInnerCol
						anchors.left: parent.left
						anchors.right: parent.right
						anchors.bottom: parent.bottom
						anchors.leftMargin: editView.cardPadding
						anchors.rightMargin: editView.cardPadding
						anchors.bottomMargin: 12
						spacing: Style.spacingS
						
						// Reply-to indicator
						Rectangle {
							visible: ticketEditor._replyToMessage !== null
							width: parent.width
							height: replyRow.height + Style.paddingS * 2
							radius: Style.radiusM
							color: editView.accentBadgeBg
							border.color: editView.accentBorderLight
							border.width: 1
						
							Row {
								id: replyRow
								anchors.left: parent.left
								anchors.right: replyCloseBtn.left
								anchors.leftMargin: Style.paddingS
								anchors.verticalCenter: parent.verticalCenter
								spacing: Style.spacingXS
								
								Rectangle {
									width: 3
									height: parent.height
									radius: 1
									color: editView.accentColor
								}
						
								Column {
									width: parent.width - 3 - Style.spacingXS
									spacing: 1
									
									Text {
										textFormat: Text.PlainText
										text: ticketEditor._replyToMessage ? ticketEditor._replyToMessage.userName : ""
										font.pixelSize: Style.fontSizeM
										font.bold: true
										color: editView.accentColor
										elide: Text.ElideRight
										width: parent.width
									}
									
									Text {
										textFormat: Text.PlainText
										text: ticketEditor._replyToMessage ? ticketEditor._replyToMessage.content : ""
										font.pixelSize: Style.fontSizeM
										color: Style.inactiveTextColor
										elide: Text.ElideRight
										width: parent.width
										maximumLineCount: 1
									}
								}
							}
							
							ToolButton {
								id: replyCloseBtn
								anchors.right: parent.right
								anchors.verticalCenter: parent.verticalCenter
								iconSource: "qrc:/" + Style.getIconPath("Icons/Close", Icon.State.On, Icon.Mode.Normal)
								decorator: Component {
									ToolButtonDecorator {
										color: "transparent"
										icon.width: Style.iconSizeXS
									}
								}
								onClicked: ticketEditor._replyToMessage = null
							}
						}
						
						// Pending attachments
						Flow {
							id: pendingAttachmentsFlow

							width: parent.width
							height: pendingAttachmentsFlow.visible ? pendingAttachmentsFlow.implicitHeight : 0
							spacing: Style.spacingS
							visible: ticketEditor.pendingAttachments.length > 0
							
							Repeater {
								model: ticketEditor.pendingAttachments
								delegate: Row {
									height: Style.controlHeightM
									spacing: Style.spacingXS
									
									Image {
										anchors.verticalCenter: parent.verticalCenter
										width: Style.iconSizeS
										height: width
										source: "qrc:/" + Style.getIconPath("Icons/Attachment", Icon.State.On, Icon.Mode.Normal)
										sourceSize.width: width
										sourceSize.height: height
									}
									
									LinkButton {
										anchors.verticalCenter: parent.verticalCenter
										text: modelData.fileName || qsTr("attachment")
										enabled: !!modelData.preview
										onClicked: Qt.openUrlExternally(modelData.preview)
									}
									
									ToolButton {
										anchors.verticalCenter: parent.verticalCenter
										iconSource: "qrc:/" + Style.getIconPath("Icons/Close", Icon.State.On, Icon.Mode.Normal)
										decorator: Component {
											ToolButtonDecorator {
												color: "transparent"
												icon.width: Style.iconSizeXS
											}
										}
										onClicked: {
											var removed = ticketEditor.pendingAttachments[index]
											var arr = ticketEditor.pendingAttachments.slice()
											arr.splice(index, 1)
											ticketEditor.pendingAttachments = arr
											if (removed && removed.id) {
												var xhr = new XMLHttpRequest()
												xhr.open("DELETE", "../../files/" + encodeURIComponent(removed.id))
												xhr.onreadystatechange = function() {
													if (xhr.readyState === XMLHttpRequest.DONE && xhr.status !== 200) {
														console.warn("Failed to delete attachment from server:", xhr.status, xhr.responseText)
														PopupManager.addErrorMessage(qsTr("Failed to remove attachment from server: %1").arg(removed.fileName || removed.id), true)
													}
												}
												xhr.send()
											}
										}
									}
								}
							}
							
							// Upload spinner
							Rectangle {
								width: uploadingLabel.contentWidth + Style.paddingM * 2
								height: 26
								radius: 13
								border.color: editView.cardBorderColor
								border.width: 1
								color: editView.pageBgColor
								visible: ticketEditor.uploadsInProgress > 0
								
								Text {
									id: uploadingLabel
									anchors.centerIn: parent
									text: "⏳ " + qsTr("Uploading...")
									font.pixelSize: Style.fontSizeM
									color: Style.textColor
								}
							}
						}
						
						// Input row: text field + actions
						Row {
							width: parent.width
							spacing: Style.spacingS
							
							// Comment input with rounded border and inline paperclip icon
							Rectangle {
								id: inputFieldRect
								objectName: "CommentInput"
								property int maxInputHeight: 120
								width: parent.width - sendCommentButton.width - Style.spacingS
								// Extra 4px accounts for the border width change on focus (1→2px on each side)
								height: Math.min(maxInputHeight, Math.max(40, commentInputField.contentHeight + Style.paddingS * 2 + 4))
								radius: Style.textFieldRadius
								border.color: commentInputField.activeFocus ? Style.focusRingColor : Style.inputBorderColor
								border.width: 1
								color: Style.inputBackgroundColor

								Flickable {
									id: commentInputFlick
									anchors.left: parent.left
									anchors.right: attachButton.left
									anchors.top: parent.top
									anchors.bottom: parent.bottom
									anchors.leftMargin: 14
									anchors.rightMargin: 4
									anchors.topMargin: 4
									anchors.bottomMargin: 4
									contentWidth: width
									contentHeight: commentInputField.height
									clip: true
									boundsBehavior: Flickable.StopAtBounds
									onHeightChanged: Qt.callLater(commentInputField.ensureCursorVisible)
									
									TextEdit {
										id: commentInputField
										objectName: "TextInput"
										width: commentInputFlick.width
										height: Math.max(contentHeight, ticketEditor.minCommentInputHeightPx)
										y: Math.max(0, (commentInputFlick.height - height) / 2)
										font.pixelSize: Style.fontSizeM
										color: Style.textColor
										wrapMode: TextEdit.Wrap
										textFormat: TextEdit.PlainText
										activeFocusOnTab: true

										// Tab leaves the comment instead of typing a tab character
										Keys.onTabPressed: {
											let next = commentInputField.nextItemInFocusChain(true)
											if (next) {
												event.accepted = true
												next.forceActiveFocus()
											}
										}
										
										onCursorRectangleChanged: Qt.callLater(commentInputField.ensureCursorVisible)
										onActiveFocusChanged: {
											if (commentInputField.activeFocus) {
												Functions.showInView(inputFieldRect, Style.marginM)
											}
											Qt.callLater(commentInputField.ensureCursorVisible)
										}

										function ensureCursorVisible() {
											if (!commentInputField.activeFocus || commentInputFlick.height <= 0) {
												return
											}

											let cursor = commentInputField.cursorRectangle
											let top = commentInputField.y + cursor.y
											let offset = commentInputFlick.contentY
											if (top < offset) {
												offset = top
											} else if (top + cursor.height > offset + commentInputFlick.height) {
												offset = top + cursor.height - commentInputFlick.height
											}

											let maximum = Math.max(0, commentInputFlick.contentHeight - commentInputFlick.height)
											commentInputFlick.contentY = Math.max(0, Math.min(offset, maximum))
										}

										Text {
											anchors.fill: parent
											text: qsTr("Write a comment...")
											color: Style.inactiveTextColor
											font.pixelSize: Style.fontSizeM
											visible: commentInputField.text.length === 0
											verticalAlignment: Text.AlignVCenter
										}
									}
								}
								
								CustomScrollbar {
									id: commentInputScroll
									z: commentInputFlick.z + 1
									anchors.right: commentInputFlick.right
									anchors.top: commentInputFlick.top
									anchors.bottom: commentInputFlick.bottom
									width: Style.marginM
									secondSize: width
									targetItem: commentInputFlick
								}

								ToolButton {
									id: attachButton
									objectName: "AttachButton"
									anchors.right: parent.right
									anchors.rightMargin: 6
									anchors.bottom: parent.bottom
									anchors.bottomMargin: Math.max(0, (40 - height) / 2)
									tooltipText: qsTr("Attach a file")
									iconSource: "qrc:/" + Style.getIconPath("Icons/Attachment", Icon.State.On, Icon.Mode.Normal)
									decorator: Component {
										ToolButtonDecorator { color: "transparent" }
									}
									onClicked: attachImageDialog.open()
								}
							}
							
							Button {
								id: sendCommentButton
								objectName: "SendCommentButton"
								height: 40
								anchors.bottom: parent.bottom
								widthFromDecorator: true
								variant: "primary"
								text: ticketEditor.uploadsInProgress > 0 ? qsTr("Uploading...") : qsTr("Send")
								enabled: (commentInputField.text.trim().length > 0 || ticketEditor.pendingAttachments.length > 0) && ticketEditor.uploadsInProgress === 0
								onClicked: {
									ticketEditor.addComment(commentInputField.text.trim(), ticketEditor.pendingAttachments.slice())
									commentInputField.text = ""
									ticketEditor.pendingAttachments = []
									ticketEditor._replyToMessage = null
									commentInputField.forceActiveFocus()
								}
							}
						}
					}
					
					// File dialog
					QLP.FileDialog {
						id: attachImageDialog
						title: qsTr("Attach image")
						fileMode: QLP.FileDialog.OpenFile
						nameFilters: [qsTr("Image files") + " (*." + ticketEditor.attachmentExtensions.join(" *.") + ")"]
						
						onAccepted: {
							if (Qt.platform.os === "web") {
								var fileObj = attachImageDialog.file
								var fileName = fileObj.name || "attachment"
								var previewReader = new FileReader()
								previewReader.readAsDataURL(fileObj)
								previewReader.onload = function() {
									ticketEditor.uploadAttachment(fileObj, fileName, previewReader.result)
								}
								previewReader.onerror = function() {
									console.warn("Failed to generate preview for: " + fileName)
									ticketEditor.uploadAttachment(fileObj, fileName, "")
								}
							} else {
								var filePath = String(attachImageDialog.file)
								var parts = filePath.replace("file:///", "").split("/")
								var nativeFileName = parts.length > 0 ? parts[parts.length - 1] : "attachment"
								ticketEditor.uploadAttachment(null, nativeFileName, filePath)
							}
						}
					}
					
					FileIO {
						id: attachmentFileIO
					}
				}
			
				// Lock notice / read-only notice
				Row {
					id: lockNoticeRow
					visible: (ticketEditor.ticketData && ticketEditor.ticketData.m_locked) || (!ticketEditor.isNewIssue && !ticketEditor.canComment)
					anchors.bottom: parent.bottom
					anchors.bottomMargin: Style.paddingM
					anchors.left: parent.left
					anchors.leftMargin: editView.cardPadding
					width: parent.width - editView.cardPadding * 2
					spacing: Style.paddingS

					Image {
						anchors.verticalCenter: parent.verticalCenter
						width: Style.iconSizeS
						height: width
						source: "qrc:/" +Style.getIconPath("Icons/Lock", Icon.State.On, Icon.Mode.Normal)
						sourceSize.width: width
						sourceSize.height: height
					}
					
					Text {
						text: ticketEditor.__readOnlyNotice()
						font.pixelSize: Style.fontSizeM
						color: Style.inactiveTextColor
						wrapMode: Text.Wrap
						width: parent.width - Style.fontSizeM - Style.paddingS
					}
				}
			}

		} // panelsContainer
	}
}
