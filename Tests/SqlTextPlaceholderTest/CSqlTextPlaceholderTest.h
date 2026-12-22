// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of the statements of the database delegates with a text that looks like a place marker of QString::arg ("%1" and so on):
	every value is stored as it was typed. A value that is put into a statement before other ones must not take them in: an
	inserted value with its own quotes would end the literal and make the rest of the text a part of the statement.
*/
class CSqlTextPlaceholderTest: public QObject
{
	Q_OBJECT

private slots:
	void testTicketAction_TextIsStoredAsTyped();
	void testTicketAction_QuotedValueIsNotTakenIntoTheText();
	void testTicket_IdsAreStoredAsGiven();
	void testTenant_NameAndDescription();
	void testTenant_PermissionsTableHasADefaultName();
	void testTenantConnection_Ids();
	void testTenantConnectionCode_Code();
	void testTenantInvitation_IdsAndTimes();
	void testTenantConnectionRequest_Message();
	void testCrossTenantMessage_PayloadAndError();
	void testOrderRequest_Notes();
	void testUserSettings_SettingsText();
	void testConversation_Name();
	void testMessage_ContentAndIds();
	void testMessageStatus_Ids();
	void testParticipant_Ids();
	void testJobTicket_NameAndParams();
};


