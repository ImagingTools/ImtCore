// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CCollectionImportSpaceTest.h"


// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <iprm/CParamsSet.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>
#include <iser/IVersionInfo.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/IOperationContext.h>
#include <imtcol/CCollectionImportParam.h>
#include <imtcore/Version.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtservergql/CCollectionImportJobParamsFillerComp.h>
#include <imtservergql/CGqlCollectionImportControllerComp.h>
#include <imtservergql/ICollectionImportController.h>


namespace
{


// The first ImtCore version that writes the space of an import
const quint32 s_spaceVersion = 24850;


class CFixedVersionInfo: virtual public iser::IVersionInfo
{
public:
	explicit CFixedVersionInfo(quint32 imtCoreVersion): m_imtCoreVersion(imtCoreVersion)
	{
	}

	VersionIds GetVersionIds() const override
	{
		return {imtcore::VI_IMTCORE};
	}

	bool GetVersionNumber(int versionId, quint32& result) const override
	{
		if (versionId != imtcore::VI_IMTCORE){
			return false;
		}

		result = m_imtCoreVersion;
		return true;
	}

	QString GetVersionIdDescription(int) const override { return QStringLiteral("ImtCore"); }
	QString GetEncodedVersionName(int, quint32 versionNumber) const override { return QString::number(versionNumber); }

private:
	quint32 m_imtCoreVersion;
};


// The request of a member of the organization A, or of a user outside of organizations
void CreateRequest(const QByteArray& tenantId, imtgql::IGqlContext::PrincipalKind principalKind, imtgql::CGqlRequest& request)
{
	imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
	contextPtr->SetUserId(QByteArrayLiteral("carol"));
	contextPtr->SetTenantId(tenantId);
	contextPtr->SetPrincipalKind(principalKind);
	request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));
}


} // namespace


// private slots

void CCollectionImportSpaceTest::ImportParamKeepsTheSpace()
{
	imtcol::CCollectionImportParam param;
	QVERIFY(param.GetTenantId().isEmpty());
	QCOMPARE(param.GetTenantType(), imtbase::TT_ORGANIZATION);

	param.SetTenant(QByteArrayLiteral("user-1"), imtbase::TT_USER);
	QCOMPARE(param.GetTenantId(), QByteArrayLiteral("user-1"));
	QCOMPARE(param.GetTenantType(), imtbase::TT_USER);

	imtcol::CCollectionImportParam copy;
	QVERIFY(copy.CopyFrom(param));
	QCOMPARE(copy.GetTenantId(), QByteArrayLiteral("user-1"));
	QCOMPARE(copy.GetTenantType(), imtbase::TT_USER);

	istd::IChangeableUniquePtr clonePtr = param.CloneMe();
	QVERIFY(clonePtr.IsValid());
	QCOMPARE(dynamic_cast<imtcol::ICollectionImportParam*>(clonePtr.GetPtr())->GetTenantId(), QByteArrayLiteral("user-1"));

	QVERIFY(param.ResetData());
	QVERIFY(param.GetTenantId().isEmpty());
	QCOMPARE(param.GetTenantType(), imtbase::TT_ORGANIZATION);
}


void CCollectionImportSpaceTest::SpaceSerializationFollowsTheVersion()
{
	imtcol::CCollectionImportParam source;
	source.SetCollectionId(QByteArrayLiteral("Characterization"));
	source.SetTenant(QByteArrayLiteral("user-1"), imtbase::TT_USER);

	// The data of an earlier version has no space: it is read without one and the rest of the data stays intact
	CFixedVersionInfo legacyVersion(s_spaceVersion - 1);
	iser::CMemoryWriteArchive legacyWriteArchive(&legacyVersion);
	QVERIFY(source.Serialize(legacyWriteArchive));

	imtcol::CCollectionImportParam legacyRestored;
	legacyRestored.SetTenant(QByteArrayLiteral("stale"), imtbase::TT_USER);
	iser::CMemoryReadArchive legacyReadArchive(legacyWriteArchive);
	QVERIFY(legacyRestored.Serialize(legacyReadArchive));
	QVERIFY(legacyRestored.GetTenantId().isEmpty());
	QCOMPARE(legacyRestored.GetTenantType(), imtbase::TT_ORGANIZATION);
	QCOMPARE(legacyRestored.GetCollectionId(), QByteArrayLiteral("Characterization"));

	CFixedVersionInfo currentVersion(s_spaceVersion);
	iser::CMemoryWriteArchive currentWriteArchive(&currentVersion);
	QVERIFY(source.Serialize(currentWriteArchive));

	imtcol::CCollectionImportParam currentRestored;
	iser::CMemoryReadArchive currentReadArchive(currentWriteArchive);
	QVERIFY(currentRestored.Serialize(currentReadArchive));
	QCOMPARE(currentRestored.GetTenantId(), QByteArrayLiteral("user-1"));
	QCOMPARE(currentRestored.GetTenantType(), imtbase::TT_USER);
	QCOMPARE(currentRestored.GetCollectionId(), QByteArrayLiteral("Characterization"));
}


