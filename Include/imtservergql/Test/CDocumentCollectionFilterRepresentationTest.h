// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of imtcol::CDocumentCollectionFilterRepresentationController: the filter has the states of the request and no other ones.
*/
class CDocumentCollectionFilterRepresentationTest: public QObject
{
	Q_OBJECT

private slots:
	void StatesOfRequestAreTakenTest_data();
	void StatesOfRequestAreTakenTest();
};


