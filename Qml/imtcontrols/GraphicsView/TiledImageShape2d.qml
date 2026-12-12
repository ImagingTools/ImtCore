import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

import imtcontrols 1.0


// A large image shown as a tile pyramid (SDL TiledImageSource): level 0 is the original resolution,
// every further level is half as large. Only the tiles of the level that matches the zoom and lie in
// the visible area are loaded and drawn; until a tile is loaded the area is drawn from a coarser level.
// The view must not rotate the image (the view transform of GraphicsView only scales and moves).
// The tiles are loaded by the canvas from urlTemplate, or by the tileLoader (e.g. GqlImageTileLoader: the GraphQL
// query GetImageTiles), which gives the image of a tile with setTileImage().
GraphicsShapeBase {
	id: tiledImageShape

	property string imageId: ""
	property real imageWidth: 0 // pixels of level 0
	property real imageHeight: 0
	property int tileSize: 256
	property int levelCount: 0 // 0: computed from the image size and the tile size
	property string urlTemplate: "" // {imageId}, {level}, {x}, {y}, {window}, {lut}; empty: the tiles come from tileLoader
	property string windowId: "" // window "lower,upper" applied to the tiles on the server, {window} in urlTemplate
	property string lutId: "" // lookup table that colors gray tiles on the server, {lut} in urlTemplate

	// Position and size of the image in logical coordinates; an empty rectangle: one unit per pixel at (0, 0)
	property rect imageRect: Qt.rect(0, 0, 0, 0)

	// Loads the tiles instead of the canvas: requestTile(shape, tile) and, optional, releaseTile(shape, tileKey).
	// It answers with shape.setTileImage(tile.url, imageSource) or shape.setTileError(tile.url).
	property var tileLoader: null

	// The image source of the tiles given by the tileLoader (tile key -> URL, e.g. a data URL)
	property var tileImages: null

	// Number of tiles kept loaded in the canvas; the least recently drawn ones are unloaded first
	property int maxCachedTiles: 256

	// The keys (URLs) of the requested tiles, the least recently drawn first
	property var cachedTiles: []

	// The keys (URLs) of the tiles drawn or requested in the current paint (they stay loaded)
	property var frameTiles: []

	// The overview (the coarsest level) is used by a GraphicsViewNavigator: its tile stays loaded
	property bool isOverviewUsed: false

	function getLevelCount(){
		if(levelCount > 0){
			return levelCount
		}

		let maxSize = Math.max(imageWidth, imageHeight)
		if(maxSize <= tileSize || tileSize <= 0){
			return 1
		}

		return Math.ceil(Math.log(maxSize / tileSize) / Math.LN2) + 1
	}

	// Number of pixels of level 0 in one pixel of the level
	function getLevelScale(level){
		return Math.pow(2, level)
	}

	function getLevelWidth(level){
		return Math.ceil(imageWidth / getLevelScale(level))
	}

	function getLevelHeight(level){
		return Math.ceil(imageHeight / getLevelScale(level))
	}

	function getColumnCount(level){
		return Math.ceil(getLevelWidth(level) / tileSize)
	}

	function getRowCount(level){
		return Math.ceil(getLevelHeight(level) / tileSize)
	}

	// The key of the tile: the URL from urlTemplate or, without it, "{imageId}/{level}/{x}/{y}?window={window}"
	// with "&lut={lut}" for a lookup table
	function getTileUrl(level, column, row){
		if(urlTemplate === ""){
			let url = imageId + "/" + level + "/" + column + "/" + row + "?window=" + windowId
			if(lutId !== ""){
				url += "&lut=" + lutId
			}

			return url
		}

		return urlTemplate
				.replace("{imageId}", imageId)
				.replace("{level}", String(level))
				.replace("{x}", String(column))
				.replace("{y}", String(row))
				.replace("{window}", windowId)
				.replace("{lut}", lutId)
	}

	function getImageRect(){
		if(imageRect.width > 0 && imageRect.height > 0){
			return imageRect
		}

		return Qt.rect(0, 0, imageWidth, imageHeight)
	}

	// Pixel of level 0 -> logical coordinates
	function getLogPositionOfPixel(pixelPosition){
		let rect = getImageRect()

		return Qt.point(rect.x + pixelPosition.x * rect.width / imageWidth, rect.y + pixelPosition.y * rect.height / imageHeight)
	}

	// Logical coordinates -> pixel of level 0
	function getPixelOfLogPosition(logPosition){
		let rect = getImageRect()

		return Qt.point((logPosition.x - rect.x) * imageWidth / rect.width, (logPosition.y - rect.y) * imageHeight / rect.height)
	}

	// Screen pixels per pixel of level 0
	function getScreenScale(){
		let matrix = getScreenTransform().matrix
		let transformScale = Math.sqrt(Math.abs(matrix[0][0] * matrix[1][1] - matrix[0][1] * matrix[1][0]))

		return transformScale * getImageRect().width / imageWidth
	}

	// The coarsest level whose pixel is not larger than a screen pixel
	function chooseLevel(screenScale){
		if(screenScale <= 0){
			return getLevelCount() - 1
		}

		let level = Math.floor(Math.log(1 / screenScale) / Math.LN2 + 1e-9)

		return Math.max(0, Math.min(level, getLevelCount() - 1))
	}

	// The visible part of the image in pixels of level 0, null if nothing is visible
	function getVisiblePixelRect(viewWidth, viewHeight){
		let corners = [Qt.point(0, 0), Qt.point(viewWidth, 0), Qt.point(0, viewHeight), Qt.point(viewWidth, viewHeight)]
		let left = imageWidth
		let top = imageHeight
		let right = 0
		let bottom = 0
		for(let i = 0; i < corners.length; i++){
			let pixel = getPixelOfLogPosition(getLogPosition(corners[i]))
			left = Math.min(left, pixel.x)
			top = Math.min(top, pixel.y)
			right = Math.max(right, pixel.x)
			bottom = Math.max(bottom, pixel.y)
		}

		left = Math.max(left, 0)
		top = Math.max(top, 0)
		right = Math.min(right, imageWidth)
		bottom = Math.min(bottom, imageHeight)
		if(right <= left || bottom <= top){
			return null
		}

		return Qt.rect(left, top, right - left, bottom - top)
	}

	// The tile of the level at the column and row: its URL, its size in pixels of the level
	// and the area it covers in pixels of level 0
	function getTile(level, column, row){
		let levelScale = getLevelScale(level)
		let tileWidth = Math.min(tileSize, getLevelWidth(level) - column * tileSize)
		let tileHeight = Math.min(tileSize, getLevelHeight(level) - row * tileSize)

		return {
			"level": level,
			"column": column,
			"row": row,
			"url": getTileUrl(level, column, row),
			"tileWidth": tileWidth,
			"tileHeight": tileHeight,
			"x": column * tileSize * levelScale,
			"y": row * tileSize * levelScale,
			"width": tileWidth * levelScale,
			"height": tileHeight * levelScale
		}
	}

	// The tiles of the level that cover the area (pixels of level 0)
	function getTilesInRect(level, pixelRect){
		let tiles = []
		if(!pixelRect || tileSize <= 0){
			return tiles
		}

		let tileExtent = tileSize * getLevelScale(level)
		let firstColumn = Math.max(0, Math.floor(pixelRect.x / tileExtent))
		let firstRow = Math.max(0, Math.floor(pixelRect.y / tileExtent))
		let lastColumn = Math.min(getColumnCount(level) - 1, Math.ceil((pixelRect.x + pixelRect.width) / tileExtent) - 1)
		let lastRow = Math.min(getRowCount(level) - 1, Math.ceil((pixelRect.y + pixelRect.height) / tileExtent) - 1)

		for(let row = firstRow; row <= lastRow; row++){
			for(let column = firstColumn; column <= lastColumn; column++){
				tiles.push(getTile(level, column, row))
			}
		}

		return tiles
	}

	// The tile of a coarser level that contains the tile
	function getCoverTile(tile, coarserLevel){
		let tileExtent = tileSize * getLevelScale(coarserLevel)

		return getTile(coarserLevel, Math.floor(tile.x / tileExtent), Math.floor(tile.y / tileExtent))
	}

	function draw(ctx, transformMatrixArg){
		if(!viewItem || imageWidth <= 0 || imageHeight <= 0 || (urlTemplate === "" && !tileLoader)){
			return
		}

		let level = chooseLevel(getScreenScale())
		let tiles = getTilesInRect(level, getVisiblePixelRect(viewItem.width, viewItem.height))

		frameTiles = []
		ctx.globalAlpha = 1
		for(let i = 0; i < tiles.length; i++){
			drawTile(ctx, tiles[i])
		}

		releaseTiles()
	}

	function drawTile(ctx, tile){
		if(isTileLoaded(tile.url)){
			drawTilePart(ctx, tile, tile, 0, 0, tile.tileWidth, tile.tileHeight)
			useTile(tile.url)

			return
		}

		requestTile(tile)

		// Until the tile is loaded: the part of the next loaded coarser tile, stretched
		let levelCount_ = getLevelCount()
		for(let level = tile.level + 1; level < levelCount_; level++){
			let coverTile = getCoverTile(tile, level)
			if(isTileLoaded(coverTile.url)){
				let levelScale = getLevelScale(level)
				drawTilePart(ctx, coverTile, tile,
							 (tile.x - coverTile.x) / levelScale,
							 (tile.y - coverTile.y) / levelScale,
							 Math.min(tile.width / levelScale, coverTile.tileWidth),
							 Math.min(tile.height / levelScale, coverTile.tileHeight))
				useTile(coverTile.url)

				return
			}
		}

		// Nothing coarser is loaded yet: the coarsest level is loaded first
		requestTile(getCoverTile(tile, levelCount_ - 1))
	}

	// Draws the part (sourceX, sourceY, sourceWidth, sourceHeight in pixels of the source tile) into the area of the target tile
	function drawTilePart(ctx, sourceTile, targetTile, sourceX, sourceY, sourceWidth, sourceHeight){
		let topLeft = getScreenPosition(getLogPositionOfPixel(Qt.point(targetTile.x, targetTile.y)))
		let bottomRight = getScreenPosition(getLogPositionOfPixel(Qt.point(targetTile.x + targetTile.width, targetTile.y + targetTile.height)))

		ctx.drawImage(getTileImage(sourceTile.url), sourceX, sourceY, sourceWidth, sourceHeight,
					  topLeft.x, topLeft.y, bottomRight.x - topLeft.x, bottomRight.y - topLeft.y)
	}

	// The image source of the tile for the canvas; "" while the tileLoader has not given it
	function getTileImage(url){
		if(!tileLoader){
			return url
		}

		if(!tileImages || tileImages[url] === undefined){
			return ""
		}

		return tileImages[url]
	}

	function isTileLoaded(url){
		let image = getTileImage(url)

		return image !== "" && viewItem.isImageLoaded(image)
	}

	function requestTile(tile){
		let url = tile.url
		addFrameTile(url)
		if(cachedTiles.indexOf(url) >= 0){
			return
		}

		cachedTiles.push(url)
		if(tileLoader){
			tileLoader.requestTile(tiledImageShape, tile)
		}
		else{
			viewItem.loadImage(url)
		}
	}

	// Called by the tileLoader: the tile is loaded into the canvas from the image source
	function setTileImage(url, imageSource){
		if(cachedTiles.indexOf(url) < 0 || !viewItem){
			return // released or cleared in the meantime
		}

		if(!tileImages){
			tileImages = {}
		}

		tileImages[url] = imageSource
		viewItem.loadImage(imageSource)
	}

	// Called by the tileLoader: the tile could not be loaded; it is requested again after clearTiles()
	function setTileError(url){
		console.warn("TiledImageShape2d: tile could not be loaded:", url)
	}

	function unloadTile(url){
		let image = getTileImage(url)
		if(image !== "" && viewItem){
			viewItem.unloadImage(image)
		}

		if(tileLoader){
			if(tileImages){
				delete tileImages[url]
			}

			if(tileLoader.releaseTile){
				tileLoader.releaseTile(tiledImageShape, url)
			}
		}
	}

	function addFrameTile(url){
		if(frameTiles.indexOf(url) < 0){
			frameTiles.push(url)
		}
	}

	// Marks the tile as drawn just now
	function useTile(url){
		addFrameTile(url)
		let index = cachedTiles.indexOf(url)
		if(index >= 0){
			cachedTiles.splice(index, 1)
		}

		cachedTiles.push(url)
	}

	// The tile of the coarsest level; null if that level has more than one tile
	function getOverviewTile(){
		if(imageWidth <= 0 || imageHeight <= 0){
			return null
		}

		let level = getLevelCount() - 1
		if(getColumnCount(level) !== 1 || getRowCount(level) !== 1){
			return null
		}

		return getTile(level, 0, 0)
	}

	// The image source of the whole image at the coarsest level, for the overview (GraphicsViewNavigator);
	// "" until it is loaded: the tile is requested and stays loaded
	function getOverviewImage(){
		let tile = getOverviewTile()
		if(!tile || !viewItem){
			return ""
		}

		isOverviewUsed = true
		if(cachedTiles.indexOf(tile.url) < 0){
			requestTile(tile)

			return ""
		}

		return isTileLoaded(tile.url) ? getTileImage(tile.url) : ""
	}

	// Unloads the least recently drawn tiles above maxCachedTiles; the tiles of the current paint and the overview stay
	function releaseTiles(){
		let overviewTile = isOverviewUsed ? getOverviewTile() : null
		let overviewUrl = overviewTile ? overviewTile.url : ""
		let index = 0
		while(cachedTiles.length > maxCachedTiles && index < cachedTiles.length){
			let url = cachedTiles[index]
			if(frameTiles.indexOf(url) >= 0 || url === overviewUrl){
				index++
				continue
			}

			cachedTiles.splice(index, 1)
			unloadTile(url)
		}
	}

	// All tiles are loaded again, e.g. after the window/LUT has changed
	function clearTiles(){
		let urls = cachedTiles
		cachedTiles = []
		for(let i = 0; i < urls.length; i++){
			unloadTile(urls[i])
		}

		tileImages = null
	}

	onWindowIdChanged: {
		reloadTiles()
	}

	onLutIdChanged: {
		reloadTiles()
	}

	onImageIdChanged: {
		reloadTiles()
	}

	onTileLoaderChanged: {
		reloadTiles()
	}

	function reloadTiles(){
		if(viewItem){
			clearTiles()
			viewItem.requestPaint()
		}
	}

	function isInside(xArg, yArg){
		return false
	}
}
