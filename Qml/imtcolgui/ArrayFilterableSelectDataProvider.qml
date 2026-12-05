// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

/*!
	\qmltype ArrayFilterableSelectDataProvider
	\inqmlmodule imtcolgui
	\brief FilterableSelectDataProvider over items the page holds already: filtered and paged in memory.

	For a short list read before, e.g. the roles of an organization: \c sourceItems holds the normalized
	items ({ id, title, description }), the text filter matches the title and the description.

	\sa FilterableSelectDataProvider, FilterableSelectPopup
*/
FilterableSelectDataProvider {
	id: root

	property var sourceItems: []

	function executeRequest(requestId, count, offset, filter){
		var text = (filter || "").toLowerCase()
		var matched = []
		for (var i = 0; i < root.sourceItems.length; i++){
			var item = root.sourceItems[i]
			var title = (item.title || "").toLowerCase()
			var description = (item.description || "").toLowerCase()
			if (text === "" || title.indexOf(text) >= 0 || description.indexOf(text) >= 0){
				matched.push(item)
			}
		}

		root.onRequestSuccess(requestId, matched.slice(offset || 0, (offset || 0) + (count || matched.length)))
	}

	function executeFetchByIds(requestId, ids){
		var resolved = []
		for (var i = 0; i < root.sourceItems.length; i++){
			if (ids.indexOf(root.sourceItems[i].id) >= 0){
				resolved.push(root.sourceItems[i])
			}
		}

		root.onFetchByIdsSuccess(requestId, resolved)
	}
}
