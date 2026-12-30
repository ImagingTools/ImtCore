// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CAuditMessageDbDelegateTest.h"


// Qt includes
#include <QtCore/QTimeZone>
#include <QtSql/QSqlField>
#include <QtSql/QSqlRecord>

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
	QVERIFY(query.query.contains("\"IsFailure\""));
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


/**
	A message is never deleted, so one whose data cannot be read is made of its columns and stays readable.
*/
void CAuditMessageDbDelegateTest::UnreadableDataIsReadFromColumnsTest()
{
	QSqlRecord record;
	const QList<QPair<QString, QVariant>> values = {
		{QStringLiteral("Id"), QStringLiteral("Message1")},
		{QStringLiteral("Data"), QStringLiteral("{\"broken")},
		{QStringLiteral("LogType"), QStringLiteral("Security")},
		{QStringLiteral("IsFailure"), 1},
		{QStringLiteral("Source"), QStringLiteral("SecurityAudit")},
		{QStringLiteral("ProductId"), QStringLiteral("Product")},
		{QStringLiteral("TenantId"), QStringLiteral("Tenant")},
		{QStringLiteral("Category"), int(istd::IInformationProvider::IC_WARNING)},
		{QStringLiteral("EventId"), QStringLiteral("SignOut")},
		{QStringLiteral("ActorId"), QStringLiteral("alice")},
		{QStringLiteral("SubjectId"), QStringLiteral("bob")},
		{QStringLiteral("Text"), QStringLiteral("Signed out")},
		{QStringLiteral("Time"), QStringLiteral("2026-12-21T10:20:30.400Z")}
	};
	for (const QPair<QString, QVariant>& value : values){
		QSqlField field(value.first, value.second.metaType());
		field.setValue(value.second);
		record.append(field);
	}

	QSqlRecord legacy = record;
	legacy.remove(legacy.indexOf(QStringLiteral("IsFailure")));
	QVERIFY(!m_delegatePtr->CreateObjectFromRecord(legacy).IsValid());

	const istd::IChangeableUniquePtr objectPtr = m_delegatePtr->CreateObjectFromRecord(record);
	const imtauth::IAuditMessage* messagePtr = dynamic_cast<const imtauth::IAuditMessage*>(objectPtr.GetPtr());
	QVERIFY(messagePtr != nullptr);
	QVERIFY(messagePtr->IsFailure());
	QCOMPARE(messagePtr->GetProductId(), QByteArray("Product"));
	QCOMPARE(messagePtr->GetInformationSource(), QStringLiteral("SecurityAudit"));
	QCOMPARE(messagePtr->GetLogTypeId(), QByteArray("Security"));
	QCOMPARE(messagePtr->GetTenantId(), QByteArray("Tenant"));
	QCOMPARE(int(messagePtr->GetInformationCategory()), int(istd::IInformationProvider::IC_WARNING));
	QCOMPARE(messagePtr->GetEventId(), QByteArray("SignOut"));
	QCOMPARE(messagePtr->GetActorId(), QByteArray("alice"));
	QCOMPARE(messagePtr->GetSubjectId(), QByteArray("bob"));
	QCOMPARE(messagePtr->GetInformationDescription(), QStringLiteral("Signed out"));
	QCOMPARE(messagePtr->GetInformationTimeStamp(), QDateTime(QDate(2026, 12, 21), QTime(10, 20, 30, 400), QTimeZone::utc()));
}


I_ADD_TEST(CAuditMessageDbDelegateTest);


