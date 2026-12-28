import QtQuick 2.12

/*
	imtqml::CRemoteFileController for an application without the C++ of ImtCore.
	A file to send is a file of a FileDialog, a file to get is opened by its url.
*/
QtObject {
	id: root

	property string state
	property string json
	property string prefix
	property string downloadedFileLocation
	property string downloadedFilePath

	signal progress(real bytesLoaded, real bytesTotal)
	signal fileDeleted(var url)
	signal fileDownloaded(string filePath)
	signal fileUploaded(var url)
	signal fileExists(var url)
	signal fileDownloadFailed()
	signal fileUploadFailed()

	function sendFile(file){
		root.state = "Loading"

		let xhr = new XMLHttpRequest()
		xhr.onreadystatechange = function(){
			if (!root || xhr.readyState !== XMLHttpRequest.DONE){
				return
			}

			if (xhr.status === 409){
				root.json = root.__existingFileId(xhr.responseText)
				root.fileExists(file)
			}
			else if (xhr.status >= 200 && xhr.status < 300){
				root.json = xhr.responseText
				root.state = "Ready"
				root.fileUploaded(file)
			}
			else{
				root.state = "Error"
				root.fileUploadFailed()
			}
		}

		if (xhr.upload){
			xhr.upload.onprogress = function(event){
				root.progress(event.loaded, event.total)
			}
		}

		xhr.open("POST", root.__url(file.name))
		xhr.setRequestHeader("Content-Type", "application/octet-stream")
		xhr.send(file)

		return true
	}

	function getFile(fileId, fileName){
		return Qt.openUrlExternally(root.__url(fileName + "?FileId=" + fileId))
	}

	function deleteFile(fileId, fileUrl){
		root.state = "Loading"

		let xhr = new XMLHttpRequest()
		xhr.onreadystatechange = function(){
			if (!root || xhr.readyState !== XMLHttpRequest.DONE){
				return
			}

			root.json = xhr.responseText
			root.state = "Ready"
			root.fileDeleted(fileUrl)
		}

		xhr.open("DELETE", root.__url(fileId))
		xhr.send(fileId)

		return true
	}

	function __url(path){
		return ("../../" + (root.prefix || "files") + "/" + path).replace(/([^:])\/\//g, "$1/")
	}

	// The page of the error 409 has the id of the existing file in its third paragraph
	function __existingFileId(page){
		let paragraphs = page.match(/<p\b[^>]*>[\s\S]*?<\/p>/gi)

		return paragraphs && paragraphs.length > 2 ? paragraphs[2].replace(/<\/?p\b[^>]*>/gi, "") : page
	}
}
