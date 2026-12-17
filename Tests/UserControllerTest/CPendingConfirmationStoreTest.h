// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	The store of the data that waits for a confirmation code: lookup, one entry per group, expiry, removal
	of an entry that still holds the expected value, and use from several threads.
*/
class CPendingConfirmationStoreTest: public QObject
{
	Q_OBJECT

private slots:
	void testPut_FindsTheValue();
	void testPut_ReplacesTheEntryOfTheKey();
	void testPut_ReplacesTheEntryOfTheGroup();
	void testPut_EntriesWithoutAGroupAreIndependent();
	void testExpiry_ExpiredEntryIsNotFound();
	void testExpiry_ExpiredEntriesAreDroppedByThePut();
	void testRemove_RemovesTheEntry();
	void testRemove_ExpectedValueGuardsTheEntry();
	void testRemoveGroup_RemovesTheEntryOfTheGroup();
	void testSeveralThreads_ShareTheEntries();
};

