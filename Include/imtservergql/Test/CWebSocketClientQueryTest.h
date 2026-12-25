// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of the result of imtclientgql::CWebSocketClientComp::SendRequest: a failed request is reported as over HTTP.
*/
class CWebSocketClientQueryTest: public QObject
{
	Q_OBJECT
private slots:
	void ResultTest_data();
	void ResultTest();
};


