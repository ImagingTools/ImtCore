// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>


/**
	Test of the language of a native client: the texts of the open QML views follow the language chosen in the client.
*/
class CClientLanguageTest: public QObject
{
	Q_OBJECT

private slots:
	void testTextsFollowTheChosenLanguage();
};

