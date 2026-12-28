// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Tests of the publication of a product to the authorization server: the role templates that go with its permission tree
	and the root organization that comes back.
*/
class CPermissionPublicationTest: public QObject
{
	Q_OBJECT

private slots:
	void testPublish_FillsTheEmptyRootOrganization();
	void testPublish_KeepsTheChosenRootOrganization();
	void testPublish_InvalidTemplatesAreLeftOut();
};

