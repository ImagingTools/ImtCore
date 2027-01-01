// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


#include <QtTest/QtTest>


/**
	A server learns that the server behind it has not authorized it, and tells its clients.
*/
class CServerAuthorizationTest: public QObject
{
	Q_OBJECT

private slots:
	void ClientsAreToldTheAuthorization();
	void ServerWithoutTokensNeedsNoAuthorization();
	void RefusalIsCheckedAtOnce();
	void ServerThatDoesNotAnswerChangesNothing();
	void AdministratorSeesTheNameOfTheProduct();
};
