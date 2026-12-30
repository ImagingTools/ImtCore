// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Tests of imtdb::CComplexCollectionFilterConverter: the conditions of the text filters, also when several requests build
	them at the same time.
*/
class CComplexCollectionFilterConverterTest: public QObject
{
	Q_OBJECT
private slots:
	void TextConditionTest_data();
	void TextConditionTest();
	void TextConditionInSeveralThreadsTest();
};


