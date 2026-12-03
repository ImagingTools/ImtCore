// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Tests of the MCP endpoint without HTTP: the actions as tools (CAssistantToolService), the two steps of a change,
	and the JSON-RPC messages of the protocol (CMcpProtocol).
*/
class CAssistantMcpTest: public QObject
{
	Q_OBJECT

private slots:
	void testTools_OnePerActionAndApplyDiscard();
	void testCall_ReadActionExecutes();
	void testCall_RefusesUnknownInvalidAndDenied();
	void testChange_OnlyPrepared();
	void testChange_AppliedOnceByThePreparingUser();
	void testChange_StaleAfterDataChanged();
	void testChange_Discarded();
	void testAudit_NoValues();
	void testProtocol_Initialize();
	void testProtocol_ListAndCallTools();
	void testProtocol_InvalidMessages();
	void testServlet_AccessToken();
	void testProtocol_ResourceMetadata();
};


