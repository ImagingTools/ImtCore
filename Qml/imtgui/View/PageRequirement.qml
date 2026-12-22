import QtQuick 2.12

/**
	A required field of a page of a MultiPageView, declared by the editor next to its pages.
	Bound to the document model, it marks the page in the navigation while the field is empty,
	also before the page is loaded.

	PageRequirement {
		pageView: multiPageView
		pageId: "AccountInformation"
		name: qsTr("Account Name")
		isMissing: !editor.accountData || editor.accountData.m_name === ""
	}
*/
QtObject {
	id: root

	property Item pageView: null
	property string pageId: ""
	property string name: ""
	property bool isMissing: false

	property Item __registeredView: null

	function __register(){
		if (root.__registeredView === root.pageView)
			return
		if (root.__registeredView)
			root.__registeredView.unregisterRequirement(root)
		root.__registeredView = root.pageView
		if (root.__registeredView)
			root.__registeredView.registerRequirement(root)
	}

	function __update(){
		if (root.__registeredView)
			root.__registeredView.updateRequirementMarks()
	}

	onPageViewChanged: root.__register()
	onPageIdChanged: root.__update()
	onNameChanged: root.__update()
	onIsMissingChanged: root.__update()

	Component.onCompleted: root.__register()

	Component.onDestruction: {
		if (root.__registeredView)
			root.__registeredView.unregisterRequirement(root)
	}
}
