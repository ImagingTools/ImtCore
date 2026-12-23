// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of the storing of the user settings by imtservergql::CUserSettingsControllerComp:
	settings that the collection refused or that could not be created are not reported as saved.
*/
class CUserSettingsControllerTest: public QObject
{
	Q_OBJECT

private slots:
	void SettingsAreStoredTest_data();
	void SettingsAreStoredTest();
	void RefusedSettingsAreReportedTest_data();
	void RefusedSettingsAreReportedTest();
	void SettingsThatCannotBeCreatedAreReportedTest();
};


