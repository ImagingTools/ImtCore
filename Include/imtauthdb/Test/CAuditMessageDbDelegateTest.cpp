// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CAuditMessageDbDelegateTest.h"


// ACF includes
#include <iprm/CParamsSet.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CComplexCollectionFilter.h>


// private slots

void CAuditMessageDbDelegateTest::init()
{
	m_delegatePtr = std::make_unique<DelegateComp>();
	m_delegatePtr->SetIdAttr(QByteArrayLiteral("TableName"), QByteArrayLiteral("AuditMessages"));
	m_delegatePtr->SetIdAttr(QByteArrayLiteral("ObjectIdColumn"), QByteArrayLiteral("Id"));
	m_delegatePtr->InitComponent();

	m_messagePtr = std::make_unique<imtauth::CAuditMessage>(
				imtauth::AuditLogTypes::s_application,
				istd::IInformationProvider::IC_INFO,
				QByteArrayLiteral("MemberAdded"),
				QStringLiteral("Member added"),
				QStringLiteral("Test"));
	m_messagePtr->SetTenantId(QByteArrayLiteral("Tenant"));
}


void CAuditMessageDbDelegateTest::cleanup()
{
	m_messagePtr.reset();
	m_delegatePtr.reset();
}


void CAuditMessageDbDelegateTest::InsertIsMadeTest()
{
	const imtdb::IDatabaseObjectDelegate::NewObjectQuery query = m_delegatePtr->CreateNewObjectQuery(
				QByteArrayLiteral("AuditMessage"),
				QByteArrayLiteral("Message1"),
				QString(),
				QString(),
				m_messagePtr.get(),
				nullptr);

	QVERIFY(query.query.startsWith("INSERT INTO"));
}


void CAuditMessageDbDelegateTest::UpdateIsNotMadeTest()
{
	QVERIFY(m_delegatePtr->CreateUpdateObjectQuery(m_collection, QByteArrayLiteral("Message1"), *m_messagePtr, nullptr).isEmpty());
	QVERIFY(m_delegatePtr->CreateUpdateObjectQueryWithParameters(m_collection, QByteArrayLiteral("Message1"), *m_messagePtr, nullptr).query.isEmpty());
}


void CAuditMessageDbDelegateTest::RemovalIsNotMadeTest()
{
	QVERIFY(m_delegatePtr->CreateDeleteObjectsQuery(m_collection, {QByteArrayLiteral("Message1")}, nullptr).isEmpty());

	const iprm::CParamsSet emptyParams;
	QVERIFY(m_delegatePtr->CreateDeleteObjectSetQuery(m_collection, &emptyParams, nullptr).isEmpty());
	QVERIFY(m_delegatePtr->CreateDeleteObjectSetQuery(m_collection).isEmpty());
}


void CAuditMessageDbDelegateTest::ResetIsNotMadeTest()
{
	QVERIFY(m_delegatePtr->CreateResetQuery(m_collection).isEmpty());
}


void CAuditMessageDbDelegateTest::RenameAndDescriptionAreNotMadeTest()
{
	QVERIFY(m_delegatePtr->CreateRenameObjectQuery(m_collection, QByteArrayLiteral("Message1"), QStringLiteral("Name"), nullptr).isEmpty());
	QVERIFY(m_delegatePtr->CreateDescriptionObjectQuery(m_collection, QByteArrayLiteral("Message1"), QStringLiteral("Text"), nullptr).isEmpty());
}


/**
	A ';' in the search text stays a ';': the selection is not split into statements, so it is not encoded for that.
*/
void CAuditMessageDbDelegateTest::TextSearchKeepsSemicolonTest()
{
	typedef imtbase::IComplexCollectionFilter Filter;

	Filter::FieldMetaInfo textInfo;
	textInfo.flags = Filter::SO_TEXT_FILTER;

	Filter::Fields fields;
	fields << Filter::FieldInfo(imtauth::AuditMessageFields::s_text, textInfo);

	imtbase::CComplexCollectionFilter filter;
	filter.SetFields(fields);
	filter.SetTextFilter(QStringLiteral("A;B'"));

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &filter);

	const QString query = QString::fromUtf8(m_delegatePtr->GetSelectionQuery(QByteArray(), 0, -1, &params));

	QVERIFY(query.contains(QStringLiteral(R"(LOWER("Text") LIKE '%a;b''%' ESCAPE '!')")));
	QVERIFY(!query.contains(QChar('\b')));
}


I_ADD_TEST(CAuditMessageDbDelegateTest);


