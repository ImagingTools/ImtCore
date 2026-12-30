// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CApplicationInfoDelegatorTest.h"


// ACF includes
#include <ibase/IApplicationInfo.h>
#include <icomp/TSimComponentWrap.h>
#include <iser/IVersionInfo.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CApplicationInfoDelegatorComp.h>


// private slots

void CApplicationInfoDelegatorTest::NoVersionIsKnownWithoutApplicationInfoTest()
{
	icomp::TSimSharedComponentPtr<imtbase::CApplicationInfoDelegatorComp> delegator;
	delegator->InitComponent();

	const ibase::IApplicationInfo& applicationInfo = delegator.GetImpl();
	QCOMPARE(applicationInfo.GetMainVersionId(), -1);

	const iser::IVersionInfo& versionInfo = applicationInfo.GetVersionInfo();
	QVERIFY(versionInfo.GetVersionIds().isEmpty());

	quint32 version = 0;
	QVERIFY(!versionInfo.GetVersionNumber(iser::IVersionInfo::AcfVersionId, version));
	QCOMPARE(version, quint32(iser::IVersionInfo::UnknownVersion));
}


I_ADD_TEST(CApplicationInfoDelegatorTest);


