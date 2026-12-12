import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0
import imt2dPaintSystemSdl 1.0

TestCase {
	id: testCase

	name: "TiledImageShape2d"

	// A view of 512 x 512 pixels whose canvas loads images only when the test says so
	Item {
		id: testViewItem

		width: 512
		height: 512

		property CanvasMatrix viewMatrix: CanvasMatrix{}
		property var loadedUrls: []
		property var requestedUrls: []
		property var unloadedUrls: []

		function loadImage(url){
			requestedUrls.push(url)
		}

		function unloadImage(url){
			unloadedUrls.push(url)
		}

		function isImageLoaded(url){
			return loadedUrls.indexOf(url) >= 0
		}

		function requestPaint(){
		}
	}

	GraphicsLayer {
		id: testLayer
	}

	// Records the drawImage calls
	QtObject {
		id: testContext

		property real globalAlpha: 1
		property var drawnImages: []

		function drawImage(url, sx, sy, sw, sh, x, y, w, h){
			drawnImages.push({"url": url, "sx": sx, "sy": sy, "sw": sw, "sh": sh, "x": x, "y": y, "w": w, "h": h})
		}
	}

	TiledImageShape2d {
		id: testShape

		viewItem: testViewItem
		layer: testLayer
		imageId: "img"
		imageWidth: 1024
		imageHeight: 1024
		tileSize: 256
		urlTemplate: "image://tiles/{imageId}/{level}/{x}/{y}?window={window}"
		windowId: "w1"
	}

	// Records the tiles requested from a tile loader
	QtObject {
		id: testTileLoader

		property var requestedTiles: []
		property var releasedTiles: []

		function requestTile(shape, tile){
			requestedTiles.push(tile.url)
		}

		function releaseTile(shape, tileKey){
			releasedTiles.push(tileKey)
		}
	}

	GraphicsShapeFactoryManager {
		id: factoryManager
	}

	GraphicsModel {
		id: graphicsModel
	}

	function init(){
		testShape.tileLoader = null
		testShape.urlTemplate = "image://tiles/{imageId}/{level}/{x}/{y}?window={window}"
		testTileLoader.requestedTiles = []
		testTileLoader.releasedTiles = []
		testViewItem.viewMatrix.matrix = [[1, 0, 0], [0, 1, 0], [0, 0, 1]]
		testViewItem.loadedUrls = []
		testViewItem.requestedUrls = []
		testViewItem.unloadedUrls = []
		testContext.drawnImages = []
		testShape.cachedTiles = []
		testShape.maxCachedTiles = 256
		testShape.imageWidth = 1024
		testShape.imageHeight = 1024
		testShape.levelCount = 0
		testShape.imageRect = Qt.rect(0, 0, 0, 0)
		testShape.isOverviewUsed = false
		testShape.lutId = ""
	}

	function draw(){
		testContext.drawnImages = []
		testShape.draw(testContext, testShape.identityMatrix)
	}

	// The coarsest level as overview for GraphicsViewNavigator
	function test_overviewImage(){
		let url = "image://tiles/img/2/0/0?window=w1"
		compare(testShape.getOverviewTile().url, url)

		// Requested on the first call, given when loaded
		compare(testShape.getOverviewImage(), "")
		verify(testViewItem.requestedUrls.indexOf(url) >= 0)
		verify(testShape.isOverviewUsed)

		testViewItem.loadedUrls = [url]
		compare(testShape.getOverviewImage(), url)

		// The coarsest level has 2 x 2 tiles: no overview
		testShape.levelCount = 2
		compare(testShape.getOverviewTile(), null)
		compare(testShape.getOverviewImage(), "")
	}

	function test_overviewStaysLoaded(){
		let overviewUrl = "image://tiles/img/2/0/0?window=w1"
		let otherUrl = "image://tiles/img/0/0/0?window=w1"
		testShape.isOverviewUsed = true
		testShape.maxCachedTiles = 1
		testShape.frameTiles = []
		testShape.cachedTiles = [overviewUrl, otherUrl]

		testShape.releaseTiles()
		compare(testShape.cachedTiles, [overviewUrl])
		compare(testViewItem.unloadedUrls, [otherUrl])
	}

	function test_levelCount(){
		compare(testShape.getLevelCount(), 3)

		testShape.imageWidth = 10000
		testShape.imageHeight = 10000
		compare(testShape.getLevelCount(), 7)
		compare(testShape.getLevelWidth(6), 157)
		compare(testShape.getColumnCount(6), 1)
		compare(testShape.getColumnCount(0), 40)

		testShape.levelCount = 4
		compare(testShape.getLevelCount(), 4)
	}

	function test_chooseLevel(){
		testShape.imageWidth = 10000
		testShape.imageHeight = 10000
		compare(testShape.chooseLevel(2), 0)
		compare(testShape.chooseLevel(1), 0)
		compare(testShape.chooseLevel(0.5), 1)
		compare(testShape.chooseLevel(0.3), 1)
		compare(testShape.chooseLevel(0.1), 3)
		compare(testShape.chooseLevel(0.001), 6)
	}

	function test_screenScale(){
		compare(testShape.getScreenScale(), 1)

		testViewItem.viewMatrix.matrix = [[0.25, 0, 0], [0, 0.25, 0], [0, 0, 1]]
		compare(testShape.getScreenScale(), 0.25)

		// The image is stretched to a rectangle of half its pixel size
		testShape.imageRect = Qt.rect(0, 0, 512, 512)
		compare(testShape.getScreenScale(), 0.125)
	}

	function test_tileUrl(){
		compare(testShape.getTileUrl(2, 3, 4), "image://tiles/img/2/3/4?window=w1")
	}

	function test_tilesInRect(){
		compare(testShape.getTilesInRect(0, Qt.rect(0, 0, 300, 300)).length, 4)

		let tiles = testShape.getTilesInRect(0, Qt.rect(256, 0, 10, 10))
		compare(tiles.length, 1)
		compare(tiles[0].column, 1)
		compare(tiles[0].row, 0)

		// The last column of an image that is not a multiple of the tile size
		testShape.imageWidth = 10000
		let lastTile = testShape.getTile(0, 39, 0)
		compare(lastTile.tileWidth, 16)
		compare(lastTile.x, 9984)
		compare(lastTile.width, 16)

		// Level 1: a tile covers 512 pixels of level 0
		tiles = testShape.getTilesInRect(1, Qt.rect(0, 0, 600, 100))
		compare(tiles.length, 2)
		compare(tiles[1].x, 512)
		compare(tiles[1].width, 512)
	}

	function test_coverTile(){
		let tile = testShape.getTile(0, 3, 1)
		let coverTile = testShape.getCoverTile(tile, 2)
		compare(coverTile.level, 2)
		compare(coverTile.column, 0)
		compare(coverTile.row, 0)

		coverTile = testShape.getCoverTile(tile, 1)
		compare(coverTile.column, 1)
		compare(coverTile.row, 0)
	}

	function test_visiblePixelRect(){
		let rect = testShape.getVisiblePixelRect(512, 512)
		compare(rect.x, 0)
		compare(rect.width, 512)

		// Moved by 800 pixels to the left: only 224 pixels of the image are visible
		testViewItem.viewMatrix.matrix = [[1, 0, -800], [0, 1, 0], [0, 0, 1]]
		rect = testShape.getVisiblePixelRect(512, 512)
		compare(rect.x, 800)
		compare(rect.width, 224)

		testViewItem.viewMatrix.matrix = [[1, 0, -2000], [0, 1, 0], [0, 0, 1]]
		compare(testShape.getVisiblePixelRect(512, 512), null)
	}

	function test_drawLoadsVisibleTilesAndCoarsestLevel(){
		draw()

		compare(testContext.drawnImages.length, 0)
		// The 2 x 2 visible tiles of level 0 and the only tile of level 2
		compare(testViewItem.requestedUrls.length, 5)
		verify(testViewItem.requestedUrls.indexOf("image://tiles/img/0/1/1?window=w1") >= 0)
		verify(testViewItem.requestedUrls.indexOf("image://tiles/img/2/0/0?window=w1") >= 0)

		// Requested tiles are not requested again
		draw()
		compare(testViewItem.requestedUrls.length, 5)
	}

	function test_drawCoarserLevelUntilLoaded(){
		testViewItem.loadedUrls = ["image://tiles/img/2/0/0?window=w1"]
		draw()

		compare(testContext.drawnImages.length, 4)
		let image = testContext.drawnImages[1]
		compare(image.url, "image://tiles/img/2/0/0?window=w1")
		// Tile (1, 0) of level 0 is the part from (64, 0) of size 64 x 64 of the tile of level 2
		compare(image.sx, 64)
		compare(image.sy, 0)
		compare(image.sw, 64)
		compare(image.sh, 64)
		compare(image.x, 256)
		compare(image.w, 256)
	}

	function test_drawLoadedTiles(){
		testViewItem.loadedUrls = [
			"image://tiles/img/0/0/0?window=w1", "image://tiles/img/0/1/0?window=w1",
			"image://tiles/img/0/0/1?window=w1", "image://tiles/img/0/1/1?window=w1"]
		draw()

		compare(testContext.drawnImages.length, 4)
		let image = testContext.drawnImages[3]
		compare(image.url, "image://tiles/img/0/1/1?window=w1")
		compare(image.sw, 256)
		compare(image.x, 256)
		compare(image.y, 256)
		compare(image.w, 256)
	}

	function test_cacheLimit(){
		testShape.maxCachedTiles = 4
		testViewItem.loadedUrls = ["image://tiles/img/2/0/0?window=w1"]
		draw()
		compare(testViewItem.unloadedUrls.length, 0)

		// Moved to the right half: the tiles of the left half are unloaded,
		// the visible tiles and the coarse tile drawn instead stay
		testViewItem.viewMatrix.matrix = [[1, 0, -512], [0, 1, 0], [0, 0, 1]]
		draw()
		compare(testViewItem.unloadedUrls.length, 4)
		verify(testViewItem.unloadedUrls.indexOf("image://tiles/img/0/0/0?window=w1") >= 0)
		verify(testShape.cachedTiles.indexOf("image://tiles/img/2/0/0?window=w1") >= 0)
		verify(testShape.cachedTiles.indexOf("image://tiles/img/0/3/1?window=w1") >= 0)
	}

	function test_factory(){
		verify(graphicsModel.createFromJson('{"shapes":[{"__typename":"TiledImageShape",'
					+ '"rect":{"topLeft":{"x":10,"y":20},"bottomRight":{"x":110,"y":220}},'
					+ '"source":{"imageId":"id1","imageSize":{"x":10000,"y":8000},"tileSize":512,"levelCount":5,'
					+ '"urlTemplate":"tiles/{imageId}/{level}/{x}/{y}?lut={lut}","window":"0,4095","lut":"heat"}}]}'))

		verify(factoryManager.createShape(graphicsModel.m_shapes.get(0).item, testLayer))
		let shape = testLayer.shapeModel[testLayer.shapeModel.length - 1]
		compare(shape.imageId, "id1")
		compare(shape.imageWidth, 10000)
		compare(shape.imageHeight, 8000)
		compare(shape.tileSize, 512)
		compare(shape.levelCount, 5)
		compare(shape.windowId, "0,4095")
		compare(shape.lutId, "heat")
		compare(shape.imageRect.x, 10)
		compare(shape.imageRect.height, 200)
		compare(shape.getTileUrl(1, 2, 3), "tiles/id1/1/2/3?lut=heat")

		factoryManager.releaseShapes(testLayer)
	}

	function test_tileKeyWithoutUrlTemplate(){
		testShape.urlTemplate = ""
		compare(testShape.getTileUrl(1, 2, 3), "img/1/2/3?window=w1")

		testShape.lutId = "heat"
		compare(testShape.getTileUrl(1, 2, 3), "img/1/2/3?window=w1&lut=heat")
	}

	function test_lookupTable(){
		testShape.urlTemplate = "image://tiles/{imageId}/{level}/{x}/{y}?window={window}&lut={lut}"
		compare(testShape.getTileUrl(2, 3, 4), "image://tiles/img/2/3/4?window=w1&lut=")

		// A changed lookup table loads the tiles again
		draw()
		verify(testShape.cachedTiles.length > 0)
		let unloadedCount = testViewItem.unloadedUrls.length

		testShape.lutId = "heat"
		compare(testShape.cachedTiles.length, 0)
		verify(testViewItem.unloadedUrls.length > unloadedCount)
		compare(testShape.getTileUrl(2, 3, 4), "image://tiles/img/2/3/4?window=w1&lut=heat")

		draw()
		verify(testViewItem.requestedUrls.indexOf("image://tiles/img/0/0/0?window=w1&lut=heat") >= 0)
	}

	function test_tileLoaderRequestsTiles(){
		testShape.urlTemplate = ""
		testShape.tileLoader = testTileLoader
		draw()

		compare(testViewItem.requestedUrls.length, 0)
		compare(testTileLoader.requestedTiles.length, 5)
		verify(testTileLoader.requestedTiles.indexOf("img/0/1/1?window=w1") >= 0)
		verify(testTileLoader.requestedTiles.indexOf("img/2/0/0?window=w1") >= 0)

		draw()
		compare(testTileLoader.requestedTiles.length, 5)
	}

	function test_tileLoaderImages(){
		testShape.urlTemplate = ""
		testShape.tileLoader = testTileLoader
		draw()

		// The image of the coarse tile arrives: it is loaded into the canvas and drawn
		let imageSource = "data:image/png;base64,AAAA"
		testShape.setTileImage("img/2/0/0?window=w1", imageSource)
		compare(testViewItem.requestedUrls, [imageSource])
		compare(testShape.getTileImage("img/2/0/0?window=w1"), imageSource)

		testViewItem.loadedUrls = [imageSource]
		draw()
		compare(testContext.drawnImages.length, 4)
		compare(testContext.drawnImages[0].url, imageSource)

		// An image of a tile that is not requested is ignored
		testShape.setTileImage("img/1/0/0?window=w1", "data:image/png;base64,BBBB")
		compare(testViewItem.requestedUrls.length, 1)

		// Cleared: the images are unloaded and the loader is told
		testShape.clearTiles()
		compare(testViewItem.unloadedUrls, [imageSource])
		compare(testTileLoader.releasedTiles.length, 5)
		compare(testShape.getTileImage("img/2/0/0?window=w1"), "")
	}

	function test_factoryTileLoader(){
		factoryManager.tileLoader = testTileLoader
		verify(graphicsModel.createFromJson('{"shapes":[{"__typename":"TiledImageShape",'
					+ '"rect":{"topLeft":{"x":0,"y":0},"bottomRight":{"x":100,"y":100}},'
					+ '"source":{"imageId":"id2","imageSize":{"x":1000,"y":1000},"tileSize":256,"levelCount":3,'
					+ '"urlTemplate":""}}]}'))

		verify(factoryManager.createShape(graphicsModel.m_shapes.get(0).item, testLayer))
		let shape = testLayer.shapeModel[testLayer.shapeModel.length - 1]
		compare(shape.tileLoader, testTileLoader)
		compare(shape.getTileUrl(0, 1, 2), "id2/0/1/2?window=")

		factoryManager.releaseShapes(testLayer)
		factoryManager.tileLoader = null
	}
}
