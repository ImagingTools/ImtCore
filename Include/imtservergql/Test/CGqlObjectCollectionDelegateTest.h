// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtTest/QtTest>


/**
	The selection parameters that the remote collection delegate sends. A request that would select more than asked for is
	not sent.
*/
class CGqlObjectCollectionDelegateTest: public QObject
{
	Q_OBJECT

private slots:
	void ObjectIdFilterIsSentTest();
	void ObjectIdFilterWithoutIdsIsNotSentTest();
	void FailedRepresentationSendsNoRequestTest();
};

