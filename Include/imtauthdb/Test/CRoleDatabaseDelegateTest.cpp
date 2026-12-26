// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CRoleDatabaseDelegateTest.h"


// Qt includes
#include <QtSql/QSqlField>
#include <QtSql/QSqlRecord>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <idoc/CStandardDocumentMetaInfo.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauthdb/CRoleDatabaseDelegateComp.h>


// private slots

/**
	The description was set as the author, so the lists of the roles showed no description.
*/
void CRoleDatabaseDelegateTest::NameAndDescriptionComeFromTheDocumentTest()
{
	icomp::TSimComponentWrap<imtauthdb::CRoleDatabaseDelegateComp> delegate;
	delegate.SetIdAttr(QByteArrayLiteral("TableName"), QByteArrayLiteral("Roles"));
	delegate.InitComponent();

	QSqlField documentField(QStringLiteral("Document"), QMetaType::fromType<QString>());
	documentField.setValue(QStringLiteral(R"({"RoleName": "Sales", "RoleDescription": "Sells the products"})"));

	QSqlRecord record;
	record.append(documentField);

	idoc::CStandardDocumentMetaInfo metaInfo;
	QVERIFY(delegate.SetCollectionItemMetaInfoFromRecord(record, metaInfo));

	QCOMPARE(metaInfo.GetMetaInfo(idoc::IDocumentMetaInfo::MIT_TITLE).toString(), QStringLiteral("Sales"));
	QCOMPARE(metaInfo.GetMetaInfo(idoc::IDocumentMetaInfo::MIT_DESCRIPTION).toString(), QStringLiteral("Sells the products"));
	QVERIFY(metaInfo.GetMetaInfo(idoc::IDocumentMetaInfo::MIT_AUTHOR).toString().isEmpty());
}


I_ADD_TEST(CRoleDatabaseDelegateTest);


