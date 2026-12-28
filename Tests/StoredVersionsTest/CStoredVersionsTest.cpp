// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CStoredVersionsTest.h"


// STL includes
#include <functional>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <iser/CJsonMemReadArchive.h>
#include <iser/CJsonMemWriteArchive.h>
#include <istd/IChangeable.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CPersonalAccessToken.h>
#include <imtauth/CSessionInfo.h>
#include <imtauth/CUserGroupInfo.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/CUserRecentAction.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtcom/CServerConnectionInterfaceParam.h>
#include <imtcore/Version.h>
#include <imtdesk/CSupportTicketComp.h>
#include <imthype/CStandardJobOutput.h>
#include <imtlic/CProductInfo.h>
#include <imtlic/CProductInstanceInfo.h>


namespace
{


/**
	The version of the ImtCore that writes an archive.
*/
class CImtCoreVersion: virtual public iser::IVersionInfo
{
public:
	explicit CImtCoreVersion(quint32 version): m_version(version) {}

	// reimplemented (iser::IVersionInfo)
	virtual VersionIds GetVersionIds() const override
	{
		return {imtcore::VI_IMTCORE};
	}

	virtual bool GetVersionNumber(int versionId, quint32& result) const override
	{
		result = m_version;

		return versionId == imtcore::VI_IMTCORE;
	}

	virtual QString GetVersionIdDescription(int /*versionId*/) const override
	{
		return QStringLiteral("ImtCore");
	}

	virtual QString GetEncodedVersionName(int /*versionId*/, quint32 versionNumber) const override
	{
		return QString::number(versionNumber);
	}

private:
	quint32 m_version;
};


typedef std::function<std::shared_ptr<iser::ISerializable>()> ModelFactory;


template <class Model>
ModelFactory MakeFactory()
{
	return [](){ return std::make_shared<Model>(); };
}


QByteArray Store(iser::ISerializable& model, quint32 version)
{
	const CImtCoreVersion versionInfo(version);
	iser::CJsonMemWriteArchive archive(&versionInfo);

	return model.Serialize(archive) ? archive.GetData() : QByteArray();
}


bool Load(iser::ISerializable& model, const QByteArray& data)
{
	iser::CJsonMemReadArchive archive(data);

	return model.Serialize(archive);
}


} // namespace


Q_DECLARE_METATYPE(ModelFactory)


// private slots

void CStoredVersionsTest::testFieldIsStoredSinceItsVersion_data()
{
	QTest::addColumn<ModelFactory>("factory");
	QTest::addColumn<QByteArray>("field");
	QTest::addColumn<uint>("version");

	// The version is the first one of the main branch that has the field: the count of its commits plus 10000
	QTest::newRow("user SID") << MakeFactory<imtauth::CUserInfo>() << QByteArrayLiteral("Sid") << 21627u;
	QTest::newRow("password history") << MakeFactory<imtauth::CUserInfo>() << QByteArrayLiteral("PasswordHistory") << 23245u;
	QTest::newRow("group SID") << MakeFactory<imtauth::CUserGroupInfo>() << QByteArrayLiteral("Sid") << 23933u;
	QTest::newRow("group systems") << MakeFactory<imtauth::CUserGroupInfo>() << QByteArrayLiteral("SystemInfos") << 24185u;
	QTest::newRow("session organization") << MakeFactory<imtauth::CSessionInfo>() << QByteArrayLiteral("TenantId") << 21344u;
	QTest::newRow("session product") << MakeFactory<imtauth::CSessionInfo>() << QByteArrayLiteral("ProductId") << 23969u;
	QTest::newRow("token product") << MakeFactory<imtauth::CPersonalAccessToken>() << QByteArrayLiteral("ProductId") << 22641u;
	QTest::newRow("token client product") << MakeFactory<imtauth::CPersonalAccessToken>() << QByteArrayLiteral("ClientProductId") << 23969u;
	QTest::newRow("token organization") << MakeFactory<imtauth::CPersonalAccessToken>() << QByteArrayLiteral("TenantId") << 24693u;
	QTest::newRow("action data") << MakeFactory<imtauth::CUserRecentAction>() << QByteArrayLiteral("ActionData") << 19950u;
	QTest::newRow("action scope") << MakeFactory<imtauth::CUserRecentAction>() << QByteArrayLiteral("Scope") << 24780u;
	QTest::newRow("text filter") << MakeFactory<imtbase::CComplexCollectionFilter>() << QByteArrayLiteral("TextFilter") << 21087u;
	QTest::newRow("URL paths") << MakeFactory<imtcom::CServerConnectionInterfaceParam>() << QByteArrayLiteral("Paths") << 20604u;
	QTest::newRow("job log") << MakeFactory<imthype::CStandardJobOutput>() << QByteArrayLiteral("ExecutionLog") << 19446u;
	QTest::newRow("optional features") << MakeFactory<imtlic::CProductInfo>() << QByteArrayLiteral("OptionalFeatures") << 22961u;
	QTest::newRow("multi product") << MakeFactory<imtlic::CProductInstanceInfo>() << QByteArrayLiteral("IsMultiProduct") << 19767u;
}


