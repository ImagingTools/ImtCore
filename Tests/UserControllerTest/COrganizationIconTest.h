// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	OrganizationIcon: the picked image becomes a small round PNG, and nothing else than a PNG or JPEG image is read.
*/
class COrganizationIconTest: public QObject
{
	Q_OBJECT

private slots:
	void testCreate_CutsACircleOutOfTheMiddle_data();
	void testCreate_CutsACircleOutOfTheMiddle();
	void testCreate_KeepsTheTransparencyOfTheImage();
	void testCreate_AnIconStaysAsItIs();
	void testCreate_RefusesOtherData_data();
	void testCreate_RefusesOtherData();
};
