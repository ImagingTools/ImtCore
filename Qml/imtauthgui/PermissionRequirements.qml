// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
pragma Singleton
import QtQuick 2.12

/**
 * What held permissions imply through the requirements of the permission tree
 * [{groupId, groupName, entries: [{permissionId, displayName, requirements}]}].
 */
QtObject {
	id: permissionRequirements

	// The required permissions {permissionId: [names of the permissions requiring it]}, followed transitively.
	// Requirements outside the tree cannot be granted and are left out.
	function requiredBy(permissionIds, groups){
		let entriesById = ({})
		for (let i = 0; groups && i < groups.length; i++){
			let entries = groups[i].entries || []
			for (let k = 0; k < entries.length; k++){
				entriesById[entries[k].permissionId] = entries[k]
			}
		}

		let result = ({})
		let visited = ({})
		let pendingIds = permissionIds.slice()
		while (pendingIds.length > 0){
			let permissionId = pendingIds.pop()
			let entry = entriesById[permissionId]
			if (visited[permissionId] || !entry){
				continue
			}
			visited[permissionId] = true

			let requirements = entry.requirements || []
			for (let n = 0; n < requirements.length; n++){
				let requiredId = requirements[n]
				if (requiredId === permissionId || !entriesById[requiredId]){
					continue
				}
				if (!result[requiredId]){
					result[requiredId] = []
				}
				result[requiredId].push(entry.displayName || permissionId)
				pendingIds.push(requiredId)
			}
		}

		return result
	}

	// Number of the permissions of an SDL list of Assignment together with the required ones.
	function count(assignments, groups){
		let ids = []
		for (let i = 0; assignments && i < assignments.count; i++){
			ids.push(String(assignments.get(i).item.m_id))
		}

		let addedIds = Object.keys(permissionRequirements.requiredBy(ids, groups)).filter(function(id){ return ids.indexOf(id) < 0 })
		return ids.length + addedIds.length
	}
}
