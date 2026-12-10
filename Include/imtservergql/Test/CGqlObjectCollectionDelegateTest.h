// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtTest/QtTest>


/**
	The selection parameters that the remote collection delegate sends. A server older than the ObjectIdFilter applies
	only the DocumentIdFilter, so the IDs have to reach it there, and a request that would select more than asked for is
	not sent.
*/
class CGqlObjectCollectionDelegateTest: public QObject
{
	Q_OBJECT

private slots:
	void ObjectIdFilterIsSentAsDocumentIdFilterTest();
	void ObjectIdFilterWithoutIdsIsNotSentTest();
	void GivenDocumentIdFilterIsJoinedTest_data();
	void GivenDocumentIdFilterIsJoinedTest();
	void FailedRepresentationSendsNoRequestTest();
};

