import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0
import imt2dPaintSystemSdl 1.0

// Several GraphicsModels in one view (GraphicsView.addShapeModel, iview::IViewExtender): each model keeps its own
// shapes, a change of one model does not touch the shapes of the others or the shapes added to a layer directly
TestCase {
	id: testCase

	name: "GraphicsViewShapeModels"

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

	// A QML shape added to a layer directly (CircleShape would name the SDL type of imt2dPaintSystemSdl here)
	Component {
		id: pointShapeComp

		PointShape {}
	}

	property var graphicsView: null

	function init(){
		graphicsView = graphicsViewComp.createObject(testCase.parent)
		verify(graphicsView)
		waitForRendering(graphicsView)
	}

	function cleanup(){
		if(graphicsView){
			graphicsView.destroy()
			graphicsView = null
		}
	}

	// A GraphicsModel with circles at the given x
	function createModel(xList, extraJson){
		let model = createTemporaryObject(graphicsModelComp, testCase)
		let shapes = []
		for(let i = 0; i < xList.length; i++){
			shapes.push('{"__typename":"CircleShape","circle":{"center":{"x":' + xList[i] + ',"y":0},"radius":1}}')
		}
		verify(model.createFromJson('{"shapes":[' + shapes.join(",") + ']' + (extraJson ? "," + extraJson : "") + '}'))

		return model
	}

	function createModelFromJson(json){
		let model = createTemporaryObject(graphicsModelComp, testCase)
		verify(model.createFromJson(json))

		return model
	}

	// The x of the circle centers in the layer, sorted
	function getCenterXList(layer){
		let xList = []
		for(let i = 0; i < layer.shapeModel.length; i++){
			if(layer.shapeModel[i].center !== undefined){
				xList.push(layer.shapeModel[i].center.x)
			}
		}

		return xList.sort(function(a, b){ return a - b })
	}

	function test_modelsShareTheLayer(){
		let activeLayer = graphicsView.getActiveLayer()
		graphicsView.sdlGraphicsModel = createModel([1])
		let modelB = createModel([20, 21])

		let manager = graphicsView.addShapeModel(modelB)
		verify(manager)
		compare(getCenterXList(activeLayer), [1, 20, 21])

		// Added again: the same manager, no shapes twice
		compare(graphicsView.addShapeModel(modelB), manager)
		compare(getCenterXList(activeLayer), [1, 20, 21])
		compare(graphicsView.getShapeModelManager(modelB), manager)
	}

	function test_changeOfOneModelKeepsTheOthers(){
		let activeLayer = graphicsView.getActiveLayer()
		let modelA = createModel([1, 2])
		graphicsView.sdlGraphicsModel = modelA
		let modelB = createModel([20, 21])
		graphicsView.addShapeModel(modelB)

		// A shape added to the layer directly
		let ownShape = createTemporaryObject(pointShapeComp, testCase)
		ownShape.center = Qt.point(300, 0)
		activeLayer.addShape(ownShape)
		compare(getCenterXList(activeLayer), [1, 2, 20, 21, 300])

		modelB.m_shapes.removeElement(0)
		tryVerify(function(){ return getCenterXList(activeLayer).length === 4 })
		compare(getCenterXList(activeLayer), [1, 2, 21, 300])

		modelA.m_shapes.removeElement(1)
		tryVerify(function(){ return getCenterXList(activeLayer).length === 3 })
		compare(getCenterXList(activeLayer), [1, 21, 300])

		// Another model of the view
		graphicsView.sdlGraphicsModel = createModel([5])
		compare(getCenterXList(activeLayer), [5, 21, 300])

		graphicsView.sdlGraphicsModel = null
		compare(getCenterXList(activeLayer), [21, 300])
	}

	function test_removeShapeModel(){
		let activeLayer = graphicsView.getActiveLayer()
		graphicsView.sdlGraphicsModel = createModel([1])
		let modelB = createModel([20])
		let modelC = createModel([30])
		graphicsView.addShapeModel(modelB)
		graphicsView.addShapeModel(modelC)
		compare(graphicsView.shapeModelManagers.length, 2)

		verify(graphicsView.removeShapeModel(modelB))
		compare(getCenterXList(activeLayer), [1, 30])
		compare(graphicsView.shapeModelManagers.length, 1)
		compare(graphicsView.getShapeModelManager(modelB), null)
		verify(!graphicsView.removeShapeModel(modelB))

		// The shapes of a removed model are unbound
		modelB.m_shapes.removeElement(0)
		wait(50)
		compare(getCenterXList(activeLayer), [1, 30])
	}

	// A model added as background (iqt2d::TViewExtenderCompBase, SF_BACKGROUND): a shape that is not a background shape
	// goes into the inactive layer
	function test_backgroundModel(){
		let modelB = createModelFromJson('{"shapes":['
					+ '{"__typename":"CircleShape","circle":{"center":{"x":20,"y":0},"radius":1}},'
					+ '{"__typename":"CircleShape","circle":{"center":{"x":30,"y":0},"radius":1},"attributes":{"layer":"active"}},'
					+ '{"__typename":"CircleShape","circle":{"center":{"x":40,"y":0},"radius":1},"attributes":{"layer":"background"}}]}')

		graphicsView.addShapeModel(modelB, true)
		compare(getCenterXList(graphicsView.getInactiveLayer()), [20, 30])
		compare(getCenterXList(graphicsView.getBackgroundLayer()), [40])
		compare(getCenterXList(graphicsView.getActiveLayer()), [])

		verify(graphicsView.removeShapeModel(modelB))
		compare(getCenterXList(graphicsView.getInactiveLayer()), [])
		compare(getCenterXList(graphicsView.getBackgroundLayer()), [])
	}

	function test_calibrationsOfTheModel(){
		graphicsView.sdlGraphicsModel = createModel([1])
		let modelB = createModelFromJson('{"shapes":[{"__typename":"CircleShape","circle":{"center":{"x":20,"y":0},"radius":1},'
									 + '"attributes":{"calibrationId":"b"}}],'
									 + '"calibrations":[{"id":"b","chain":[{"__typename":"AffineCalibration2d","transform":'
									 + '{"m11":2,"m12":0,"m13":0,"m21":0,"m22":2,"m23":0,"m31":0,"m32":0,"m33":1}}]}],"displayCalibrationId":"b"}')

		let manager = graphicsView.addShapeModel(modelB)
		verify(manager.getCalibration("b") !== null)

		let shape = null
		let shapes = graphicsView.getActiveLayer().shapeModel
		for(let i = 0; i < shapes.length; i++){
			if(shapes[i].center.x === 20){
				shape = shapes[i]
			}
		}
		verify(shape)
		compare(shape.calibration, manager.getCalibration("b"))

		// The calibration of the view stays that of sdlGraphicsModel
		compare(graphicsView.displayCalibration, null)
	}

	function test_shapesAreBoundToTheirModel(){
		let modelB = createModel([20])
		graphicsView.addShapeModel(modelB)
		let shape = graphicsView.getActiveLayer().shapeModel[0]

		shape.radius = 4
		shape.updateModel()
		compare(modelB.m_shapes.get(0).item.m_circle.m_radius, 4)

		modelB.m_shapes.get(0).item.m_circle.m_radius = 6
		compare(shape.radius, 6)
	}
}
