// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15

/**
 * The SupportAssistant mark: a speech bubble with three dots ("someone is listening").
 * Drawn from plain items, so it stays crisp in any size and colour, on any background.
 */
Item {
	id: root

	property color color: "white"
	property color dotColor: "black"

	width: 24
	height: 24

	Rectangle {
		id: bubble
		width: root.width
		height: Math.round(root.height * 0.78)
		radius: height * 0.42
		color: root.color
	}

	// Tail at the bottom left
	Rectangle {
		x: Math.round(root.width * 0.16)
		y: bubble.height - height * 0.62
		width: Math.round(root.width * 0.3)
		height: width
		rotation: 45
		color: root.color
	}

	Row {
		anchors.centerIn: bubble
		spacing: Math.max(2, Math.round(root.width * 0.1))

		Repeater {
			model: 3

			Rectangle {
				width: Math.max(2, Math.round(root.width * 0.13))
				height: width
				radius: width / 2
				color: root.dotColor
			}
		}
	}
}
