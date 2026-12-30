import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0
import imt2dPaintSystemSdl 1.0

// The layers of GraphicsView as in iview::CViewBase/CCalibratedViewBase: their order, the background buffer, the layer of
// a shape (ConnectShape), visibility and the layers that take the mouse (ISelectableLayer)
TestCase {
	id: testCase

	name: "GraphicsViewLayers"

	width: 400
	height: 300
	when: windowShown

	Component {
		id: graphicsViewComp

		GraphicsView {
			width: 400
			height: 300
		}
	}

	Component {
		id: graphicsModelComp

		GraphicsModel {}
	}

	Component {
		id: layerComp

		GraphicsLayer {}
	}

	// Counts the drawn shapes
	Component {
		id: countingShapeComp

		QtObject {
			property bool isSelected: false
			property int drawCount: 0

			function drawComplex(ctx, transformMatrix){
				drawCount++
			}
		}
	}

	SignalSpy {
		id: bufferPaintSpy

		signalName: "paint"
	}

	GraphicsShapeFactoryManager {
		id: factoryManager

		graphicsViewItem: testCase.graphicsView
	}

	property var graphicsView: null

	function init(){
		graphicsView = graphicsViewComp.createObject(testCase.parent)
		verify(graphicsView)
		waitForRendering(graphicsView)
		graphicsView.canvasAlias.scaleCoeff = 1
		graphicsView.deltaX = 0
		graphicsView.deltaY = 0
		graphicsView.canvasAlias.setViewMatrixParams()
	}

	function cleanup(){
		bufferPaintSpy.target = null
		if(graphicsView){
			factoryManager.removeOwnShapes()
			graphicsView.destroy()
			graphicsView = null
		}
	}

	function getLayerIds(){
		let ids = []
		for(let i = 0; i < graphicsView.layerModel.length; i++){
			ids.push(graphicsView.layerModel[i].layerId)
		}

		return ids
	}

	function createModel(shapesJson){
		let model = createTemporaryObject(graphicsModelComp, testCase)
		verify(model.createFromJson('{"shapes":[' + shapesJson + ']}'))

		return model
	}

	function circleJson(x, layer){
		return '{"__typename":"CircleShape","circle":{"center":{"x":' + x + ',"y":100},"radius":20}'
				+ (layer !== undefined ? ',"attributes":{"layer":"' + layer + '"}' : '') + '}'
	}

	function textJson(layer){
		return '{"__typename":"TextLabelShape","rect":{"topLeft":{"x":0,"y":0},"bottomRight":{"x":10,"y":10}},"text":"label"'
				+ (layer !== undefined ? ',"attributes":{"layer":"' + layer + '"}' : '') + '}'
	}

	// CCalibratedViewBase::InsertDefaultLayers: the calibration layer at index 1, the tools layer on top
	function test_defaultLayers(){
		compare(getLayerIds(), ["background", "calibration", "inactive", "active", "tools"])
		compare(graphicsView.lastBackgroundLayerIndex, 1)
		verify(graphicsView.getActiveLayer().isActive)
		verify(!graphicsView.getInactiveLayer().isActive)
		verify(!graphicsView.getBackgroundLayer().isActive)
		verify(!graphicsView.getCalibrationLayer().isActive)
	}

	// The background buffer holds the layers up to lastBackgroundLayerIndex
	function test_backgroundBuffer(){
		verify(graphicsView.isLayerBuffered(graphicsView.getBackgroundLayer()))
		verify(graphicsView.isLayerBuffered(graphicsView.getCalibrationLayer()))
		verify(!graphicsView.isLayerBuffered(graphicsView.getInactiveLayer()))
		verify(!graphicsView.isLayerBuffered(graphicsView.getActiveLayer()))
		verify(!graphicsView.isLayerBuffered(graphicsView.getToolsLayer()))

		// A layer inserted below keeps the buffered layers
		let lowest = layerComp.createObject(graphicsView)
		lowest.layerId = "lowest"
		compare(graphicsView.insertLayer(lowest, 0), 0)
		compare(graphicsView.lastBackgroundLayerIndex, 2)
		verify(graphicsView.isLayerBuffered(graphicsView.getCalibrationLayer()))
		verify(!graphicsView.isLayerBuffered(graphicsView.getInactiveLayer()))

		graphicsView.removeLayer(0)
		compare(graphicsView.lastBackgroundLayerIndex, 1)
		compare(getLayerIds(), ["background", "calibration", "inactive", "active", "tools"])
	}

	// A resize clears the buffer; it is painted again also if the view returns to the size of the last painted buffer
	function test_backgroundBufferAfterResizeToSameSize(){
		graphicsView.resizePauseDuration = 500
		tryCompare(graphicsView, "restrictDrawing", false)

		let paintCount = graphicsView.bufferPaintCount
		graphicsView.requestPaint()
		tryVerify(function(){ return graphicsView.bufferPaintCount > paintCount })
		wait(100) // no paint is pending any more
		paintCount = graphicsView.bufferPaintCount

		graphicsView.width = 300
		verify(graphicsView.restrictDrawing)
		bufferPaintSpy.target = graphicsView.drawBufferCanvas
		bufferPaintSpy.clear()
		graphicsView.drawBufferCanvas.requestPaint()
		tryVerify(function(){ return bufferPaintSpy.count > 0 })
		verify(graphicsView.restrictDrawing)
		compare(graphicsView.bufferPaintCount, paintCount)

		graphicsView.width = 400
		tryCompare(graphicsView, "restrictDrawing", false)
		tryVerify(function(){ return graphicsView.bufferPaintCount > paintCount })
	}

	// InsertLayer with the index -1: on top
	// The buffer is painted after it was requested: a view changed in between and returned to the same state later
	// must not leave the buffer painted with the state in between
	function test_backgroundBufferAfterViewChangedBeforePaint(){
		tryCompare(graphicsView, "restrictDrawing", false)

		let paintCount = graphicsView.bufferPaintCount
		graphicsView.requestPaint()
		tryVerify(function(){ return graphicsView.bufferPaintCount > paintCount })
		wait(100) // no paint is pending any more

		let deltaX = graphicsView.deltaX
		paintCount = graphicsView.bufferPaintCount
		graphicsView.invalidateDrawBuffer()
		graphicsView.updateDrawBuffer()
		graphicsView.deltaX = deltaX + 50
		tryVerify(function(){ return graphicsView.bufferPaintCount > paintCount })

		paintCount = graphicsView.bufferPaintCount
		graphicsView.deltaX = deltaX
		graphicsView.paintImmediately()
		tryVerify(function(){ return graphicsView.bufferPaintCount > paintCount })
	}

	function test_createLayerOnTop(){
		let layer = graphicsView.createLayer("custom")
		verify(layer)
		compare(getLayerIds(), ["background", "calibration", "inactive", "active", "tools", "custom"])
		compare(layer.viewItem, graphicsView)

		graphicsView.createLayer("second", 3)
		compare(getLayerIds(), ["background", "calibration", "inactive", "second", "active", "tools", "custom"])
	}

	// The calibration grid lies directly above the background, below the shapes
	function test_calibrationGridBelowShapes(){
		graphicsView.isRulerVisible = true
		verify(graphicsView.calibrationGridShape)
		compare(graphicsView.getCalibrationLayer().shapeModel.indexOf(graphicsView.calibrationGridShape), 0)
		verify(graphicsView.layerModel.indexOf(graphicsView.getCalibrationLayer()) < graphicsView.layerModel.indexOf(graphicsView.getInactiveLayer()))
		graphicsView.isRulerVisible = false
	}

	// CViewBase::ConnectShape with the defaults of CShapeBase (inactive) and CInteractiveShapeBase (active)
	function test_layerOfAShape(){
		graphicsView.sdlGraphicsModel = createModel([
						circleJson(100),
						textJson(),
						textJson("active"),
						circleJson(200, "inactive"),
						circleJson(300, "background"),
						circleJson(10, "calibration"),
						circleJson(20, "tools"),
						circleJson(30, "unknown")
					].join(","))

		let active = graphicsView.getActiveLayer().shapeModel
		let inactive = graphicsView.getInactiveLayer().shapeModel
		let background = graphicsView.getBackgroundLayer().shapeModel

		// An interactive shape is active, a shape without tickers is inactive, also if it asks for the active layer
		compare(active.length, 1)
		compare(active[0].center.x, 100)
		compare(inactive.length, 3)
		verify(!inactive[0].hasTickers)
		verify(!inactive[1].hasTickers)
		compare(inactive[2].center.x, 200)
		compare(background.length, 1)
		compare(background[0].center.x, 300)

		// The calibration and tools layers and unknown layers take no shapes of a model
		compare(graphicsView.getCalibrationLayer().shapeModel.length, 0)
		for(let i = 0; i < graphicsView.layerModel.length; i++){
			let shapes = graphicsView.layerModel[i].shapeModel
			for(let j = 0; j < shapes.length; j++){
				if(shapes[j].radius !== undefined){
					verify(shapes[j].center.x >= 100, "shape at " + shapes[j].center.x + " in " + graphicsView.layerModel[i].layerId)
				}
			}
		}
		compare(getLayerIds(), ["background", "calibration", "inactive", "active", "tools"])
	}

	// A ShapeGroup gives its layer to the shapes in it; their own layer has priority
	function test_layerOfAGroup(){
		graphicsView.sdlGraphicsModel = createModel('{"__typename":"ShapeGroup","origin":{"x":0,"y":0},"attributes":{"layer":"background"},"shapes":['
													+ circleJson(100) + ',' + circleJson(200, "active") + ']}')

		compare(graphicsView.getBackgroundLayer().shapeModel.length, 1)
		compare(graphicsView.getBackgroundLayer().shapeModel[0].center.x, 100)
		compare(graphicsView.getActiveLayer().shapeModel.length, 1)
		compare(graphicsView.getActiveLayer().shapeModel[0].center.x, 200)
	}

	// Only the selectable layers take the mouse (CInteractiveViewLayer); a shape of the inactive layer is not touched
	function test_inactiveShapeIsNotTouched(){
		graphicsView.sdlGraphicsModel = createModel([circleJson(100), circleJson(300, "inactive")].join(","))

		let touched = graphicsView.findTouchedTickerShape(Qt.point(100, 100))
		verify(touched)
		compare(touched.shape.center.x, 100)

		compare(graphicsView.findTouchedTickerShape(Qt.point(300, 100)), null)
	}

	// IViewLayer::SetVisible: an invisible layer is not drawn and takes no mouse
	function test_invisibleLayer(){
		graphicsView.sdlGraphicsModel = createModel(circleJson(100))
		let activeLayer = graphicsView.getActiveLayer()

		activeLayer.visible = false
		compare(graphicsView.getSelectableLayers().length, 0)
		compare(graphicsView.getInteractiveShapes().length, 0)
		compare(graphicsView.findTouchedTickerShape(Qt.point(100, 100)), null)

		activeLayer.visible = true
		verify(graphicsView.findTouchedTickerShape(Qt.point(100, 100)))

		let layer = layerComp.createObject(graphicsView)
		let shape = countingShapeComp.createObject(layer)
		layer.viewItem = graphicsView
		layer.shapeModel = [shape]
		let ctx = {"globalAlpha": 1, "save": function(){}, "restore": function(){}}
		let matrix = graphicsView.viewMatrix

		layer.draw(ctx, matrix)
		compare(shape.drawCount, 1)

		layer.visible = false
		layer.draw(ctx, matrix)
		compare(shape.drawCount, 1)
	}

	// CViewBase::OnMouseButton asks every selectable layer from the top
	function test_severalSelectableLayers(){
		graphicsView.sdlGraphicsModel = createModel(circleJson(100))
		let topLayer = graphicsView.createLayer("custom")
		topLayer.isActive = true

		let model = createModel(circleJson(100))
		verify(factoryManager.createShape(model.m_shapes.get(0).item, topLayer))
		let topShape = topLayer.shapeModel[0]

		let layers = graphicsView.getSelectableLayers()
		compare(layers.length, 2)
		compare(layers[0], topLayer)
		compare(layers[1], graphicsView.getActiveLayer())

		// The shapes in drawing order; the topmost layer is touched first
		let shapes = graphicsView.getInteractiveShapes()
		compare(shapes.length, 2)
		compare(shapes[1], topShape)
		compare(graphicsView.findTouchedTickerShape(Qt.point(100, 100)).shape, topShape)
	}
}
