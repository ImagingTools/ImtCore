// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Registration of the servers of products at CServerTokenControllerComp: a server registers itself and waits,
	a superuser authorizes it, the server gets its token at its next request; rejection, removal, limits and fail-closed reads.
*/
class CServerTokenControllerTest: public QObject
{
	Q_OBJECT

private slots:
	void testEnrollment_NewServerIsPending();
	void testEnrollment_InvalidInputIsRefused();
	void testEnrollment_OtherSecretIsRefused();
	void testAuthorization_TokenOnNextRequest();
	void testAuthorization_NeedsSuperuserSession();
	void testUpdateScopes_ChangesToken();
	void testReject_RevokesToken();
	void testRemove_RevokesAndForgets();
	void testCatalogRemoval_ServerWaitsAgain();
	void testPendingLimit_StaleServersAreRemoved();
	void testClientProductPerInstance();
	void testReadFailure_RefusesEnrollment();
	void testStoreFailure_RevokesIssuedToken();
	void testTokensDisabled_NoTokenIsIssued();
};


