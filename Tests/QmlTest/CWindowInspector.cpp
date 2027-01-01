// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CWindowInspector.h"


// Qt includes
#include <QtGui/QCursor>
#include <QtQuick/QQuickWindow>


namespace imtqmltest
{


// public methods

int CWindowInspector::cursorShape(QQuickItem* itemPtr) const
{
	if ((itemPtr == nullptr) || (itemPtr->window() == nullptr)){
		return -1;
	}

	return int(itemPtr->window()->cursor().shape());
}


} // namespace imtqmltest


