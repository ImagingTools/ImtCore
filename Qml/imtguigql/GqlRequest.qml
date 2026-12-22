import QtQuick 2.12
import imtcontrols 1.0

QtObject {
	id: root;
	
	property string json;
	property string state;
	
	function setGqlQuery(gqlData, headers){
		root.state = "Loading"

		let xhr = new XMLHttpRequest

		xhr.gqlRequest = root;

		// Installed before send(): XmlHttpRequestProxy wraps send() and captures the
		// handler that exists at that moment, so assigning ours afterwards replaced
		// the proxy's 401/403 hook (it survived only through the proxy's separate
		// "loadend" listener). It also closes the race where DONE is reached before
		// a handler exists at all.
		xhr.onreadystatechange = function(){
			if (xhr.readyState !== XMLHttpRequest.DONE){
				return;
			}

			// Concurrent replies can have the same outcome. Each must notify the sender.
			if (root.state !== "Loading"){
				root.state = "Loading"
			}

			if (xhr.status === 200){
				root.json = xhr.responseText;
				root.state = "Ready";
			}
			else if (xhr.status === 401){
				root.state = "Unauthorized";
			}
			else if (xhr.status === 403){
				root.state = "Forbidden";
			}
			else{
				root.state = "Error";
			}
		}

		xhr.open("POST", "../../graphql")

		if(headers){
			for(let name in headers){
				xhr.setRequestHeader(name, headers[name])
			}
		}

		xhr.send(gqlData)
	}
}
