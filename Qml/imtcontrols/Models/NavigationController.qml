pragma Singleton

import QtQuick 2.12

/*!
	\qmltype NavigationController
	\inqmlmodule Custom
	\brief Centralized navigation manager with history stack.

	NavigationController is a singleton that manages application navigation
	through hierarchical path-based routing. It stores a navigation stack,
	allows forward/backward navigation, and emits navigation signals to
	registered \c NavigableItem items.

	It ensures only valid paths are stored in the stack, trimming history
	when navigating backward and pushing new routes.

	Example usage:
	\qml
	NavigationController.navigate("Orders", { filter: "active" })
	NavigationController.navigate("Orders/Order/12345")
	\endqml

	\sa NavigableItem
*/
QtObject {
	id: root

	/*!
		Maximum number of entries in the navigation stack.
		Older entries are discarded when this size is exceeded.
	*/
	property int maxSize: 10

	/*!
		Path of the current history entry: "<page>", or "<page>/<type>/<object id>"
		while a document is open. Empty before the first navigation.
	*/
	property string currentPath: ""

	/*!
		Emitted when navigation is requested.

		\param path            Array of path segments
		\param params          Arbitrary parameters
		\param activeSegments  Already matched path segments
		\param resultCallback  Function that must be called when path is handled
	*/
	signal navigatePath(var path, var params, var activeSegments, var resultCallback)

	/*!
		List of currently registered NavigableItem objects.
		Each NavigableItem must register itself on creation and can
		be later queried using \c getNavigableItem().
	*/
	property var navigableItems: []

	/*!
		Emitted when the current navigation index changes.
		\param index New stack index
	*/
	signal currentIndexChanged(int index)

	/*!
		Registers a new NavigableItem in the controller.

		\param navigableItem NavigableItem instance to register
		\return true if registration was successful, false if already registered
	*/
	function registerNavigableItem(navigableItem){
		if (navigableItems.includes(navigableItem)){
			return false
		}

		navigableItems.push(navigableItem)

		deliverPending(navigableItem)
		__deliverPendingPath(navigableItem)

		return true
	}

	/*!
		Stores a path whose first page is not there yet, e.g. one opened while the organization of the session is
		switched: it is navigated once an item supporting its first segment registers.
	*/
	property var __pendingPath: null
	function setPendingPath(path, params) {
		__pendingPath = {
			path: path,
			params: params
		}
	}

	function cancelPendingPath() {
		__pendingPath = null
	}

	function __deliverPendingPath(navigableItem) {
		if (!__pendingPath || !navigableItem.segmentIsSupported(__pendingPath.path.split("/")[0])) {
			return
		}

		let p = __pendingPath
		__pendingPath = null
		// The item is being created with its siblings: the path is applied once they are there
		Qt.callLater(function() {
			navigate(p.path, p.params)
		})
	}

	/*!
		Hands a path stored by \c setPending() over to \a navigableItem if it is the item the path was waiting for.
		Called on registration and again whenever the item's parent segment or paths change.
	*/
	function deliverPending(navigableItem){
		let key = navigableItem.parentSegment
		if (key && pending[key]) {
			let p = pending[key]
			if (navigableItem.paths.includes(p.rest[0])) {
				console.log("Delivering pending path", p, "to", navigableItem.paths)
				delete pending[key]
				navigableItem.processSegment(p.rest[0], p.params, p.rest.slice(1))
			}
		}
	}

	property var pending: ({})
	function setPending(parentSegment, rest, params) {
		pending[parentSegment] = {
			rest: rest,
			params: params
		}
	}

	function unregisterNavigableItem(navigableItem){
		let index = navigableItems.indexOf(navigableItem)
		if (index > -1) {
			navigableItems.splice(index, 1)
			return true
		}

		return false
	}

	function navigate(path, params) {
		console.log("navigate", path)
		let segments = path.split("/")
		if (segments.length === 0)
			return
		
		let first = segments[0]
		let rest = segments.slice(1)
		
		for (let i = 0; i < navigableItems.length; ++i) {
			let item = navigableItems[i]
			if (item.segmentIsSupported(first)) {
				// The views reached by this path record their own state as they switch; one entry is enough.
				__internal.suppressDepth++
				try {
					item.processSegment(first, params || {}, rest)
				} catch (e) {
					console.error("navigate: processing error:", e)
				}
				__internal.suppressDepth--
				__internal.push(path, params || {})
				return
			}
		}
		
		console.error("No NavigableItem found for:", first)
	}

	/*!
		Pushes a new entry into the stack without verifying it.
		Typically used internally after \c navigate().
	*/
	function push(path, params) {
		__internal.push(path, params)
	}

	/*!
		Moves forward in the navigation stack.
	*/
	function next() {
		if (hasNext()) {
			__internal.currentIndex++
			__internal.navigateInternal()
		}
	}

	/*!
		Returns true if there is a forward entry in the stack.
	*/
	function hasNext() {
		return __internal.currentIndex < __internal.stack.length - 1
	}

	/*!
		Moves backward in the navigation stack.
	*/
	function prev() {
		if (hasPrev()) {
			__internal.currentIndex--
			__internal.navigateInternal()
		}
	}

	/*!
		Returns true if there is a previous entry in the stack.
	*/
	function hasPrev() {
		return __internal.currentIndex > 0
	}

	/*!
		Clears the navigation stack, e.g. when the organization of the session changes: its pages and documents are left.
		A path waiting for its page stays, see \c setPendingPath().
	*/
	function clearHistory() {
		__internal.clear()
	}

	/*!
		Clears the navigation stack and the waiting paths.
	*/
	function clear() {
		clearHistory()
		pending = ({})
		__pendingPath = null
	}

	/*!
		\internal
		Private object that maintains the navigation stack and index.
	*/
	property QtObject __internal: QtObject {
			property var stack: []          // [{ path, params }, ...]
			property int currentIndex: -1
			// Above zero while a path is being applied: pushes made by the views it switches are not new history.
			property int suppressDepth: 0
	
			// forward currentIndex changes
			onCurrentIndexChanged: {
				root.currentIndexChanged(currentIndex)
			}
	
			function clear() {
				stack = []
				currentIndex = -1
				updateCurrentPath()
			}

			function updateCurrentPath() {
				let entry = (currentIndex >= 0 && currentIndex < stack.length) ? stack[currentIndex] : null
				root.currentPath = entry && entry.path ? entry.path : ""
			}
	
			/*
				Push new entry. If we are not at the end of the stack,
				discard forward entries. Trim by maxSize.
			*/
			function push(path, params) {
				if (suppressDepth > 0) {
					return
				}

				if (currentIndex >= 0 && currentIndex < stack.length && stack[currentIndex].path === path) {
					return
				}

				// drop forward entries
				if (currentIndex < stack.length - 1) {
					stack.splice(currentIndex + 1, stack.length - (currentIndex + 1))
				}
	
				stack.push({ path: path, params: params || {} })
	
				// trim by maxSize
				while (stack.length > root.maxSize) {
					stack.shift()
					if (currentIndex > 0) currentIndex = currentIndex - 1
				}
	
				// set to last
				currentIndex = stack.length - 1
				updateCurrentPath()
			}
	
			/*
				Replay current stack entry WITHOUT pushing it to history.
				This is used by prev()/next() to replay saved routes.
			*/
			function navigateInternal() {
				if (currentIndex < 0 || currentIndex >= stack.length) {
					console.log("Unable to navigate internal. Current index is invalid")
					return
				}
	
				updateCurrentPath()

				let entry = stack[currentIndex]
				if (!entry || !entry.path) {
					console.log("navigateInternal: empty entry")
					return
				}
	
				let segments = entry.path.split("/")
				if (segments.length === 0) return
	
				let first = segments[0]
				let rest = segments.slice(1)
	
				for (let i = 0; i < root.navigableItems.length; ++i) {
					let item = root.navigableItems[i]
					if (item && item.segmentIsSupported && item.segmentIsSupported(first)) {
						suppressDepth++
						try {
							// We call processSegment but DO NOT push again
							item.processSegment(first, entry.params || {}, rest)
						} catch (e) {
							console.error("navigateInternal: processing error:", e)
						}
						suppressDepth--
						return
					}
				}
	
				console.warn("navigateInternal: no item found for root segment:", first)
			}
		}
}
