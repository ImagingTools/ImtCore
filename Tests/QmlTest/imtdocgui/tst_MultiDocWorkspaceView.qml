import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtdocgui 1.0

// The command "Close" in the context menu of a tab closes the same tabs as its cross
Item {
	id: root

	width: 600
	height: 400

	property var closedDocuments: []

	DialogManagerView {
		id: dialogView
		anchors.fill: parent
	}

	Component {
		id: viewComp

		Item {
		}
	}

	Component {
		id: workspaceComp

		MultiDocWorkspaceView {
			id: workspace
			anchors.fill: parent

			// The tab "document" belongs to an open document, the others are fixed views
			documentManager: DocumentService {
				function getDocumentDataById(documentId){
					return documentId === "document" ? {"documentId": documentId, "view": null} : null
				}

				function setupDocumentView(documentId, view){
					return documentId === "document"
				}

				function closeDocument(documentId, force){
					root.closedDocuments.push(documentId)
				}
			}
		}
	}

	TestCase {
		id: testCase

		name: "MultiDocWorkspaceView"
		when: windowShown

		function initTestCase(){
			ModalDialogManager.activeView = dialogView
		}

		function init(){
			root.closedDocuments = []
		}

		function cleanup(){
			while (ModalDialogManager.count > 0){
				ModalDialogManager.closeDialog()
			}
		}

		function createWorkspace(){
			let workspace = createTemporaryObject(workspaceComp, root)
			workspace.addFixedView(viewComp, "List", "list", true, true)
			workspace.addFixedView(viewComp, "Pinned", "pinned", false, true)
			workspace.addFixedView(viewComp, "Search", "search", false, false)
			workspace.addFixedView(viewComp, "Document", "document", false, false)

			return workspace
		}

		function findTabView(item){
			for (let i = 0; i < item.children.length; i++){
				if (item.children[i].getIndexById !== undefined){
					return item.children[i]
				}
			}

			return null
		}

		// A click with the right button selects the tab and opens the menu
		function closeByMenu(tabView, tabId){
			let index = tabView.getIndexById(tabId)
			tabView.currentIndex = index
			tabView.tabClicked({"button": Qt.RightButton}, tabView, index)
			tryVerify(function(){ return ModalDialogManager.topItem !== null })
			ModalDialogManager.topItem.finished("Close", 0)
		}

		function test_closesFixedView(){
			let tabView = findTabView(createWorkspace())

			closeByMenu(tabView, "search")

			compare(tabView.getIndexById("search"), -1)
			compare(tabView.tabModel.count, 3)
			compare(root.closedDocuments.length, 0, "A fixed view is no document")
		}

		function test_keepsPinnedView(){
			let tabView = findTabView(createWorkspace())

			closeByMenu(tabView, "pinned")

			compare(tabView.tabModel.count, 4)
			compare(root.closedDocuments.length, 0)
		}

		function test_closesDocumentByService(){
			let tabView = findTabView(createWorkspace())

			closeByMenu(tabView, "document")

			compare(root.closedDocuments, ["document"])
			compare(tabView.tabModel.count, 4, "The tab goes when the service has closed the document")
		}
	}
}
