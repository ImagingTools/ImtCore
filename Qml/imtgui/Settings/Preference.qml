import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtbaseSettingsSdl 1.0
import imtbaseImtBaseTypesSdl 1.0

Item {
	id: root;
	
	property ParamsSet paramsSet: ParamsSet {}
	property SettingsController settingsController: SettingsController {}

	// The index of the page shown
	property alias currentPageIndex: mainPanelRepeater.currentIndex

	// Sections of the current page shown under it in the navigation; the current page sets them
	property var currentSectionTitles: []
	property int currentSectionIndex: -1
	
	signal editorModelDataChanged(string paramId, string key);
	
	function scrollToSection(index){
		let pageItem = repeater.itemAt(mainPanelRepeater.currentIndex)
		if (pageItem){
			pageItem.scrollToSection(index)
		}
	}

	// Sets the JSON data of the page with the given index and shows it again (e.g. undo). Only the editors of
	// that page are created again: the current page and the other ones stay as they are.
	function setPageData(index, json){
		if (!root.paramsSet || !root.paramsSet.hasParameters() || index < 0 || index >= root.paramsSet.m_parameters.count){
			return false
		}

		root.paramsSet.m_parameters.get(index).item.m_data = json

		let pageItem = repeater.itemAt(index)
		if (pageItem){
			pageItem.reloadData()
		}

		return true
	}
	
	// The pages framed off the title and the buttons of the dialog
	Rectangle {
		anchors.top: parent.top;

		width: parent.width;
		height: 1;
		z: 1;

		color: Style.borderColor;
	}

	Rectangle {
		anchors.bottom: parent.bottom;

		width: parent.width;
		height: 1;
		z: 1;

		color: Style.borderColor;
	}

	// Navigation of the pages: a panel set off from the page, the current page marked by an accent bar
	Rectangle {
		id: mainPanelBackground;
		
		anchors.top: parent.top;
		anchors.left: parent.left;
		anchors.bottom: parent.bottom;
		
		width: Style.sizeHintXXS;
		
		color: Style.backgroundColor;
		
		Rectangle {
			anchors.top: parent.top;
			anchors.right: parent.right;
			anchors.bottom: parent.bottom;
			
			width: 1;
			
			color: Style.borderColor;
		}
		
		ListView {
			id: mainPanelRepeater;
			
			anchors.fill: parent;
			anchors.margins: Style.marginM;
			
			spacing: Style.spacingXXS;
			model: root.paramsSet.m_parameters;
			boundsBehavior: Flickable.StopAtBounds;
			clip: true;
			currentIndex: 0
			
			delegate: Column {
				id: navColumn;
				
				width: mainPanelRepeater.width;
				
				property bool isCurrent: mainPanelRepeater.currentIndex === model.index
				
				Rectangle {
					id: navItem;
					
					width: navColumn.width;
					height: Style.controlHeightL;
					
					radius: Style.radiusM;
					color: navColumn.isCurrent ? Style.selectedColor : navMouseArea.containsMouse ? Style.baseColor : "transparent";
					
					Rectangle {
						anchors.left: parent.left;
						anchors.verticalCenter: parent.verticalCenter;
						
						width: 3;
						height: parent.height - 2 * Style.marginS;
						
						radius: 1;
						visible: navColumn.isCurrent;
						color: Style.imagingToolsAccentColor;
					}
					
					Text {
						anchors.left: parent.left;
						anchors.leftMargin: Style.marginL;
						anchors.right: parent.right;
						anchors.rightMargin: Style.marginS;
						anchors.verticalCenter: parent.verticalCenter;
						
						text: model.item.m_name;
						elide: Text.ElideRight;
						color: Style.textColor;
						font.family: navColumn.isCurrent ? Style.fontFamilyBold : Style.fontFamily;
						font.pixelSize: Style.fontSizeM;
						font.bold: navColumn.isCurrent;
					}
					
					MouseArea {
						id: navMouseArea;
						
						anchors.fill: parent;
						
						hoverEnabled: true;
						cursorShape: Qt.PointingHandCursor;
						
						onClicked: {
							mainPanelRepeater.currentIndex = model.index
						}
					}
				}
				
				// The sections of the current page: a click scrolls to one, the one at the top of the page is marked
				Repeater {
					model: navColumn.isCurrent ? root.currentSectionTitles : 0
					
					delegate: Item {
						id: sectionNavItem;
						
						width: navColumn.width;
						height: Style.controlHeightM;
						
						property bool isCurrentSection: root.currentSectionIndex === index
						
						Rectangle {
							x: Style.marginL;
							
							width: sectionNavItem.isCurrentSection ? 3 : 1;
							height: sectionNavItem.height;
							
							radius: 1;
							color: sectionNavItem.isCurrentSection ? Style.imagingToolsAccentColor : Style.borderColor;
						}
						
						Text {
							anchors.left: parent.left;
							anchors.leftMargin: Style.marginL + Style.marginM;
							anchors.right: parent.right;
							anchors.rightMargin: Style.marginS;
							anchors.verticalCenter: parent.verticalCenter;
							
							text: modelData;
							elide: Text.ElideRight;
							color: sectionNavItem.isCurrentSection || sectionMouseArea.containsMouse ? Style.textColor : Style.inactiveTextColor;
							font.family: Style.fontFamily;
							font.pixelSize: Style.fontSizeS;
						}
						
						MouseArea {
							id: sectionMouseArea;
							
							anchors.fill: parent;
							
							hoverEnabled: true;
							cursorShape: Qt.PointingHandCursor;
							
							onClicked: {
								root.scrollToSection(index)
							}
						}
					}
				}
			}
		}
	}
	
	Repeater {
		id: repeater;
		anchors.left: mainPanelBackground.right
		anchors.right: root.right
		height: root.height
		model: root.paramsSet.m_parameters
		
		delegate: Item {
			id: pageItem;
			anchors.fill: repeater
			visible: pageItem.isCurrent
			
			property bool isCurrent: mainPanelRepeater.currentIndex == model.index
			property var sectionTitles: []
			property var sectionItems: []
			property int currentSection: -1
			// where a click on a section scrolled to: the marked section stays until the page is scrolled from there
			property real requestedContentY: -1
			
			onIsCurrentChanged: {
				pageItem.publishSections()
			}

			// The editors of the page are created again from the data of the page
			function reloadData(){
				if (bodyPanel.paramController && !bodyPanel.paramController.createParamFromJson(model.item.m_data)){
					console.error("Unable to create params set from JSON")
				}
			}
			
			// The groups of the params and the extension of the page; a single one needs no navigation
			function updateSections(){
				let titles = bodyPanel.sectionTitles.slice()
				let items = bodyPanel.sectionItems.slice()
				
				if (pageExtensionLoader && pageExtensionLoader.item && pageExtensionLoader.item.sectionTitle){
					titles.push(pageExtensionLoader.item.sectionTitle)
					items.push(pageExtensionLoader)
				}
				
				if (titles.length < 2){
					titles = []
					items = []
				}
				
				pageItem.sectionItems = items
				pageItem.sectionTitles = titles
				pageItem.updateCurrentSection()
			}
			
			function getSectionY(index){
				return pageItem.sectionItems[index].mapToItem(pageColumn, 0, 0).y
			}
			
			// The last section that starts in the upper third of the view or above; at the end of the page the last one
			function updateCurrentSection(){
				if (scrollAnimation.running || flickable.contentY === pageItem.requestedContentY){
					return
				}
				
				let current = -1
				if (pageItem.sectionItems.length > 0 && flickable.contentHeight > flickable.height && flickable.atYEnd){
					current = pageItem.sectionItems.length - 1
				}
				else{
					for (let i = 0; i < pageItem.sectionItems.length; i++){
						if (pageItem.getSectionY(i) <= flickable.contentY + flickable.height / 3){
							current = i
						}
					}
				}
				
				pageItem.currentSection = current
				pageItem.publishSections()
			}
			
			function publishSections(){
				if (pageItem.isCurrent){
					root.currentSectionTitles = pageItem.sectionTitles
					root.currentSectionIndex = pageItem.currentSection
				}
			}
			
			function scrollToSection(index){
				if (index < 0 || index >= pageItem.sectionItems.length){
					return
				}
				
				let y = Math.min(pageItem.getSectionY(index), flickable.contentHeight - flickable.height)
				
				scrollAnimation.stop()
				scrollAnimation.to = Math.max(0, y)
				pageItem.requestedContentY = scrollAnimation.to
				scrollAnimation.start()
				
				pageItem.currentSection = index
				pageItem.publishSections()
			}
			
			NumberAnimation {
				id: scrollAnimation;
				target: flickable;
				property: "contentY";
				duration: 250;
				easing.type: Easing.OutCubic;
			}
			
			CustomScrollbar {
				id: scrollbar;
				z: 100;
				anchors.right: parent.right;
				height: root.height
				secondSize: Style.marginM;
				targetItem: flickable;
			}
			
			Flickable {
				id: flickable;
				anchors.fill: parent
				anchors.margins: Style.marginXL
				clip: true;
				contentWidth: width;
				contentHeight: pageColumn.height;
				boundsBehavior: Flickable.StopAtBounds;
				
				onContentYChanged: {
					pageItem.updateCurrentSection()
				}
				
				onContentHeightChanged: {
					pageItem.updateCurrentSection()
				}
				
				Column {
					id: pageColumn;
					width: parent.width;
					spacing: Style.marginL;

					// The page says where it is
					Column {
						width: parent.width;
						spacing: Style.marginXXS;

						Text {
							width: parent.width;
							text: model.item.m_name;
							elide: Text.ElideRight;
							color: Style.textColor;
							font.family: Style.fontFamilyBold;
							font.pixelSize: Style.fontSizeXL;
							font.bold: true;
						}

						Text {
							width: parent.width;
							visible: text !== "";
							text: model.item.m_description;
							wrapMode: Text.WordWrap;
							color: Style.inactiveTextColor;
							font.family: Style.fontFamily;
							font.pixelSize: Style.fontSizeS;
						}
					}
					
					ComposedParamsGui {
						id: bodyPanel;
						width: parent.width;
						settingsController: root.settingsController
						paramId: model.item.m_id
						typeId: model.item.m_typeId
						name: model.item.m_name
						description: model.item.m_description
						
						onSectionTitlesChanged: {
							pageItem.updateSections()
						}
						
						onEditorModelDataChanged: {
							// the page of these editors: a page that is not shown reports too while its editors are created again (setPageData)
							if (model.index >= 0){
								let json = bodyPanel.paramsSet.toJson()
								root.paramsSet.m_parameters.get(model.index).item.m_data = json
							}

							root.editorModelDataChanged(paramId, key)
						}
						
						Component.onCompleted: {
							if (paramController){
								let json = root.paramsSet.m_parameters.get(model.index).item.m_data
								if (!paramController.createParamFromJson(json)){
									console.error("Unable to create params set from JSON")
								}
							}
						}
					}
					
					// Additional content of the page registered with SettingsController.registerPageExtension
					Loader {
						id: pageExtensionLoader;
						// as wide as the params of the page above it
						width: Math.min(parent.width, Style.sizeHintXXL);
						visible: status === Loader.Ready;
						sourceComponent: root.settingsController ? root.settingsController.getPageExtension(model.item.m_id) : null
						
						onLoaded: {
							item.width = Qt.binding(function(){ return pageExtensionLoader.width })
							if ("pageData" in item){
								item.pageData = Qt.binding(function(){ return model.item.m_data })
							}
							
							pageItem.updateSections()
						}
					}
				}
			}
		}//Flickable
	}
}
