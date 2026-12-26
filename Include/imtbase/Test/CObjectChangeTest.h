// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


class CObjectChangeTest: public QObject
{
	Q_OBJECT

private slots:
	void SerializeInAllArchivesTest();
	void MissingPartsStayMissingTest();
	void NestedDifferenceTest();
	void UnknownTypesAreKeptTest();
	void UnreadableObjectIsKeptTest();
	void ValueWithoutFactoryIdIsNotStoredTest();
	void FailedReadKeepsDataTest();
	void CopyIsIndependentTest();
	void CopyFromOtherImplementationTest();
	void CompositeDifferenceTest();
	void ResetDataNotifiesTest();
	void LinkIsStoredAsLinkTest();
	void LinkLoadsRevisionTest();
};


