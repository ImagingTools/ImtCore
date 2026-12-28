.pragma library

// Sends a GraphQL request of a GqlModel or a GqlRequest; finished(status, responseText, requestId) gets the reply.
// The access token goes with every request of the application (XMLHttpRequest.QMLAuthToken).
function post(sender, query, headers, finished){
	let xhr = new XMLHttpRequest()
	let requestId = headers && headers["X-Request-ID"] ? String(headers["X-Request-ID"]) : ""

	// XmlHttpRequestProxy tells by it whose request was refused
	xhr.gqlRequest = sender

	xhr.onreadystatechange = function(){
		if (xhr.readyState === XMLHttpRequest.DONE){
			finished(xhr.status, xhr.responseText, requestId)
		}
	}

	xhr.open("POST", "../../graphql")
	xhr.setRequestHeader("Content-Type", "application/x-www-form-urlencoded")

	let hasProductId = false
	for (let name in headers){
		xhr.setRequestHeader(name, String(headers[name]))
		hasProductId = hasProductId || name.toLowerCase() === "productid"
	}

	if (XMLHttpRequest.QMLProductId && !hasProductId){
		xhr.setRequestHeader("productId", XMLHttpRequest.QMLProductId)
	}

	xhr.send(String(query))

	return true
}
