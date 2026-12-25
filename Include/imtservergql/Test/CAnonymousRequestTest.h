// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


#include <QtTest/QtTest>


/**
	Requests of callers who have not logged in: the GraphQL servlet and the authentication guard
	with and without DenyAnonymousRequests.
*/
class CAnonymousRequestTest: public QObject
{
	Q_OBJECT

private slots:
	void GraphQlRequest_data();
	void GraphQlRequest();
	void GuardedRequest_data();
	void GuardedRequest();
	void GuardTakesTheCommandsOfItsServlet();
};


