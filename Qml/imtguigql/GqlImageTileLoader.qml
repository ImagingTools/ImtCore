import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtguigql 1.0
import imt2dImageTilesSdl 1.0


/**
	Loads the tiles of TiledImageShape2d with the GraphQL query GetImageTiles (Sdl/imt2d/1.0/ImageTiles.sdl,
	imt2dgql::CImageTileControllerComp). The tiles requested in one paint are collected and sent together,
	at most maxTilesPerRequest in one request. Each tile is given to the shape as a data URL.

	Usage:
		GqlImageTileLoader {
			id: tileLoader
		}

		GraphicsShapeFactoryManager {
			tileLoader: tileLoader
		}
*/
QtObject {
	id: root

	property string permissionPath: ""

	// Must not exceed the MaxTilesPerRequest attribute of the controller
	property int maxTilesPerRequest: 64

	// Requests that are sent at the same time; further tiles wait
	property int maxRunningRequests: 4

	// The tiles to send: {"shape", "imageId", "window", "lut", "tile", "order"}
	property var pendingTiles: []
	property int requestOrder: 0
	property int runningRequests: 0
	property bool isSendRequested: false

	function getHeaders(){
		return {}
	}

	// TiledImageShape2d.tileLoader interface

	function requestTile(shape, tile){
		let lutId = shape.lutId !== undefined ? shape.lutId : ""
		pendingTiles.push({"shape": shape, "imageId": shape.imageId, "window": shape.windowId, "lut": lutId, "tile": tile, "order": requestOrder++})
		requestSend()
	}

	function releaseTile(shape, tileKey){
		for (let i = pendingTiles.length - 1; i >= 0; i--){
			if (pendingTiles[i].shape === shape && pendingTiles[i].tile.url === tileKey){
				pendingTiles.splice(i, 1)
			}
		}
	}

	// Sending

	function requestSend(){
		if (!isSendRequested){
			isSendRequested = true
			Qt.callLater(sendPendingTiles)
		}
	}

	// Sends the pending tiles, each request with the tiles of one shape, image, window and lookup table
	function sendPendingTiles(){
		isSendRequested = false

		// The coarser levels first: they cover the view until the finer tiles arrive.
		// Within a level in the order of the requests (the sort of the JS engine is not stable)
		pendingTiles.sort(function(entry1, entry2){
			if (entry1.tile.level !== entry2.tile.level){
				return entry2.tile.level - entry1.tile.level
			}

			return entry1.order - entry2.order
		})

		while (pendingTiles.length > 0 && runningRequests < maxRunningRequests){
			let first = pendingTiles[0]
			let batch = []
			let rest = []
			for (let i = 0; i < pendingTiles.length; i++){
				let entry = pendingTiles[i]
				if (batch.length < maxTilesPerRequest
							&& entry.shape === first.shape && entry.imageId === first.imageId
							&& entry.window === first.window && entry.lut === first.lut){
					batch.push(entry.tile)
				}
				else{
					rest.push(entry)
				}
			}

			pendingTiles = rest

			sendTiles(first.shape, first.imageId, first.window, batch, first.lut)
		}
	}

	function sendTiles(shape, imageId, windowId, tiles, lutId){
		let input = inputComp.createObject(root)
		input.m_imageId = imageId
		if (windowId !== ""){
			input.m_window = windowId
		}
		if (lutId){
			input.m_lut = lutId
		}

		input.emplaceTiles()
		for (let i = 0; i < tiles.length; i++){
			let tileIndex = input.createTilesArrayElement()
			tileIndex.m_level = tiles[i].level
			tileIndex.m_column = tiles[i].column
			tileIndex.m_row = tiles[i].row
			input.m_tiles.appendElement(tileIndex)
		}

		let request = requestComp.createObject(root, {"shape": shape, "tiles": tiles})
		runningRequests++
		request.send(input) // not sent: finished(-1) is emitted at once

		input.destroy()
	}

	// The response: the tiles go to the shape, missing tiles are reported as errors
	function onTilesReceived(shape, tiles, tileList){
		if (!shape){
			return // destroyed in the meantime
		}

		let receivedKeys = []
		if (tileList && tileList.m_tiles){
			for (let i = 0; i < tileList.m_tiles.count; i++){
				let sdlTile = tileList.m_tiles.get(i).item
				let tile = findTile(tiles, sdlTile.m_level, sdlTile.m_column, sdlTile.m_row)
				if (tile){
					receivedKeys.push(tile.url)
					shape.setTileImage(tile.url, "data:" + getMimeType(sdlTile.m_imageFormat) + ";base64," + sdlTile.m_imageData)
				}
			}
		}

		for (let i = 0; i < tiles.length; i++){
			if (receivedKeys.indexOf(tiles[i].url) < 0){
				shape.setTileError(tiles[i].url)
			}
		}
	}

	function findTile(tiles, level, column, row){
		for (let i = 0; i < tiles.length; i++){
			if (tiles[i].level === level && tiles[i].column === column && tiles[i].row === row){
				return tiles[i]
			}
		}

		return null
	}

	function getMimeType(imageFormat){
		if (imageFormat == "JPEG"){
			return "image/jpeg"
		}

		return "image/png"
	}

	function onRequestFinished(request, status){
		runningRequests--
		if (status === 1){
			onTilesReceived(request.shape, request.tiles, request.sdlObject)
		}
		else if (request.shape){
			for (let i = 0; i < request.tiles.length; i++){
				request.shape.setTileError(request.tiles[i].url)
			}
		}

		request.destroy()

		if (pendingTiles.length > 0){
			requestSend()
		}
	}

	// The lookup tables of the server (GetLookupTables): callback([{"id", "name"}]); an empty list on an error
	function loadLookupTables(callback){
		let request = lookupTablesRequestComp.createObject(root, {"callback": callback})
		request.send(null)
	}

	function onLookupTablesFinished(request, status){
		let lookupTables = []
		let lookupTableList = request.sdlObject
		if (status === 1 && lookupTableList && lookupTableList.m_lookupTables){
			for (let i = 0; i < lookupTableList.m_lookupTables.count; i++){
				let lookupTable = lookupTableList.m_lookupTables.get(i).item
				let lutId = String(lookupTable.m_id)
				let name = lookupTable.m_name ? String(lookupTable.m_name) : lutId // a missing string is "" in QML
				lookupTables.push({"id": lutId, "name": name})
			}
		}

		if (request.callback){
			request.callback(lookupTables)
		}

		request.destroy()
	}

	property Component inputComp: Component {
		GetImageTilesInput {}
	}

	property Component lookupTablesRequestComp: Component {
		GqlSdlRequestSender {
			id: lookupTablesRequest

			property var callback: null

			gqlCommandId: Imt2dImageTilesSdlCommandIds.s_getLookupTables
			permissionPath: root.permissionPath

			sdlObjectComp: Component {
				LookupTableList {}
			}

			onFinished: {
				root.onLookupTablesFinished(lookupTablesRequest, status)
			}

			function getHeaders(){
				return root.getHeaders()
			}

			function onError(message, type){
				console.warn("GqlImageTileLoader:", message)
				lookupTablesRequest.finished(-1)
			}
		}
	}

	property Component requestComp: Component {
		GqlSdlRequestSender {
			id: tileRequest

			property var shape: null
			property var tiles: []

			gqlCommandId: Imt2dImageTilesSdlCommandIds.s_getImageTiles
			permissionPath: root.permissionPath

			sdlObjectComp: Component {
				ImageTileList {}
			}

			onFinished: {
				root.onRequestFinished(tileRequest, status)
			}

			function getHeaders(){
				return root.getHeaders()
			}

			// Missing tiles are drawn from a coarser level: no message popup
			function onError(message, type){
				console.warn("GqlImageTileLoader:", message)
				tileRequest.finished(-1)
			}
		}
	}
}
