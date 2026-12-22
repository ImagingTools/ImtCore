import QtQuick 2.12
import imttagTagsSdl 1.0

//! Reads the tags list ({ id, name, color, isSystem }) of a row of collection elements.
QtObject {
	function readTags(elements, rowIndex){
		var tags = []
		if (!elements || rowIndex < 0){
			return tags
		}

		// The native client returns a nested list only through getTreeItemModel(), getData() gives
		// no model there. JQML returns the nested model from getData(), so it is the fallback.
		var tagsModel = null
		if (elements.getTreeItemModel){
			tagsModel = elements.getTreeItemModel("tags", rowIndex)
		}
		if (!tagsModel){
			tagsModel = elements.getData("tags", rowIndex)
		}
		var count = tagsModel && tagsModel.getItemsCount ? tagsModel.getItemsCount() : 0
		for (var i = 0; i < count; i++){
			tags.push({
				id: String(tagsModel.getData(TagDataTypeMetaInfo.s_id, i) || ""),
				name: String(tagsModel.getData(TagDataTypeMetaInfo.s_name, i) || ""),
				color: String(tagsModel.getData(TagDataTypeMetaInfo.s_color, i) || "ededed"),
				isSystem: tagsModel.getData(TagDataTypeMetaInfo.s_isSystem, i) === true
			})
		}

		return tags
	}

	function findRow(elements, entityId){
		var count = elements && elements.getItemsCount ? elements.getItemsCount() : 0
		for (var i = 0; i < count; i++){
			if (String(elements.getData("id", i)) === entityId){
				return i
			}
		}

		return -1
	}
}
