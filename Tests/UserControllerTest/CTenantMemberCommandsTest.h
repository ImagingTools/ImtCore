// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Who may change the members of an organization at CTenantMembershipManagerControllerComp: every command needs the
	permission of its own action, the owner and the creator need none, nobody acts from the context of another organization.
*/
class CTenantMemberCommandsTest: public QObject
{
	Q_OBJECT

private slots:
	void testCommands_data();
	void testCommands();
	void testCommands_OfAnotherContextAreDenied();
	void testRemove_OneselfNeedsNoPermission();
	void testRemove_TheOwnerStays();
	void testPermissions_OnlyTheOnesHeldAreGiven();
};


