// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CSslProtocolPolicyTest.h"


// Qt includes
#include <QtNetwork/QSslConfiguration>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtcom/CSslConfigurationManagerComp.h>
#include <imtcom/CSslProtocolOptionList.h>


namespace
{


typedef icomp::TSimComponentWrap<imtcom::CSslConfigurationManagerComp> Manager;
typedef imtcom::ISslConfigurationManager SslManager;


/**
	Make the SSL configuration of a server whose settings select the given protocol option, as the settings page does.
*/
QSslConfiguration CreateConfiguration(SslManager::SslProtocol protocol)
{
	imtcom::CSslProtocolOptionList protocolSelection;
	const int index = protocolSelection.GetOptionIndexById(QByteArray(SslManager::ToString(protocol)));
	if (index < 0){
		qWarning() << "The protocol option is not in the list";
	}
	protocolSelection.SetSelectedOptionIndex(index);

	iprm::CParamsSet params;
	params.SetEditableParameter(SslManager::ParamKeys::s_protocolParamKey, &protocolSelection);

	Manager manager;
	manager.InitComponent();
	QSslConfiguration configuration;
	manager.CreateSslConfiguration(params, configuration);

	return configuration;
}


} // namespace


QT_WARNING_PUSH
QT_WARNING_DISABLE_DEPRECATED


void CSslProtocolPolicyTest::InsecureProtocolsTest()
{
	QVERIFY(Manager::IsInsecureProtocol(QSsl::TlsV1_0));
	QVERIFY(Manager::IsInsecureProtocol(QSsl::TlsV1_0OrLater));
	QVERIFY(Manager::IsInsecureProtocol(QSsl::TlsV1_1));
	QVERIFY(Manager::IsInsecureProtocol(QSsl::TlsV1_1OrLater));
	QVERIFY(Manager::IsInsecureProtocol(QSsl::DtlsV1_0));
	QVERIFY(Manager::IsInsecureProtocol(QSsl::DtlsV1_0OrLater));
	QVERIFY(Manager::IsInsecureProtocol(QSsl::AnyProtocol));
	QVERIFY(Manager::IsInsecureProtocol(QSsl::UnknownProtocol));
	QVERIFY(Manager::IsInsecureProtocol(QSsl::SecureProtocols));
}


void CSslProtocolPolicyTest::HigherProtocolsTest()
{
	QVERIFY(!Manager::IsInsecureProtocol(QSsl::TlsV1_2));
	QVERIFY(!Manager::IsInsecureProtocol(QSsl::TlsV1_2OrLater));
	QVERIFY(!Manager::IsInsecureProtocol(QSsl::TlsV1_3));
	QVERIFY(!Manager::IsInsecureProtocol(QSsl::TlsV1_3OrLater));
	QVERIFY(!Manager::IsInsecureProtocol(QSsl::DtlsV1_2));
	QVERIFY(!Manager::IsInsecureProtocol(QSsl::DtlsV1_2OrLater));
}


void CSslProtocolPolicyTest::RaiseInsecureProtocolTest()
{
	QCOMPARE(Manager::GetSecureProtocol(QSsl::TlsV1_0), QSsl::TlsV1_2OrLater);
	QCOMPARE(Manager::GetSecureProtocol(QSsl::TlsV1_1OrLater), QSsl::TlsV1_2OrLater);
	QCOMPARE(Manager::GetSecureProtocol(QSsl::AnyProtocol), QSsl::TlsV1_2OrLater);
	QCOMPARE(Manager::GetSecureProtocol(QSsl::UnknownProtocol), QSsl::TlsV1_2OrLater);
	QCOMPARE(Manager::GetSecureProtocol(QSsl::SecureProtocols), QSsl::TlsV1_2OrLater);
	QCOMPARE(Manager::GetSecureProtocol(QSsl::DtlsV1_0), QSsl::DtlsV1_2OrLater);
	QCOMPARE(Manager::GetSecureProtocol(QSsl::DtlsV1_0OrLater), QSsl::DtlsV1_2OrLater);
}


void CSslProtocolPolicyTest::KeepSecureProtocolTest()
{
	QCOMPARE(Manager::GetSecureProtocol(QSsl::TlsV1_2), QSsl::TlsV1_2);
	QCOMPARE(Manager::GetSecureProtocol(QSsl::TlsV1_3OrLater), QSsl::TlsV1_3OrLater);
}


QT_WARNING_POP


void CSslProtocolPolicyTest::ConfigurationRaisesTls10Test()
{
	const QSslConfiguration configuration = CreateConfiguration(SslManager::SP_TLS_V1_0);
	QCOMPARE(configuration.protocol(), QSsl::TlsV1_2OrLater);
}


void CSslProtocolPolicyTest::ConfigurationRaisesAnyProtocolTest()
{
	const QSslConfiguration configuration = CreateConfiguration(SslManager::SP_ANY_PROTOCOL);
	QCOMPARE(configuration.protocol(), QSsl::TlsV1_2OrLater);
}


void CSslProtocolPolicyTest::ConfigurationRaisesSecureProtocolsTest()
{
	const QSslConfiguration configuration = CreateConfiguration(SslManager::SP_SECURE_PROTOCOLS);
	QCOMPARE(configuration.protocol(), QSsl::TlsV1_2OrLater);
}


void CSslProtocolPolicyTest::ConfigurationKeepsTls12OrLaterTest()
{
	const QSslConfiguration configuration = CreateConfiguration(SslManager::SP_TLS_V1_2_OR_LATER);
	QCOMPARE(configuration.protocol(), QSsl::TlsV1_2OrLater);
}


void CSslProtocolPolicyTest::ConfigurationKeepsTls13Test()
{
	const QSslConfiguration configuration = CreateConfiguration(SslManager::SP_TLS_V1_3_OR_LATER);
	QCOMPARE(configuration.protocol(), QSsl::TlsV1_3OrLater);
}


void CSslProtocolPolicyTest::DefaultSelectionIsSecureTest()
{
	// A new settings file selects TLS 1.2 or later
	imtcom::CSslProtocolOptionList protocolSelection;
	const QByteArray selectedId = protocolSelection.GetOptionId(protocolSelection.GetSelectedOptionIndex());
	QCOMPARE(selectedId, QByteArray(SslManager::ToString(SslManager::SP_TLS_V1_2_OR_LATER)));
}


I_ADD_TEST(CSslProtocolPolicyTest);
