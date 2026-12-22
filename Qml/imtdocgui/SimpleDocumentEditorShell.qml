// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/**
 * SimpleDocumentEditorShell
 *
 * Shared wrapper around `SingleDocumentWorkspaceShellView` used by the
 * create+edit screens of a `SimpleCollectionPage`.
 *
 * Encapsulates the common configuration of those shells:
 *   - the whole width, so the page menu of the editor stays on the left
 *   - hidden internal header (`headerVisible: false`) and disabled
 *     document-name dialog (`documentNameInputEnabled: false`)
 *   - optional UUID pre-allocation via `generateNewId` for the create flow
 *     (passed as `proposedSourceDocumentId`)
 *   - bookkeeping of the parent page's `__activeShellView` reference when
 *     `activeShellTarget` is set
 *
 * The `closed` signal is forwarded from the inner shell so the parent can
 * pop its stack header.
 */
Item {
	id: root

	property var documentManager: null
	property string objectTypeId: ""
	property string objectId: ""
	property bool createNew: false
	// When true and createNew is true, pre-allocate a fresh UUID and pass it
	// as `proposedSourceDocumentId` so the server persists the new document
	// with the client-allocated id.
	property bool generateNewId: false

	// Optional callback `function(documentId) → string` forwarded to the
	// inner shell's `documentNameResolver`. Used to resolve a meaningful
	// document name (e.g. from the representation model) when the standard
	// document-name-input dialog is disabled.
	property var documentNameResolver: null

	// Optional target object whose `__activeShellView` property will be
	// kept in sync with the inner shell. Used by the parent page's header
	// close-button handler to defer the close to the document decorator.
	property var activeShellTarget: null

	readonly property alias shellView: shell

	// Kept for the destruction, when the shell may be gone already
	readonly property string __documentId: shell.documentId

	signal closed()

	// The whole width: the page menu of the editor (MultiPageView) stays on the left, its pages center their content
	SingleDocumentWorkspaceShellView {
		id: shell
		anchors.fill: parent

		documentManager: root.documentManager
		objectTypeId: root.objectTypeId
		objectId: root.objectId
		createNew: root.createNew
		proposedSourceDocumentId: (root.createNew && root.generateNewId) ? UuidGenerator.generateUUID() : ""
		headerVisible: false
		documentNameInputEnabled: false
		documentNameResolver: root.documentNameResolver

		onClosed: root.closed()
	}

	Component.onCompleted: {
		if (root.activeShellTarget)
			root.activeShellTarget.__activeShellView = shell
	}
	Component.onDestruction: {
		if (root.activeShellTarget && root.activeShellTarget.__activeShellView === shell)
			root.activeShellTarget.__activeShellView = null
		// Taken down without being closed (its page or editor was destroyed): the document is not left open on the server
		if (root.documentManager && root.__documentId !== "" && root.documentManager.documentIsOpened(root.__documentId))
			root.documentManager.closeDocument(root.__documentId, true)
	}
}
