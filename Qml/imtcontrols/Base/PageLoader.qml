// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/*!
	\qmltype PageLoader
	\inqmlmodule imtcontrols
	\brief One of several pages lying in the same place, of which one is on display. The page put on display takes the
	keyboard focus from the page behind it, and Tab goes on with the elements of this page.
*/
Loader {
	id: pageLoader;

	property bool current: false;

	visible: pageLoader.current;

	onCurrentChanged: {
		if (pageLoader.current){
			ModalDialogManager.focusPage(pageLoader);
		}
	}

	Keys.onTabPressed: {
		pageLoader.nextItemInFocusChain(true).forceActiveFocus();
	}

	Keys.onBacktabPressed: {
		pageLoader.nextItemInFocusChain(false).forceActiveFocus();
	}
}
