import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtbaseImtBaseTypesSdl 1.0

// Text of several lines, e.g. a notification or a list with one entry per line
ParamEditorBase {
	id: multiLineTextParamEditor

	typeId: ParamTypeIdsTypeMetaInfo.s_multiLineTextParam

	editorModelComp: Component {
		TextParam {}
	}

	property TextParam textParam: editorModel
	property int minimumTextHeight: 4 * Style.controlHeightM
	// As CustomTextField: the text is taken after a pause in typing, so Apply sees it without the field losing focus
	property int editingFinishedTimerInterval: 700

	function commitText(text){
		if (multiLineTextParamEditor.textParam && multiLineTextParamEditor.textParam.m_text !== text){
			multiLineTextParamEditor.textParam.m_text = text
		}
	}

	sourceComp: Component {
		ElementView {
			id: elementView

			width: multiLineTextParamEditor.width
			name: multiLineTextParamEditor.name
			description: multiLineTextParamEditor.description

			// Below name and description over the whole width: a row keeps the height of a one-line control
			bottomComp: Component {
				Rectangle {
					id: textFrame

					width: elementView.contentWidth
					height: Math.min(2 * multiLineTextParamEditor.minimumTextHeight, Math.max(multiLineTextParamEditor.minimumTextHeight, textEdit.contentHeight)) + 2 * Style.marginS
					radius: Style.radiusM
					border.color: textEdit.activeFocus ? Style.imagingToolsAccentColor : Style.borderColor
					border.width: textEdit.activeFocus ? 2 : 1
					color: multiLineTextParamEditor.readOnly ? Style.backgroundColor : Style.baseColor

					Flickable {
						id: textFlick

						anchors.fill: parent
						anchors.margins: Style.marginS
						contentWidth: width
						contentHeight: textEdit.height
						clip: true
						boundsBehavior: Flickable.StopAtBounds

						TextEdit {
							id: textEdit

							width: textFlick.width
							height: Math.max(textFlick.height, contentHeight)
							font.family: Style.fontFamily
							font.pixelSize: Style.fontSizeM
							color: Style.textColor
							selectionColor: Style.textSelectedColor
							selectByMouse: true
							wrapMode: TextEdit.Wrap
							textFormat: TextEdit.PlainText
							readOnly: multiLineTextParamEditor.readOnly
							text: multiLineTextParamEditor.textParam ? multiLineTextParamEditor.textParam.m_text : ""

							onCursorRectangleChanged: {
								if (textEdit.cursorRectangle.y < textFlick.contentY){
									textFlick.contentY = textEdit.cursorRectangle.y
								}
								else if (textEdit.cursorRectangle.y + textEdit.cursorRectangle.height > textFlick.contentY + textFlick.height){
									textFlick.contentY = textEdit.cursorRectangle.y + textEdit.cursorRectangle.height - textFlick.height
								}
							}

							onTextChanged: {
								commitTimer.restart()
							}

							onEditingFinished: {
								commitTimer.stop()
								multiLineTextParamEditor.commitText(textEdit.text)
							}

							Timer {
								id: commitTimer

								interval: multiLineTextParamEditor.editingFinishedTimerInterval

								onTriggered: {
									multiLineTextParamEditor.commitText(textEdit.text)
								}
							}
						}
					}
				}
			}
		}
	}
}