void CCollectionImportSpaceTest::OperationContextIsCreatedForASpaceOnly()
{
	imtcol::CCollectionImportParam param;

	// An import without a space creates its documents as before
	QVERIFY(imtcol::CCollectionImportParam::CreateOperationContext(param) == nullptr);

	param.SetTenant(QByteArrayLiteral("A"), imtbase::TT_ORGANIZATION);
	std::unique_ptr<imtbase::IOperationContext> organizationContextPtr = imtcol::CCollectionImportParam::CreateOperationContext(param);
	QVERIFY(organizationContextPtr != nullptr);
	QCOMPARE(organizationContextPtr->GetTenantId(), QByteArrayLiteral("A"));
	QCOMPARE(organizationContextPtr->GetTenantType(), imtbase::TT_ORGANIZATION);

	param.SetTenant(QByteArrayLiteral("user-1"), imtbase::TT_USER);
	std::unique_ptr<imtbase::IOperationContext> userContextPtr = imtcol::CCollectionImportParam::CreateOperationContext(param);
	QVERIFY(userContextPtr != nullptr);
	QCOMPARE(userContextPtr->GetTenantId(), QByteArrayLiteral("user-1"));
	QCOMPARE(userContextPtr->GetTenantType(), imtbase::TT_USER);
}


void CCollectionImportSpaceTest::SessionTakesTheSpaceOfTheRequest_data()
{
	QTest::addColumn<QByteArray>("contextTenantId");
	QTest::addColumn<QByteArray>("expectedTenantId");
	QTest::addColumn<int>("expectedTenantType");

	// A session in an organization is that organization, outside of organizations it is the personal space of the user
	QTest::newRow("organization") << QByteArrayLiteral("A") << QByteArrayLiteral("A") << int(imtbase::TT_ORGANIZATION);
	QTest::newRow("personal space") << QByteArray() << QByteArrayLiteral("carol") << int(imtbase::TT_USER);
}


void CCollectionImportSpaceTest::SessionTakesTheSpaceOfTheRequest()
{
	QFETCH(QByteArray, contextTenantId);
	QFETCH(QByteArray, expectedTenantId);
	QFETCH(int, expectedTenantType);

	imtgql::CGqlRequest request;
	CreateRequest(contextTenantId, imtgql::IGqlContext::PK_USER, request);

	imtservergql::ICollectionImportController::SessionInfo sessionInfo;
	imtservergql::CGqlCollectionImportControllerComp::FillRequestSpace(request, sessionInfo);

	QCOMPARE(sessionInfo.tenantId, expectedTenantId);
	QCOMPARE(int(sessionInfo.tenantType), expectedTenantType);
}


void CCollectionImportSpaceTest::SessionWithoutContextHasNoSpace()
{
	imtgql::CGqlRequest request;

	imtservergql::ICollectionImportController::SessionInfo sessionInfo;
	imtservergql::CGqlCollectionImportControllerComp::FillRequestSpace(request, sessionInfo);

	QVERIFY(sessionInfo.tenantId.isEmpty());
}


void CCollectionImportSpaceTest::JobParamsGetTheSpaceOfTheSession()
{
	icomp::TSimSharedComponentPtr<imtservergql::CCollectionImportJobParamsFillerComp> filler;
	filler->InitComponent();

	imtcol::CCollectionImportParam importParam;
	iprm::CParamsSet jobParams;
	jobParams.SetEditableParameter(QByteArrayLiteral("CollectionImportParam"), &importParam);

	imtservergql::ICollectionImportController::SessionInfo sessionInfo;
	sessionInfo.collectionId = QByteArrayLiteral("Characterization");
	sessionInfo.tenantId = QByteArrayLiteral("A");
	sessionInfo.tenantType = imtbase::TT_ORGANIZATION;

	QVERIFY(filler->FillCollectionImportJobParams(sessionInfo, jobParams));

	QCOMPARE(importParam.GetCollectionId(), QByteArrayLiteral("Characterization"));
	QCOMPARE(importParam.GetTenantId(), QByteArrayLiteral("A"));
	QCOMPARE(importParam.GetTenantType(), imtbase::TT_ORGANIZATION);
	QVERIFY(imtcol::CCollectionImportParam::CreateOperationContext(importParam) != nullptr);
}


I_ADD_TEST(CCollectionImportSpaceTest);
