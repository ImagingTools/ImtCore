// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CProtocolPatternTest.h"


// ACF includes
#include <icomp/TSimComponentWrap.h>

// ImtCore includes
#include <imthttp/CConnectionTimeoutBehavior.h>
#include <imthttp/CHttpProtocolEngineComp.h>
#include <imthttp/CTcpProtocolEngineComp.h>
#include <imthttp/CWebSocketProtocolEngineComp.h>


namespace
{


/**
	The connections know the cycle of a request and a response by the type of the protocol, the workers by the pattern of the
	engine: both have to agree.
*/
bool IsRequestResponseCycle(const imthttp::IProtocolEngine& engine)
{
	return imthttp::CConnectionTimeoutBehavior::CreateForProtocol(engine.GetProtocolTypeId()).IsRequestResponseCycle();
}


} // namespace


// private slots

void CProtocolPatternTest::HttpPatternTest()
{
	icomp::TSimComponentWrap<imthttp::CHttpProtocolEngineComp> engine;
	engine.InitComponent();

	QCOMPARE(engine.GetProtocolPattern(), imthttp::IProtocolEngine::PP_REQUEST_RESPONSE);
	QVERIFY(IsRequestResponseCycle(engine));
}


void CProtocolPatternTest::TcpPatternTest()
{
	icomp::TSimComponentWrap<imthttp::CTcpProtocolEngineComp> engine;
	engine.InitComponent();

	QCOMPARE(engine.GetProtocolPattern(), imthttp::IProtocolEngine::PP_STREAMING);
	QVERIFY(!IsRequestResponseCycle(engine));
}


void CProtocolPatternTest::WebSocketPatternTest()
{
	icomp::TSimComponentWrap<imthttp::CWebSocketProtocolEngineComp> engine;
	engine.InitComponent();

	QCOMPARE(engine.GetProtocolPattern(), imthttp::IProtocolEngine::PP_STREAMING);
	QVERIFY(!IsRequestResponseCycle(engine));
}


I_ADD_TEST(CProtocolPatternTest);
