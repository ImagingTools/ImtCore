import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0

TestCase {
	id: testCase

	name: "GraphicsShapeScreenTransform"

	Item {
		id: testViewItem

		property CanvasMatrix viewMatrix: CanvasMatrix{}

		function requestPaint(){
		}
	}

	GraphicsLayer {
		id: testLayer
	}

	PointShape {
		id: testShape

		viewItem: testViewItem
		layer: testLayer
	}

	function init(){
		testViewItem.viewMatrix.matrix = [[1, 0, 0], [0, 1, 0], [0, 0, 1]]
		testLayer.layerMatrix.matrix = [[1, 0, 0], [0, 1, 0], [0, 0, 1]]
		testShape.shapeMatrix.matrix = [[1, 0, 0], [0, 1, 0], [0, 0, 1]]
		testShape.origin = Qt.point(0, 0)
	}

	// ShapeGroup.origin: the local coordinates are moved by the origin, before the layer and the view
	function test_origin(){
		testViewItem.viewMatrix.matrix = [[2, 0, 10], [0, 2, 20], [0, 0, 1]]
		testShape.origin = Qt.point(5, 3)

		let screenPosition = testShape.getScreenPosition(Qt.point(1, 1))
		compare(screenPosition.x, 2 * (1 + 5) + 10)
		compare(screenPosition.y, 2 * (1 + 3) + 20)

		let logPosition = testShape.getLogPosition(screenPosition)
		fuzzyCompare(logPosition.x, 1, 1e-9)
		fuzzyCompare(logPosition.y, 1, 1e-9)

		// A changed origin is not taken from the cache
		testShape.origin = Qt.point(0, 0)
		compare(testShape.getScreenPosition(Qt.point(1, 1)).x, 2 * 1 + 10)
	}

	function test_viewLayerAndShapeMatrix(){
		testViewItem.viewMatrix.matrix = [[2, 0, 10], [0, 2, 20], [0, 0, 1]]
		testLayer.layerMatrix.matrix = [[1, 0, 5], [0, 1, 0], [0, 0, 1]]
		testShape.shapeMatrix.matrix = [[1, 0, 0], [0, 1, 3], [0, 0, 1]]

		let screenPosition = testShape.getScreenPosition(Qt.point(1, 1))
		compare(screenPosition.x, 2 * (1 + 5) + 10)
		compare(screenPosition.y, 2 * (1 + 3) + 20)

		let logPosition = testShape.getLogPosition(screenPosition)
		fuzzyCompare(logPosition.x, 1, 1e-9)
		fuzzyCompare(logPosition.y, 1, 1e-9)
	}

	// The matrices are also changed in place (CanvasMatrix setters): the cached transformation must follow
	function test_matrixChangedInPlace(){
		compare(testShape.getScreenPosition(Qt.point(1, 2)).x, 1)

		testViewItem.viewMatrix.setXTranslation(100)
		compare(testShape.getScreenPosition(Qt.point(1, 2)).x, 101)
		fuzzyCompare(testShape.getLogPosition(Qt.point(101, 2)).x, 1, 1e-9)

		testViewItem.viewMatrix.setXScale(4)
		compare(testShape.getScreenPosition(Qt.point(1, 2)).x, 104)
		fuzzyCompare(testShape.getLogPosition(Qt.point(104, 2)).x, 1, 1e-9)

		testShape.shapeMatrix.setYTranslation(7)
		compare(testShape.getScreenPosition(Qt.point(1, 2)).y, 9)
	}

	function test_cacheIsReused(){
		let first = testShape.getScreenTransform()
		compare(testShape.getScreenTransform(), first)

		testLayer.layerMatrix.setXTranslation(1)
		verify(testShape.getScreenTransform() !== first)
	}
}