void CStoredVersionsTest::testFieldIsStoredSinceItsVersion()
{
	QFETCH(ModelFactory, factory);
	QFETCH(QByteArray, field);
	QFETCH(uint, version);

	const QByteArray tag = '"' + field + '"';
	for (const quint32 archiveVersion : {version - 1, version}){
		const QByteArray data = Store(*factory(), archiveVersion);
		QVERIFY(!data.isEmpty());
		QCOMPARE(data.contains(tag), archiveVersion == version);
		QVERIFY2(Load(*factory(), data), qPrintable(QString::number(archiveVersion)));
	}
}


void CStoredVersionsTest::testArchiveWithoutVersionsHasEveryField()
{
	imtcom::CServerConnectionInterfaceParam connection;
	connection.RegisterProtocol(imtcom::IServerConnectionInterface::PT_HTTP);
	connection.SetPath(imtcom::IServerConnectionInterface::PT_HTTP, QStringLiteral("Api"));

	iser::CJsonMemWriteArchive archive(nullptr);
	QVERIFY(connection.Serialize(archive));

	imtcom::CServerConnectionInterfaceParam copy;
	QVERIFY(Load(copy, archive.GetData()));
	QCOMPARE(copy.GetPath(imtcom::IServerConnectionInterface::PT_HTTP), connection.GetPath(imtcom::IServerConnectionInterface::PT_HTTP));
}


void CStoredVersionsTest::testOldTicketGetsItsWorkflowState()
{
	icomp::TSimComponentWrap<imtdesk::CSupportTicketComp> stored;
	stored.InitComponent();
	stored.SetStatus(imtdesk::ISupportTicket::TS_CLOSED);
	stored.SetStateReason(imtdesk::ISupportTicket::SR_NOT_PLANNED);
	const QByteArray data = Store(stored, 24343);
	QVERIFY(!data.contains("\"WorkflowStatus\""));

	icomp::TSimComponentWrap<imtdesk::CSupportTicketComp> loaded;
	loaded.InitComponent();
	loaded.SetPlannedEffort(5);
	QVERIFY(Load(loaded, data));
	QCOMPARE(loaded.GetWorkflowStatus(), imtdesk::ISupportTicket::WS_REJECTED);
	QCOMPARE(loaded.GetPlannedEffort(), 0);

	QVERIFY(Store(stored, 24344).contains("\"WorkflowStatus\""));
}


void CStoredVersionsTest::testOldConnectionKeepsItsPorts()
{
	imtcom::CServerConnectionInterfaceParam stored;
	stored.RegisterProtocol(imtcom::IServerConnectionInterface::PT_HTTP);
	stored.SetHost(QStringLiteral("server"));
	stored.SetPort(imtcom::IServerConnectionInterface::PT_HTTP, 7788);

	imtcom::CServerConnectionInterfaceParam loaded;
	QVERIFY(Load(loaded, Store(stored, 19316)));
	QCOMPARE(loaded.GetHost(), QStringLiteral("server"));
	QCOMPARE(loaded.GetPort(imtcom::IServerConnectionInterface::PT_HTTP), 7788);
}


I_ADD_TEST(CStoredVersionsTest);
