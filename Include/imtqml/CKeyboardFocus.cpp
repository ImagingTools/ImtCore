// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtqml/CKeyboardFocus.h>


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtGui/QKeyEvent>


namespace imtqml
{


// public methods

CKeyboardFocus* CKeyboardFocus::Instance()
{
	static CKeyboardFocus instance;

	return &instance;
}


bool CKeyboardFocus::IsShown() const
{
	return m_isShown;
}


// reimplemented (QObject)

bool CKeyboardFocus::eventFilter(QObject* /*objectPtr*/, QEvent* eventPtr)
{
	switch (eventPtr->type()){
	case QEvent::KeyPress:{
		const int key = static_cast<QKeyEvent*>(eventPtr)->key();
		if (key == Qt::Key_Tab || key == Qt::Key_Backtab){
			SetShown(true);
		}
		break;
	}
	case QEvent::MouseButtonPress:
	case QEvent::TouchBegin:
		SetShown(false);
		break;
	default:
		break;
	}

	return false;
}


// private methods

CKeyboardFocus::CKeyboardFocus()
{
	if (QCoreApplication::instance() != nullptr){
		QCoreApplication::instance()->installEventFilter(this);
	}
}


void CKeyboardFocus::SetShown(bool isShown)
{
	if (m_isShown != isShown){
		m_isShown = isShown;

		Q_EMIT isShownChanged();
	}
}


} // namespace imtqml


