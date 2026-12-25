// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtCore/QTemporaryDir>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Test of imtrest::CBinaryDataProviderComp: the files of its home directory are given, and no request leaves it,
	neither by the path it names nor by the search of a missing file in the upper directories.
*/
class CBinaryDataProviderTest: public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void FileInsideHomeIsGivenTest_data();
	void FileInsideHomeIsGivenTest();
	void FileOutsideHomeIsRefusedTest_data();
	void FileOutsideHomeIsRefusedTest();
	void PartOfFileIsGivenTest();
	void UnusualRangeIsHandledTest();
	void ProviderWithoutHomeGivesNothingTest();
	void ResourcesAreGivenTest();

private:
	QTemporaryDir m_dir;
};


