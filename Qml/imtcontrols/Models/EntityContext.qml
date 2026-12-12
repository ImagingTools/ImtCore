pragma Singleton

import QtQuick 2.12

/*!
	\qmltype EntityContext
	\inqmlmodule imtcontrols
	\brief What the user is looking at right now: a page, an open document, or a selected row.

	Anything that wants to attach "where the user is" to a request (a support
	ticket, a feedback form, ...) asks \c current() instead of every page
	having to report it on its own:

	\list
	\li an open document is read from \c NavigationController.currentPath
		("<page>/<type>/<object id>");
	\li a single row selected in a collection is reported by \c CollectionViewBase
		through \c select(); it counts only while the page it was selected on is current;
	\li otherwise the page itself is the context.
	\endlist

	Names are not part of the navigation path, so views that know them
	(menu pages, document tabs) hand them over with \c rememberName().
*/
QtObject {
	id: root

	//! Path of the current page or document, as kept by NavigationController.
	readonly property string currentPath: NavigationController.currentPath

	//! Row selected in a collection: {path, entityType, entityId, typeId, displayName}; null if none.
	property var selection: null

	//! Display names by page id / object id.
	property var names: ({})

	//! Bumped on every change, so bindings over current() re-evaluate.
	property int revision: 0

	onCurrentPathChanged: revision++

	function rememberName(id, name){
		if (!id || !name){
			return
		}

		let key = String(id)
		if (root.names[key] === String(name)){
			return
		}

		root.names[key] = String(name)
		root.revision++
	}

	function nameOf(id){
		return id ? (root.names[String(id)] || "") : ""
	}

	/*!
		Reports a single selected row of the collection \a collectionId on the current page.
		An empty \a objectId clears it.
	*/
	function select(collectionId, objectId, typeId, displayName){
		if (!collectionId || !objectId){
			clearSelection()
			return
		}

		root.selection = {
			path: root.currentPath,
			entityType: String(collectionId),
			entityId: String(objectId),
			typeId: typeId ? String(typeId) : "",
			displayName: displayName ? String(displayName) : ""
		}
		if (displayName){
			root.names[String(objectId)] = String(displayName)
		}
		root.revision++
	}

	function clearSelection(){
		if (root.selection === null){
			return
		}

		root.selection = null
		root.revision++
	}

	/*!
		The context as one object:
		\list
		\li \c kind - "document", "selection" or "page" ("" before any navigation);
		\li \c pageId, \c pageName - the page the user is on;
		\li \c entityType, \c entityId, \c displayName - what a ticket is attached to
			(for a page: "Page" and the page path);
		\li \c entityUrl - navigation path that opens it again.
		\endlist
	*/
	function current(){
		let path = root.currentPath
		let segments = path ? path.split("/") : []
		let pageId = segments.length > 0 ? segments[0] : ""

		let context = {
			kind: "",
			pageId: pageId,
			pageName: nameOf(pageId) || pageId,
			entityType: "",
			entityId: "",
			typeId: "",
			displayName: "",
			entityUrl: ""
		}

		if (segments.length >= 3){
			let objectId = segments[segments.length - 1]
			context.kind = "document"
			context.entityType = segments.slice(0, segments.length - 2).join("/")
			context.typeId = segments[segments.length - 2]
			context.entityId = objectId
			context.displayName = nameOf(objectId)
			context.entityUrl = path
			return context
		}

		let selected = root.selection
		if (selected && selected.path === path){
			context.kind = "selection"
			context.entityType = selected.entityType
			context.typeId = selected.typeId
			context.entityId = selected.entityId
			context.displayName = selected.displayName || nameOf(selected.entityId)
			context.entityUrl = selected.typeId ? (pageId + "/" + selected.typeId + "/" + selected.entityId) : ""
			return context
		}

		if (path){
			context.kind = "page"
			context.entityType = "Page"
			context.entityId = path
			context.displayName = segments.length > 1 ? (nameOf(segments[1]) || segments[1]) : context.pageName
			context.entityUrl = path
		}

		return context
	}
}
