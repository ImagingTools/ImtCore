pragma Singleton
import QtQuick 2.12

/*!
	\qmltype TagTooltipRegistry
	\inqmlmodule imtcolgui
	\brief Keeps track of the tag overflow tooltip that is shown now, so that only one is visible.
*/
QtObject {
	id: root

	//! The TableCellTagsDelegate that owns the visible tooltip.
	property var current: null

	//! Makes \c owner the owner of the visible tooltip and hides the tooltip of the previous one.
	function activate(owner){
		if (root.current && root.current !== owner){
			root.current.hideMoreTooltip()
		}
		root.current = owner
	}

	function release(owner){
		if (root.current === owner){
			root.current = null
		}
	}
}
