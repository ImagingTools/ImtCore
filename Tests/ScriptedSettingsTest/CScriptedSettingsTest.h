// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of the adapters of the settings described by a schema (imtsettings) over settings given by the test:
	the enum parameter as a selection (CScriptedSelectionParamComp), the path parameter as a file name
	(CScriptedFileNameParamComp); the paths of SettingsModel.js by the locations
	CSettingsScript gives it.
*/
class CScriptedSettingsTest: public QObject
{
	Q_OBJECT

private slots:
	void testSelection_OptionsOfTheSchema();
	void testSelection_ReadAndWrite();
	void testSelection_RefusedIndex();
	void testSelection_DefaultForUnknownValue();
	void testSelection_FallbackWithoutSettings();
	void testSelection_NoOptionsWithoutSettings();
	void testSelection_ChangeIsNotified();
	void testSelection_OnlyItsChangeIsNotified();
	void testSelection_ReadBeforeItsNotification();
	void testSelection_FirstValueReadLate();
	void testSelection_SerializedAsSelectionParam();
	void testSelection_OptionsForAnOlderVersion();
	void testSelection_CopyFromById();
	void testScript_PathsByTheLocations();
	void testFileName_RelativeToTheDataLocation();
	void testFileName_PathTypeOfTheSchema();
	void testFileName_SetPath();
	void testFileName_WithoutSettings();
	void testFileName_SerializedAbsolute();
	void testFileName_CopyFrom();
	void testFileName_ChangeIsNotified();
	void testScript_Schedule();
	void testScript_RestartOfTheChanges();
	void testScript_FormerDefaultsReplaced();
	void testSchedule_ReadAndDefaults();
	void testSchedule_ChangedTogether();
	void testSchedule_SerializedAsSchedulerParams();
	void testSchedule_CopyFrom();
	void testSchedule_ChangeIsNotified();
	void testSettings_ExternalChangeKeptBySetValue();
	void testSettings_UnreadableFileNotWrittenOver();
	void testSettings_FolderCreatedAtTheStartIsWatched();
	void testArchives_OfTheApplicationsInTheFolder();
	void testArchives_AllWithoutApplications();
	void testArchives_OnlyWithTheFile();
};


