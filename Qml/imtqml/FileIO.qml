import QtQuick 2.12

/*
	imtqml::FileIO for an application without the C++ of ImtCore: the file is read and written by its url.
*/
QtObject {
	id: root

	property string source

	signal error(string msg)

	function setSource(source){
		root.source = source
	}

	function read(){
		return root.__request("GET", undefined) || ""
	}

	function write(data){
		return root.__request("PUT", data) !== null
	}

	function __request(method, data){
		if (root.source === ""){
			return null
		}

		try {
			let xhr = new XMLHttpRequest()
			xhr.open(method, /^file:/i.test(root.source) ? root.source : "file:///" + root.source, false)
			xhr.send(data)

			return xhr.responseText
		}
		catch (error){
			root.error(error.message)
		}

		return null
	}
}
