// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	The models read what the older versions of ImtCore stored: a field is written and expected only since the version it
	was added in.
*/
class CStoredVersionsTest: public QObject
{
	Q_OBJECT

private slots:
	void testFieldIsStoredSinceItsVersion_data();
	void testFieldIsStoredSinceItsVersion();
	void testArchiveWithoutVersionsHasEveryField();
	void testOldTicketGetsItsWorkflowState();
	void testOldConnectionKeepsItsPorts();
};
