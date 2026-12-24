import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtbaseImtBaseTypesSdl 1.0

// The single params of a set share one card of compact rows; the editors with their own frames and the nested sets
// (each under its own header) follow in the order of the set
ParamEditorBase {
	id: composedParamsGui

	typeId: ParamTypeIdsTypeMetaInfo.s_paramsSet
	property ParamsSet paramsSet: editorModel

	paramController: ParamsSetController {}

	editorModelComp: Component {
		ParamsSet {}
	}

	property var settingsController: null
	// Set by the parent when this set is shown inside a group frame
	property bool grouped: false
	property int spacing: grouped ? 0 : Style.marginXL
	property int singleParamCount: 0

	// The nested sets and the framed editors in the order of the set, for a navigation over them
	property var sectionTitles: []
	property var sectionItems: []

	function addSection(title, item){
		let titles = composedParamsGui.sectionTitles.slice()
		let items = composedParamsGui.sectionItems.slice()
		titles.push(title)
		items.push(item)

		composedParamsGui.sectionItems = items
		composedParamsGui.sectionTitles = titles
	}

	function removeSection(item){
		let index = composedParamsGui.sectionItems.indexOf(item)
		if (index < 0){
			return
		}

		let titles = composedParamsGui.sectionTitles.slice()
		let items = composedParamsGui.sectionItems.slice()
		titles.splice(index, 1)
		items.splice(index, 1)

		composedParamsGui.sectionItems = items
		composedParamsGui.sectionTitles = titles
	}

	function isParamsSet(paramTypeId){
		return paramTypeId == ParamTypeIdsTypeMetaInfo.s_paramsSet
	}

	function getEditorComp(paramTypeId){
		if (composedParamsGui.settingsController && paramTypeId in composedParamsGui.settingsController.supportedParamEditors){
			return composedParamsGui.settingsController.supportedParamEditors[paramTypeId]
		}

		console.error("Param editor with type-ID '", paramTypeId, "' unregistered")

		return null
	}

	// A row of the card: neither a nested set nor an editor with its own frame
	function isRow(paramTypeId){
		if (composedParamsGui.isParamsSet(paramTypeId)){
			return false
		}

		if (composedParamsGui.settingsController && composedParamsGui.settingsController.isFramedParamEditor(paramTypeId)){
			return false
		}

		return true
	}

	// A row is separated from the row shown above it
	function hasRowBefore(index){
		for (let i = 0; i < index; i++){
			if (composedParamsGui.isRow(composedParamsGui.paramsSet.m_parameters.get(i).item.m_typeId)){
				return true
			}
		}

		return false
	}

	function initEditor(editor, parameter){
		if (editor.paramId != undefined){
			editor.paramId = parameter.m_id
		}

		if (editor.name != undefined){
			editor.name = parameter.m_name
		}

		if (editor.description != undefined){
			editor.description = parameter.m_description
		}

		if (editor.paramController){
			if (!editor.paramController.createParamFromJson(parameter.m_data)){
				console.error("Unable to create param from json. Param: ", parameter.m_id, parameter.m_name)
			}
		}
	}

	function storeParam(index, editor, paramId, key){
		composedParamsGui.paramsSet.m_parameters.get(index).item.m_data = editor.editorModel.toJson()
		composedParamsGui.editorModelDataChanged(composedParamsGui.paramId + "/" + paramId, key)
	}

	sourceComp: Component {
		Column {
			id: column
			width: contentWidth;
			spacing: composedParamsGui.spacing

			property int contentWidth: Style.sizeHintXXL

			property int rootWidth: composedParamsGui.width
			onRootWidthChanged: {
				checkWidth()
			}

			function checkWidth(){
				let newWidth = Math.min(rootWidth, contentWidth)
				if (width !== newWidth){
					width = newWidth
				}
			}

			Rectangle {
				id: singleParamsCard

				width: column.width
				height: singleParamsColumn.height + 2 * border.width
				visible: composedParamsGui.singleParamCount > 0
				// inside a group the frame belongs to the group
				border.width: composedParamsGui.grouped ? 0 : 1
				border.color: Style.borderColor
				radius: composedParamsGui.grouped ? 0 : Style.radiusM
				color: composedParamsGui.grouped ? "transparent" : Style.baseColor

				Column {
					id: singleParamsColumn

					x: singleParamsCard.border.width
					y: singleParamsCard.border.width
					width: singleParamsCard.width - 2 * singleParamsCard.border.width

					Repeater {
						model: composedParamsGui.paramsSet ? composedParamsGui.paramsSet.m_parameters : 0

						delegate: Column {
							id: singleParamItem

							width: singleParamsColumn.width
							visible: singleParamItem.isSingleParam

							// not visible: that is false while the card is hidden, before any row is counted
							property bool isSingleParam: composedParamsGui.isRow(model.item.m_typeId)

							Component.onCompleted: {
								if (singleParamItem.isSingleParam){
									composedParamsGui.singleParamCount++
									separator.visible = composedParamsGui.hasRowBefore(model.index)
									editorLoader.sourceComponent = composedParamsGui.getEditorComp(model.item.m_typeId)
								}
							}

							Component.onDestruction: {
								if (singleParamItem.isSingleParam){
									composedParamsGui.singleParamCount--
								}
							}

							onWidthChanged: {
								if (editorLoader.item){
									editorLoader.item.width = singleParamItem.width
								}
							}

							Rectangle {
								id: separator

								// Inset like the separators of GroupElementView
								x: Style.marginL
								width: singleParamItem.width - 2 * Style.marginL
								height: 1
								visible: false
								color: Style.borderColor
							}

							Loader {
								id: editorLoader

								onLoaded: {
									composedParamsGui.initEditor(editorLoader.item, model.item)

									// a compact form row: name and description on the left, the control on the right
									if (editorLoader.item.sourceItem && editorLoader.item.sourceItem.flat !== undefined){
										editorLoader.item.sourceItem.flat = true
									}

									editorLoader.item.width = singleParamItem.width
								}
							}

							Connections {
								target: editorLoader.item

								function onEditorModelDataChanged(paramId, key){
									composedParamsGui.storeParam(model.index, editorLoader.item, paramId, key)
								}
							}
						}
					}
				}
			}

			Repeater {
				model: composedParamsGui.paramsSet ? composedParamsGui.paramsSet.m_parameters : 0

				delegate: Column {
					id: groupItem

					width: column.width
					visible: false
					spacing: composedParamsGui.spacing
					clip: true

					Component.onCompleted: {
						if (composedParamsGui.isParamsSet(model.item.m_typeId)){
							groupLoader.sourceComponent = composedParamsGui.getEditorComp(model.item.m_typeId)
						}
						else if (!composedParamsGui.isRow(model.item.m_typeId)){
							framedLoader.sourceComponent = composedParamsGui.getEditorComp(model.item.m_typeId)
						}
					}

					Component.onDestruction: {
						composedParamsGui.removeSection(groupItem)
					}

					onWidthChanged: {
						// stay inside the group frame so its border is not painted over
						if (groupLoader.item){
							groupLoader.item.width = groupItem.width - 2 * groupElementView.border.width
						}

						if (framedLoader.item){
							framedLoader.item.width = groupItem.width
						}
					}

					Loader {
						id: framedLoader

						onLoaded: {
							if (framedLoader.item.framed !== undefined){
								framedLoader.item.framed = !composedParamsGui.grouped
							}

							composedParamsGui.initEditor(framedLoader.item, model.item)
							framedLoader.item.width = groupItem.width

							groupItem.visible = true
							composedParamsGui.addSection(model.item.m_name, groupItem)
						}
					}

					GroupHeaderView {
						width: groupItem.width
						visible: groupLoader.item != null
						groupView: groupElementView
						title: model.item.m_name
					}

					GroupElementView {
						id: groupElementView

						width: groupItem.width
						visible: groupLoader.item != null

						Column {
							Loader {
								id: groupLoader

								onLoaded: {
									groupLoader.item.grouped = true
									groupLoader.item.settingsController = composedParamsGui.settingsController
									groupLoader.item.width = groupItem.width - 2 * groupElementView.border.width

									composedParamsGui.initEditor(groupLoader.item, model.item)

									groupItem.visible = true
									composedParamsGui.addSection(model.item.m_name, groupItem)
								}
							}

							Rectangle {
								x: Style.marginL
								width: groupItem.width - 2 * groupElementView.border.width - 2 * Style.marginL
								height: 1
								visible: groupExtensionLoader.item != null
								color: Style.borderColor
							}

							// Rows added to the end of the group, registered with SettingsController.registerPageExtension("<page>/<group>")
							Loader {
								id: groupExtensionLoader

								sourceComponent: composedParamsGui.settingsController && groupLoader.item ? composedParamsGui.settingsController.getPageExtension(composedParamsGui.paramId + "/" + model.item.m_id) : null

								onLoaded: {
									groupExtensionLoader.item.width = Qt.binding(function(){ return groupItem.width - 2 * groupElementView.border.width })
								}
							}
						}
					}

					Connections {
						target: groupLoader.item

						function onEditorModelDataChanged(paramId, key){
							composedParamsGui.storeParam(model.index, groupLoader.item, paramId, key)
						}
					}

					Connections {
						target: framedLoader.item

						function onEditorModelDataChanged(paramId, key){
							composedParamsGui.storeParam(model.index, framedLoader.item, paramId, key)
						}
					}
				}
			}
		}//Column
	}
}
