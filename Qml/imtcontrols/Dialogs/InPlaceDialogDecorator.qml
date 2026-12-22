import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/**
 * InPlaceDialogDecorator
 *
 * Draws a dialog in place of a page instead of over it (InPlaceDialogHost): the buttons of the dialog on a line
 * at the top right, its content under them in the whole width and height of the place. The title is left to the
 * header of the place, such as the path of a StackViewHeader. The dialog keeps its own logic: its buttons, its
 * content item and finished().
 */
DecoratorBase {
	id: inPlaceDecorator

	// The dialog gives its size to its decorator (ControlBase): the host makes the dialog as large as the place

	onBaseElementChanged: {
		if (inPlaceDecorator.baseElement)
			inPlaceDecorator.baseElement.buttons = inPlaceButtons
	}

	Rectangle {
		anchors.fill: parent
		color: inPlaceDecorator.baseElement ? inPlaceDecorator.baseElement.backgroundColor : Style.baseColor
	}

	Item {
		id: buttonsLine

		anchors.top: parent.top
		anchors.left: parent.left
		anchors.right: parent.right
		height: inPlaceButtons.height + Style.marginM

		DialogButtons {
			id: inPlaceButtons

			objectName: "InPlaceDialogButtons"
			anchors.right: parent.right
			anchors.rightMargin: Style.marginL
			anchors.top: parent.top
			buttons: inPlaceDecorator.baseElement ? inPlaceDecorator.baseElement.buttonsModel : 0

			onButtonClicked: {
				inPlaceDecorator.baseElement.finished(buttonId)
			}
		}
	}

	Loader {
		id: inPlaceBody

		anchors.top: buttonsLine.bottom
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: parent.bottom
		clip: true

		sourceComponent: inPlaceDecorator.baseElement ? inPlaceDecorator.baseElement.contentComp : null

		onLoaded: {
			// The content of a dialog sizes itself for a window; in place it takes the place
			inPlaceBody.item.width = Qt.binding(function(){ return inPlaceBody.width })
			inPlaceBody.item.height = Qt.binding(function(){ return inPlaceBody.height })
			if (inPlaceBody.item.rootItem !== undefined)
				inPlaceBody.item.rootItem = inPlaceDecorator.baseElement
			inPlaceDecorator.baseElement.contentItem = inPlaceBody.item
			inPlaceDecorator.baseElement.bodyItem = inPlaceBody.item
		}
	}
}
