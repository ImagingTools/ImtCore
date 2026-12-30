// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	The connections of the users to the organizations at CUserConnectionControllerComp: a user asks by a code or from the
	directory and answers the invitations; an organization answers the requests and invites by a login or an e-mail
	without telling whether a user has it; the connection to the creator stays; who may do what.
*/
class CUserConnectionControllerTest: public QObject
{
	Q_OBJECT

private slots:
	void testRequestConnection_ByTheCodeOrFromTheDirectory();
	void testRequestConnection_Refusals();
	void testOrganization_AnswersTheRequests();
	void testOrganization_InvitesWithoutTellingWhoHasTheIdentifier();
	void testUser_AnswersTheInvitationsAndRemovesItsConnections();
	void testLists_PortionsAndAccess();
	void testLists_TheRequestsToAnswer();
};


