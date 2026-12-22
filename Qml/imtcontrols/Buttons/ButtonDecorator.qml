import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

DecoratorBase {
	id: commonButtonDecorator

	width: Math.max(content.width + Style.marginM * 2, widthDefault)
	height: Style.buttonHeightM;

	clip: true;

	property int maxTextWidth: Style.sizeHintXXS;
	property int minTextWidth: Style.controlHeightS;
	property int contentSpacing: Style.marginM;
	property int contentLeftMargin: Style.marginM;
	property alias contentWidth: content.width;
	property real decoratorWidth: Math.max(content.width + Style.marginM * 2, widthDefault)

	property int widthDefault: 0;
	property alias icon: iconObj
	property alias arrowIconAlias: arrowIcon
	property alias font: textObj.font
	property string fontFamily: (baseElement && baseElement.font && baseElement.fontFamily) ? baseElement.font.fontFamily : Style.fontFamily
	property int fontSize:  (baseElement && baseElement.font) ? baseElement.font.pixelSize : Style.fontSizeM
	property alias textColor: textObj.color
	property alias color: background.color
	property alias radius: background.radius
	property alias border: background.border

	property alias backgroundItem: background

	property bool contentCentered: true;
	property bool textIsCropped: textObj.text !== "" && helperText.width > textObj.width;
	property real maxContentWidth: helperText.width + 2*Style.marginM;

	property string tooltipText: baseElement && baseElement.tooltipText !== "" ? baseElement.tooltipText : (textIsCropped ? textObj.text : "");
	// The state of the button is read here only: reading baseElement.enabled in the color bindings while a button with
	// its own decorator is still being built re-enters them (a binding loop)
	property bool enabled: baseElement ? baseElement.enabled : false;
	property bool isMenuButton: (!baseElement || baseElement.isMenuButton == undefined) ? false : baseElement.isMenuButton;

	// "default" | "primary" | "danger": a filled, accent-colored button for the
	// one affirmative or destructive action on a screen.
	property string variant: (!baseElement || baseElement.variant == undefined) ? "default" : baseElement.variant;
	property bool isPrimary: commonButtonDecorator.variant === "primary";
	property bool isDanger: commonButtonDecorator.variant === "danger";

	property string variantColor: commonButtonDecorator.isPrimary ? Style.buttonPrimaryColor : commonButtonDecorator.isDanger ? Style.buttonDangerColor : Style.buttonColor;
	property string variantHoverColor: commonButtonDecorator.isPrimary ? Style.buttonPrimaryHoverColor : commonButtonDecorator.isDanger ? Style.buttonDangerHoverColor : Style.buttonHoverColor;
	property string variantPressedColor: commonButtonDecorator.isPrimary ? Style.buttonPrimaryPressedColor : commonButtonDecorator.isDanger ? Style.buttonDangerPressedColor : Style.buttonPressedColor;
	property string variantBorderColor: commonButtonDecorator.isPrimary ? Style.buttonPrimaryBorderColor : commonButtonDecorator.isDanger ? Style.buttonDangerBorderColor : Style.buttonBorderColor;
	property string variantTextColor: commonButtonDecorator.isPrimary ? Style.buttonPrimaryTextColor : commonButtonDecorator.isDanger ? Style.buttonDangerTextColor : Style.buttonTextColor;

	signal mouseEntered(real mouseX, real mouseY);
	signal mouseExited(real mouseX, real mouseY);
	signal mousePositionChanged(real mouseX, real mouseY);

	onContentCenteredChanged: {
		setAnchors();
	}

	onContentLeftMarginChanged: {
		setAnchors();
	}

	function setAnchors(){
		if (contentCentered){
			content.anchors.left = undefined;
			content.anchors.horizontalCenter = commonButtonDecorator.horizontalCenter;
		}
		else{
			content.anchors.horizontalCenter = undefined;
			content.anchors.left = commonButtonDecorator.left;
			content.anchors.leftMargin = commonButtonDecorator.contentLeftMargin;
		}
	}

	function closeTooltip(){
		//console.log("closeTooltip", tooltip)
		if(tooltip && tooltip.openST){
			tooltip.closeTooltip();
		}
	}

	onBaseElementChanged: {
		if(baseElement){
			baseElement.exited.connect(commonButtonDecorator.mouseExited);
			baseElement.entered.connect(commonButtonDecorator.mouseEntered);
			if (baseElement.positionChanged) baseElement.positionChanged.connect(commonButtonDecorator.mousePositionChanged);
			if (baseElement.closeTooltip) baseElement.closeTooltip.connect(commonButtonDecorator.closeTooltip);
		}
	}

	Component.onDestruction: {
		if(baseElement){
			if (baseElement.exited) baseElement.exited.disconnect(commonButtonDecorator.mouseExited);
			if (baseElement.entered) baseElement.entered.disconnect(commonButtonDecorator.mouseEntered);
			if (baseElement.positionChanged) baseElement.positionChanged.disconnect(commonButtonDecorator.mousePositionChanged);
			if (baseElement.closeTooltip) baseElement.closeTooltip.disconnect(commonButtonDecorator.closeTooltip);
		}
	}

	onMousePositionChanged: {
		if(tooltip.text !== "" && enabled){
			if(mouseX >= 0 && mouseX <= baseElement.width && mouseY >= 0 && mouseY <= baseElement.height){
				tooltip.show(mouseX, mouseY);
			}
			else{
				closeTooltip();
			}
		}
	}

	onMouseExited: {
		closeTooltip();
	}

	onEnabledChanged: {
		if (!enabled){
			closeTooltip()
		}
	}

	Rectangle {
		id: background

		anchors.fill: parent
		radius: Style.buttonRadius
		color: !commonButtonDecorator.baseElement ? "transparent" :
													!commonButtonDecorator.enabled ?
														Style.buttonInactiveColor : commonButtonDecorator.baseElement.down || commonButtonDecorator.baseElement.checked ?
															commonButtonDecorator.variantPressedColor : commonButtonDecorator.baseElement.hovered ?
																commonButtonDecorator.variantHoverColor : commonButtonDecorator.variantColor
		border.width: Style.buttonBorderWidth
		border.color: !commonButtonDecorator.baseElement ? "transparent" :
														   !commonButtonDecorator.enabled ? Style.buttonBorderInactiveColor :
																									 commonButtonDecorator.variantBorderColor
	}

	Rectangle {
		id: focusRing

		anchors.fill: parent
		radius: Style.buttonRadius
		color: "transparent"
		border.width: Style.focusRingWidth
		border.color: Style.focusRingColor
		visible: commonButtonDecorator.baseElement ? commonButtonDecorator.enabled && commonButtonDecorator.baseElement.activeFocus : false
	}

	// Primer focusOutlineOnEmphasis: a light band between the ring and a colored fill
	Rectangle {
		id: focusRingInner

		anchors.fill: parent
		anchors.margins: Style.focusRingWidth
		radius: Style.buttonRadius - Style.focusRingWidth
		color: "transparent"
		border.width: 1
		border.color: Style.buttonPrimaryTextColor
		visible: focusRing.visible && (commonButtonDecorator.isPrimary || commonButtonDecorator.isDanger)
	}

	Item {
		id: content;

		anchors.verticalCenter: commonButtonDecorator.verticalCenter;
		anchors.horizontalCenter: commonButtonDecorator.horizontalCenter;

		//width: iconObj.width + textItem.width + Style.marginM;
		width: iconObj.width + textItem.width + commonButtonDecorator.contentSpacing + commonButtonDecorator.isMenuButton * (arrowIcon.width + commonButtonDecorator.contentSpacing);
		height: Math.max(iconObj.height, textItem.height)

		Image {
			id: iconObj

			anchors.verticalCenter: content.verticalCenter;
			anchors.left: parent.left;

			property real _iconW: (isEmpty || !commonButtonDecorator.baseElement) ? 0 :
								  (commonButtonDecorator.baseElement.icon && commonButtonDecorator.baseElement.icon.width !== 0) ?
								  commonButtonDecorator.baseElement.icon.width : Style.iconSizeS

			// Without an explicit height the icon stays square: follow the actual width,
			// which a derived decorator may override through icon.width.
			property real _iconH: (isEmpty || !commonButtonDecorator.baseElement) ? 0 :
								  (commonButtonDecorator.baseElement.icon && commonButtonDecorator.baseElement.icon.height !== 0) ?
								  commonButtonDecorator.baseElement.icon.height : iconObj.width

			width: _iconW
			height: _iconH

			sourceSize.width: iconObj.width
			sourceSize.height: iconObj.height
			source: !commonButtonDecorator.baseElement ? "" :
														(commonButtonDecorator.baseElement.icon && commonButtonDecorator.baseElement.icon.source !== "") ?
															 commonButtonDecorator.baseElement.icon.source :
															 commonButtonDecorator.baseElement.iconSource ? commonButtonDecorator.baseElement.iconSource: "";
			visible: source != "" && source != undefined;
			property bool isEmpty : source == "" || source == undefined
		}



		Item {
			id: textItem;

			anchors.centerIn:  iconObj && iconObj.visible ? undefined : content;
			//anchors.horizontalCenter: iconObj && iconObj.visible ? undefined : content.horizontalCenter;
			anchors.horizontalCenterOffset: commonButtonDecorator.isMenuButton ? -(arrowIcon.width + commonButtonDecorator.contentSpacing)/2 : 0
			anchors.verticalCenter: content.verticalCenter;
			anchors.left: iconObj && iconObj.visible ? iconObj.right : undefined;
			anchors.leftMargin: iconObj && iconObj.visible ? commonButtonDecorator.contentSpacing : 0;

			width: !isEmpty ? helperText.width > commonButtonDecorator.maxTextWidth ? commonButtonDecorator.maxTextWidth : helperText.width : -Style.marginM;
			height: textObj.height;

			//visible: textObj.text !== "";
			property bool isEmpty: textObj.text === "";



			Text {
				id: textObj

				width: parent.width;

				color: !commonButtonDecorator.baseElement ? "transparent" : (commonButtonDecorator.baseElement.font && commonButtonDecorator.baseElement.font.color !== "") ? commonButtonDecorator.baseElement.font.color : commonButtonDecorator.enabled ? commonButtonDecorator.variantTextColor : Style.buttonInactiveTextColor

				font.pixelSize: commonButtonDecorator.fontSize;
				font.family: commonButtonDecorator.fontFamily;

				// Menu items show user data, like organization names: never markup
				text: !commonButtonDecorator.baseElement ? "" : commonButtonDecorator.baseElement.text
				textFormat: Text.PlainText;
				elide: Text.ElideRight;
			}

			Text {
				id: helperText;

				// Include decorator overrides (weight, spacing, etc.) in the text measurement.
				font: textObj.font;

				text: textObj.text;
				textFormat: Text.PlainText;

				visible: false;
			}
		}

		Image {
			id: arrowIcon;

			anchors.right: parent.right;
			anchors.verticalCenter: parent.verticalCenter;

			width: Style.iconSizeXS;
			height: Style.iconSizeXXS;

			rotation: !commonButtonDecorator.baseElement ? 0 : commonButtonDecorator.baseElement.isOpen ? 180 : 0
			source:  "../../../" + Style.getIconPath("Icons/Down", Icon.State.On, Icon.Mode.Normal)


			sourceSize.width: width;
			sourceSize.height: height;

			visible: commonButtonDecorator.isMenuButton;

		}
	}

	CustomTooltip {
		id: tooltip;

		text: commonButtonDecorator.tooltipText;
		fitToTextWidth: false;
		componentMinHeight: Style.controlHeightM;

		fitToHCenter: true;

		function hide(){
			closeTooltip();
		}

		function show(xX, yY){
			if (text !== ""){
				openTooltip(xX, yY);
			}
		}
	}

	function setDecoratorWidth(widthArg){
		width = widthArg
	}

}


