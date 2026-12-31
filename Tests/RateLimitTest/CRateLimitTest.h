// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of the request limit per client: windows of the buckets, the bound of tracked clients, the client key behind
	proxies and the detection of sensitive requests.
*/
class CRateLimitTest: public QObject
{
	Q_OBJECT

private slots:
	void testLimiter_WindowAndBuckets();
	void testLimiter_ClientsAreSeparate();
	void testLimiter_BoundedClientTable();
	void testLimiter_FullTableDropsWhenWindowsEnd();
	void testLimiter_Disabled();
	void testClientKey_ProxiesAndIpv4Mapping();
	void testClientKey_ProxyChainAndIpv6Networks();
	void testParseAddresses_SeparatorsAndInvalidEntries();
	void testSensitive_WholeWordsOnly();
	void testSensitive_EscapedJson();
	void testSensitive_HeadersAreNoOperation();
	void testTooManyRequestsBody();
	void testTooManyRequestsPage();
};


