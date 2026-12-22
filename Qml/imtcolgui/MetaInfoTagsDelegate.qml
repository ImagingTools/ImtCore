import QtQuick 2.12
import Acf 1.0

MetaInfoViewDelegateBase {
	id: root

	height: flow.height

	onViewDataChanged: {
		let tags = []
		try {
			tags = JSON.parse(viewData)
		}
		catch (e) {
			tags = []
		}
		repeater.model = tags
	}

	Flow {
		id: flow
		width: parent.width
		spacing: Style.spacingS

		Repeater {
			id: repeater

			delegate: TagChip {
				tagName: modelData.name
				tagColor: modelData.color !== "" ? modelData.color : "ededed"
				isSystem: modelData.isSystem === true
				collapsible: false
				removable: root.metaInfoView ? root.metaInfoView.tagsRemovable === true : false

				onRemoveClicked: {
					if (root.metaInfoView){
						root.metaInfoView.tagRemoveRequested(String(modelData.id))
					}
				}
			}
		}
	}
}
