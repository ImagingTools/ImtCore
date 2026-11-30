// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	The document shares in a real SQLite database: the table of an earlier version brought to the current one,
	and the selection of the documents other organizations shared under their contracts.
*/
class CDocumentShareSqlTest: public QObject
{
	Q_OBJECT

private slots:
	void init();
	void cleanup();

	// Table of the shares
	void testUpgrade_KeepsTheSharesAndTheirGroups();
	void testUpgrade_AllowsAShareUnderEachContract();
	void testUpgrade_LeavesTheCurrentTableAsItIs();

	// Selection of the received documents
	void testIncomingFilter_SelectsTheSharesOfTheContractsInForce();
	void testIncomingFilter_FollowsTheDistribution();
	void testIncomingFilter_SkipsDeclinedExpiredAndLowLevels();
};
