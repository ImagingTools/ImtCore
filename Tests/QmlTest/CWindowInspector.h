// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtQuick/QQuickItem>


namespace imtqmltest
{


/**
	What QML cannot read of the window of a test (QML singleton \c WindowInspector of the module \c imtqmltest).
*/
class CWindowInspector: public QObject
{
	Q_OBJECT

public:
	/**
		Get the cursor (Qt::CursorShape) the window of the item shows since the last move of the mouse, -1 without a window.
	*/
	Q_INVOKABLE int cursorShape(QQuickItem* itemPtr) const;
};


} // namespace imtqmltest


