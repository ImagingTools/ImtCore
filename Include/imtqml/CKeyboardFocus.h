// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>


namespace imtqml
{


/**
	Tells whether the user moves the focus with the keyboard, so that the focus has to be shown.

	Tab and Shift+Tab turn it on, a press of a mouse button or a touch turns it off.
	The web runtime of JQML has its own implementation of this QML singleton.
	\ingroup ImtQml
*/
class CKeyboardFocus: public QObject
{
	Q_OBJECT
	Q_PROPERTY(bool isShown READ IsShown NOTIFY isShownChanged)

public:
	static CKeyboardFocus* Instance();

	bool IsShown() const;

	// reimplemented (QObject)
	virtual bool eventFilter(QObject* objectPtr, QEvent* eventPtr) override;

signals:
	void isShownChanged();

private:
	CKeyboardFocus();

	void SetShown(bool isShown);

	bool m_isShown = false;
};


} // namespace imtqml


