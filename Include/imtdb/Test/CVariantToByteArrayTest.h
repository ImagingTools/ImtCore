// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of imtdb::VariantToByteArray: the ID of a column as the drivers give it.
*/
class CVariantToByteArrayTest: public QObject
{
	Q_OBJECT
private slots:
	// A NULL of a uuid column is no ID: the driver gives it as a null QUuid
	void NullUuidIsEmptyTest();
	void NullTextIsEmptyTest();
	void UuidHasNoBracesTest();
	void TextIsKeptTest();
};


