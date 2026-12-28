import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

Item {
	id: timeInput;

	width: 64;
	height: column.height;

	property int inputHeight: Style.controlHeightM;
	property int fontSize: Style.fontSizeM;

	property string fontColor: Style.textColor;
	property alias radius: input.radius;
	property alias color: input.color;
	property bool readOnly: false;

	property int timeInputDialogWidth: Style.sizeHintBXS;
	property int timeInputDialogHeight: 90;

	property string placeHolderText: "hh:mm";

	property var timeRegExpFull: /^(([0-1]\d)|(2[0-3])):[0-5]\d$/
	property var timeRegExp: /^[0-9:]{0,5}$/

	property bool canShowCurrentTime: true;
	property bool hasTitle: true;

	property bool  isError: false;

	// Gets the focus after Enter; Tab goes on in the usual order
	property Item tabKeyItem: null;

	property alias inputItem: input;

	property string selectedTime: "00:00";

	signal timeChanged(string value);
	signal dialogClosed();

	Component.onCompleted:{
		if(canShowCurrentTime && selectedTime == "00:00"){
			showCurrentTime();
		}
	}

	function checkDateFormat(str){
		//console.log("Check Date Format")
		str = correctTimeFormat(str);
		// A wrong time only frames the field
		timeInput.isError = str.match(timeInput.timeRegExpFull) === null;

		return !timeInput.isError;
	}

	function applyText(){
		if(!timeInput.checkDateFormat(input.text)){
			return false;
		}

		if(input.text !== timeInput.selectedTime){
			timeInput.selectedTime = input.text;
			timeInput.timeChanged(input.text);
		}

		return true;
	}

	function correctTimeFormat(str){
		let str_ = str;
		let reg = /^\d{0,2}:\d{0,2}$/
		if(str.match(reg) === null){
			return str;
		}
		let arr = str.split(":");
		let hours = arr[0];
		let minutes = arr[1];
		if(String(hours).length == 1){
			hours = "0" + hours;
		}
		if(String(hours).length == 0){
			hours = "00";
		}
		if(String(minutes).length == 1){
			minutes = "0" + minutes;
		}
		if(String(minutes).length == 0){
			minutes = "00";
		}
		str_ = hours + ":" + minutes;
		input.text = str_;
		return str_;
	}

	function setTime(str){
		if(str.match(timeInput.timeRegExpFull) === null){
			//console.log("Wrong time format!")
			return false;
		}

		timeInput.selectedTime = str;
		input.text = str
		return true;
	}

	function showCurrentTime(){
		// console.log("showCurrentTime")
		let date = new Date();

		let hours = date.getHours();
		let minutes = date.getMinutes();
		if(String(hours).length == 1){
			hours = "0" + hours;
		}
		if(String(minutes).length == 1){
			minutes = "0" + minutes;
		}

		let time  = hours + ":" + minutes;
		setTime(time);
		timeChanged(time);
	}

	function getHours(){
		let hours
		if(selectedTime !== "" && selectedTime.match(timeInput.timeRegExpFull) !== null){
			hours = selectedTime.slice(0,2);
			if(hours[0] == "0"){
				hours = hours[1]
			}
			return hours;
		}
		return 0;
	}

	function getMinutes(){
		let minutes
		if(selectedTime !== "" && selectedTime.match(timeInput.timeRegExpFull) !== null){
			minutes = selectedTime.slice(3);
			if(minutes[0] == "0"){
				minutes = minutes[1]
			}
			return minutes;
		}
		return 0;
	}

	Column{
		id: column;

		spacing: Style.marginXS;

		Text{
			id: titleText;

			font.family: Style.fontFamily;
			font.pixelSize: timeInput.fontSize;
			color: Style.textColor;

			visible: timeInput.hasTitle;

			text: qsTr("Time:");
		}

		CustomTextField{
			id: input

			width: timeInput.width;
			height: timeInput.inputHeight;

			textSize: timeInput.fontSize;
			fontColor: timeInput.fontColor;
			borderColor: Style.iconColorOnSelected;
			readOnly: timeInput.readOnly

			placeHolderText: timeInput.placeHolderText;
			placeHolderTextSize: timeInput.fontSize-2;

			textInputValidator : RegularExpressionValidator { regularExpression: timeInput.timeRegExp }

			property bool isEmpty: false;

			onVisibleChanged: {
				if(text == ""){
					isEmpty = true;
				}
			}

			onFocusChanged: {
				//console.log("FOCUS:: ", focus)
				if(!focus){
					timeInput.applyText();
					ModalDialogManager.closeByComp(timeInputDialogComp);
				}
				else {
					let hours = timeInput.getHours();
					let minutes = timeInput.getMinutes();

					let point = input.mapToItem(null, 0, input.height + 2);
					let y_ = point.y;
					if(y_ + timeInput.timeInputDialogHeight > ModalDialogManager.activeView.height){
						y_ = point.y - (input.height + 2) - timeInput.timeInputDialogHeight - 2;
					}
					let parameters = {"x": point.x, "y":y_, "hours": hours, "minutes": minutes};

					ModalDialogManager.openDialog(timeInputDialogComp, parameters);
				}
			}
			onAccepted: {
				if(timeInput.applyText() && timeInput.tabKeyItem){
					timeInput.tabKeyItem.forceActiveFocus();
				}
			}

			onTextChanged: {
				if(text !== ""){
					isEmpty = false;
					timeInput.isError = false;
				}

			}

			Rectangle{
				id: frame;

				anchors.fill: parent;

				radius: input.radius;
				color: "transparent";
				border.color: timeInput.isError ? Style.errorTextColor : "transparent";
			}
		}
	}



	Component{
		id: timeInputDialogComp;
		TimeInputDialog{
			id: timeInputDialog;

			// The time is typed in the field meanwhile
			forceFocus: false;
			width: timeInput.timeInputDialogWidth;
			height: timeInput.timeInputDialogHeight;
			readOnly: timeInput.readOnly
			onTimeEdited: {
				input.text = time;
				timeInput.applyText();
			}
			Component.onDestruction:{
				// After a click elsewhere: the next click on the field opens the popup again
				if(input.activeFocus && !timeInputDialog.isEscaped){
					forFocus.forceActiveFocus()
				}
			}
		}
	}

	Item{id: forFocus}


}
