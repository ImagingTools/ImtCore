import QtQuick 2.12
import QtTest 1.12
import imtguigql 1.0
import imtqmltest 1.0

TestCase {
	id: testCase

	name: "GqlImageTileLoader"

	// Records what the loader gives to the shape (TiledImageShape2d interface)
	QtObject {
		id: testShape

		property string imageId: "img"
		property string windowId: "0,100"
		property var images: []
		property var errors: []

		function setTileImage(url, imageSource){
			images.push({"url": url, "source": imageSource})
		}

		function setTileError(url){
			errors.push(url)
		}
	}

	// The same image with a lookup table
	QtObject {
		id: lutShape

		property string imageId: "img"
		property string windowId: "0,100"
		property string lutId: "heat"
		property var images: []
		property var errors: []

		function setTileImage(url, imageSource){
			images.push({"url": url, "source": imageSource})
		}

		function setTileError(url){
			errors.push(url)
		}
	}

	GqlImageTileLoader {
		id: tileLoader

		maxTilesPerRequest: 2
	}

	function createTile(level, column, row){
		return {"level": level, "column": column, "row": row, "url": "img/" + level + "/" + column + "/" + row + "?window=0,100"}
	}

	function init(){
		GqlTestTransport.reset()
		tileLoader.pendingTiles = []
		testShape.images = []
		testShape.errors = []
		lutShape.images = []
		lutShape.errors = []
	}

	function test_requestsInBatches(){
		GqlTestTransport.queueResponse("GetImageTiles", '{"data":{"GetImageTiles":{"imageId":"img","window":"0,100","tiles":['
					+ '{"level":2,"column":0,"row":0,"width":64,"height":64,"imageFormat":"PNG","imageData":"AAAA"},'
					+ '{"level":0,"column":1,"row":0,"width":256,"height":256,"imageFormat":"JPEG","imageData":"BBBB"}]}}}')
		GqlTestTransport.queueResponse("GetImageTiles", '{"data":{"GetImageTiles":{"imageId":"img","window":"0,100","tiles":[]}}}')

		tileLoader.requestTile(testShape, createTile(0, 1, 0))
		tileLoader.requestTile(testShape, createTile(0, 2, 0))
		tileLoader.requestTile(testShape, createTile(2, 0, 0))

		tryCompare(GqlTestTransport, "requestCount", 2)
		tryVerify(function(){ return testShape.images.length === 2 && testShape.errors.length === 1 })

		// The coarsest tile is sent first, at most two tiles in one request
		let request = GqlTestTransport.parseRequest(GqlTestTransport.requests()[0].body)
		verify(request.parsed)
		compare(request.commandId, "GetImageTiles")
		compare(request.params.input.imageId, "img")
		compare(request.params.input.window, "0,100")
		compare(request.params.input.tiles.length, 2)
		compare(request.params.input.tiles[0].level, 2)

		request = GqlTestTransport.parseRequest(GqlTestTransport.requests()[1].body)
		compare(request.params.input.tiles.length, 1)
		compare(request.params.input.tiles[0].column, 2)

		compare(testShape.images[0].url, "img/2/0/0?window=0,100")
		compare(testShape.images[0].source, "data:image/png;base64,AAAA")
		compare(testShape.images[1].url, "img/0/1/0?window=0,100")
		compare(testShape.images[1].source, "data:image/jpeg;base64,BBBB")

		// The tile the server left out
		compare(testShape.errors, ["img/0/2/0?window=0,100"])
		compare(tileLoader.runningRequests, 0)
	}

	function test_releasedTileIsNotSent(){
		tileLoader.requestTile(testShape, createTile(0, 0, 0))
		tileLoader.releaseTile(testShape, "img/0/0/0?window=0,100")

		wait(50)
		compare(GqlTestTransport.requestCount, 0)
	}

	function test_failedRequest(){
		GqlTestTransport.queueStatus("GetImageTiles", 500)

		tileLoader.requestTile(testShape, createTile(1, 0, 0))

		tryVerify(function(){ return testShape.errors.length === 1 })
		compare(testShape.errors[0], "img/1/0/0?window=0,100")
		compare(testShape.images.length, 0)
		compare(tileLoader.runningRequests, 0)
	}

	function test_lookupTableInRequest(){
		GqlTestTransport.queueResponse("GetImageTiles", '{"data":{"GetImageTiles":{"imageId":"img","window":"0,100","tiles":['
					+ '{"level":0,"column":0,"row":0,"width":256,"height":256,"imageFormat":"PNG","imageData":"AAAA"}]}}}')
		GqlTestTransport.queueResponse("GetImageTiles", '{"data":{"GetImageTiles":{"imageId":"img","window":"0,100","lut":"heat","tiles":['
					+ '{"level":0,"column":0,"row":0,"width":256,"height":256,"imageFormat":"PNG","imageData":"BBBB"}]}}}')

		// Tiles with different lookup tables are sent in different requests
		let lutTile = {"level": 0, "column": 0, "row": 0, "url": "img/0/0/0?window=0,100&lut=heat"}
		tileLoader.requestTile(testShape, createTile(0, 0, 0))
		tileLoader.requestTile(lutShape, lutTile)

		tryCompare(GqlTestTransport, "requestCount", 2)
		tryVerify(function(){ return testShape.images.length === 1 && lutShape.images.length === 1 })

		let request = GqlTestTransport.parseRequest(GqlTestTransport.requests()[0].body)
		// Without a lookup table: lut is missing or empty (the string of the SDL input object), the server takes both as none
		verify(!request.params.input.lut)
		compare(request.params.input.tiles.length, 1)

		request = GqlTestTransport.parseRequest(GqlTestTransport.requests()[1].body)
		compare(request.params.input.lut, "heat")
		compare(request.params.input.window, "0,100")
		compare(request.params.input.tiles.length, 1)

		compare(lutShape.images[0].url, "img/0/0/0?window=0,100&lut=heat")
		compare(lutShape.images[0].source, "data:image/png;base64,BBBB")
	}

	function test_loadLookupTables(){
		GqlTestTransport.queueResponse("GetLookupTables", '{"data":{"GetLookupTables":{"lookupTables":['
					+ '{"id":"heat","name":"Heat"},{"id":"rainbow"}]}}}')

		let result = null
		tileLoader.loadLookupTables(function(lookupTables){ result = lookupTables })

		tryVerify(function(){ return result !== null })
		compare(GqlTestTransport.parseRequest(GqlTestTransport.requests()[0].body).commandId, "GetLookupTables")
		compare(result.length, 2)
		compare(result[0].id, "heat")
		compare(result[0].name, "Heat")
		compare(result[1].id, "rainbow")
		compare(result[1].name, "rainbow")
	}

	function test_loadLookupTablesFailed(){
		GqlTestTransport.queueStatus("GetLookupTables", 500)

		let result = null
		tileLoader.loadLookupTables(function(lookupTables){ result = lookupTables })

		tryVerify(function(){ return result !== null })
		compare(result.length, 0)
	}
}
