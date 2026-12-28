import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import Qt.labs.platform 1.1

FileDialog {
	id: importFileDialog_
	title: qsTr("Import file")
	fileMode: FileDialog.OpenFile
	nameFilters: ["All files (*)"]

	property var mimeTypes: [];
	property bool loadingInParts: false;

	signal importDialogResult(string fileName, string fileNameWithExtension, string encodedData, string mimeType)
	signal beginImport(string fileNameWithExt, string filePath, string fileSize)
	// The file chosen has none of the extensions of nameFilters: "All files" of the system dialog offers it anyway
	signal unsupportedFileChosen(string fileNameWithExtension)

	// A filter may name several extensions, "Images (*.png *.jpg)", or all files, "All files (*)"
	function getDialogNameFilterIndex(nameFilters, fileExt){
		for (let i = 0; i < nameFilters.length; i++){
			let nameFilter = nameFilters[i];
			let patterns = nameFilter.substring(nameFilter.lastIndexOf("(") + 1, nameFilter.lastIndexOf(")")).toLowerCase().split(" ");
			if (patterns.indexOf("*") >= 0 || patterns.indexOf("*." + fileExt.toLowerCase()) >= 0){
				return i;
			}
		}

		return -1;
	}

	onAccepted: {
		let filePath;
		let fileSize = 0;
		if (Qt.platform.os == "web"){
			filePath = importFileDialog_.file.toString()
			fileSize = filePath.size;
		}
		else {
			filePath = importFileDialog_.file.toString()
		}

		let mimeType = ""
		if (Qt.platform.os == "web"){
			let fileName = filePath.name
			let fileNameWithExt = fileName;
			let data = filePath.name.split('.')
			let ext = "";
			if (data.length > 0){
				ext = data[data.length -1]
				fileName = data[0]
				for(let i = 1; i < (data.length - 1); i++){
					fileName += "." + data[i]
				}
			}
			if (!loadingInParts){
				let index = getDialogNameFilterIndex(importFileDialog_.nameFilters, ext)
				if (index < 0){
					importFileDialog_.unsupportedFileChosen(fileNameWithExt)
					return
				}

				let reader = new FileReader()

				reader.readAsDataURL(filePath)

				reader.onload = function(){
					let encodedContentWithHeader = reader.result
					let encodedContent = encodedContentWithHeader.replace(/^.{0,}base64,/, '')

					mimeType = index < mimeTypes.length ? mimeTypes[index] : ""

					let fileNameWithExtension = fileName + "." + ext;

					importDialogResult(fileName, fileNameWithExtension, encodedContent, mimeType);
				}.bind(this)

			}
			else {
				beginImport(fileNameWithExt, filePath, fileSize);
			}
		}//web
		else {
			// A URL: its special characters are encoded, and on Windows a slash stands before the drive
			filePath = decodeURIComponent(filePath.replace(/^file:\/\//, "")).replace(/^\/([A-Za-z]:)/, "$1")

			let fileName = filePath
			let fileNameWithExt = fileName;
			let ext = "";
			let parts = filePath.split('/')
			if (parts.length > 0){
				fileNameWithExt = parts[parts.length - 1];
				let data = parts[parts.length - 1].split('.')
				if (data.length > 0){
					ext = data[data.length - 1]
					fileName = data[0]
					for(let i = 1; i < (data.length - 1); i++){
						fileName += "." + data[i]
					}
				}
			}
			if(!loadingInParts){
				let index = getDialogNameFilterIndex(importFileDialog_.nameFilters, ext)
				if (index < 0){
					importFileDialog_.unsupportedFileChosen(fileNameWithExt)
					return
				}
				fileIO.source = filePath
				let fileData = fileIO.read()
				fileSize = fileData.length;
				let encodedData = Qt.btoa(fileData);
				mimeType = index < mimeTypes.length ? mimeTypes[index] : ""

				let fileNameWithExtension = fileName + "." + ext;

				importDialogResult(fileName, fileNameWithExtension, encodedData, mimeType);
			}
			else {
				fileIO.source = filePath
				fileSize = fileIO.size()
				beginImport(fileNameWithExt, filePath, fileSize)
			}
		}
	}//onAccepted

	FileIO {
		id: fileIO
	}
}
