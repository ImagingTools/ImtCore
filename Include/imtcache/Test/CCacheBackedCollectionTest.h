// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Tests of CCacheBackedCollectionComp: what is not a list or a read of an element goes to the source collection.
*/
class CCacheBackedCollectionTest: public QObject
{
	Q_OBJECT

private slots:
	void CollectionStructureIsTakenFromSourceTest();
	void ResetObjectIdsIsForwardedToSourceTest();
};

