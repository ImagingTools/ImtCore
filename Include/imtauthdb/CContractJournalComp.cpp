// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CContractJournalComp.h>


// Qt includes
#include <QtCore/QSet>
#include <QtCore/QStringList>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

// ACF includes
#include <iser/CJsonMemReadArchive.h>
#include <iser/ISerializable.h>

// ImtCore includes
#include <imtauthdb/AuthSql.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


// reimplemented (imtauth::IContractJournal)

bool CContractJournalComp::ListEvents(const imtauth::ContractEventListRequest& request, imtauth::ContractEventPage& page) const
{
	page = imtauth::ContractEventPage();

	if (!m_databaseEngineCompPtr.IsValid() || !m_eventFactoryCompPtr.IsValid()){
		return false;
	}

	if (request.contractId.isEmpty()){
		return true;
	}

	// A record without the privacy written counts as private; a reader without an organization sees the common records only,
	// not the private ones of records without one
	const QString tenant = authsql::Literal(request.tenantId);
	QStringList conditions = {
				QStringLiteral(R"("ContractId" = %1)").arg(authsql::Literal(request.contractId)),
				request.tenantId.isEmpty()
							? QStringLiteral(R"("IsPrivate" = 0)")
							: QStringLiteral(R"(("IsPrivate" = 0 OR "TenantId" = %1 OR "PeerTenantId" = %1))").arg(tenant)};

	if (!request.eventTypes.isEmpty()){
		QStringList types;
		QSet<int> seen;
		for (int eventType : request.eventTypes){
			if (!seen.contains(eventType)){
				seen.insert(eventType);
				types << QString::number(eventType);
			}
		}

		conditions << QStringLiteral(R"("Type" IN (%1))").arg(types.join(QStringLiteral(", ")));
	}

	const QString condition = conditions.join(QStringLiteral(" AND "));

	QSqlError sqlError;
	QSqlQuery countQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT COUNT(*) FROM %1 WHERE %2)").arg(Table(), condition).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !countQuery.next()){
		SendErrorMessage(0, sqlError.text(), "Contract journal");

		return false;
	}

	page.totalCount = countQuery.value(0).toInt();
	if (request.count == 0 || qMax(0, request.offset) >= page.totalCount){
		return true;
	}

	QSqlQuery selectQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT "Id", "Data" FROM %1 WHERE %2 ORDER BY "Time" DESC, "Id" DESC%3)")
							.arg(Table(), condition, authsql::Portion(request.offset, request.count, IsPostgres()))
							.toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract journal");

		return false;
	}

	while (selectQuery.next()){
		imtauth::IContractEventInfoUniquePtr eventPtr = m_eventFactoryCompPtr.CreateInstance();
		iser::ISerializable* serializablePtr = dynamic_cast<iser::ISerializable*>(eventPtr.GetPtr());
		if (serializablePtr == nullptr){
			return false;
		}

		iser::CJsonMemReadArchive archive(selectQuery.value(1).toString().toUtf8(), false);
		if (!serializablePtr->Serialize(archive)){
			// One broken record does not hide the journal; it is left out of the page
			SendWarningMessage(0, QStringLiteral("The record '%1' of a journal could not be read").arg(selectQuery.value(0).toString()), "Contract journal");

			continue;
		}

		page.events.append(imtauth::IContractEventInfoSharedPtr::CreateFromUnique(std::move(eventPtr)));
	}

	return true;
}


bool CContractJournalComp::FindEvent(
			const QByteArray& contractId,
			const QByteArray& tenantId,
			imtauth::IContractEventInfo::EventType eventType,
			const QByteArray& subjectId,
			bool& isFound) const
{
	isFound = false;

	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	const QString subjectCondition = subjectId.isEmpty()
				? QStringLiteral(R"(("SubjectId" IS NULL OR "SubjectId" = ''))")
				: QStringLiteral(R"("SubjectId" = %1)").arg(authsql::Literal(subjectId));
	const QString tenantCondition = tenantId.isEmpty()
				? QStringLiteral(R"(("TenantId" IS NULL OR "TenantId" = ''))")
				: QStringLiteral(R"("TenantId" = %1)").arg(authsql::Literal(tenantId));

	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT 1 FROM %1 WHERE "ContractId" = %2 AND "Type" = %3 AND %4 AND %5 LIMIT 1)")
							.arg(Table(), authsql::Literal(contractId), QString::number(int(eventType)), tenantCondition, subjectCondition)
							.toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract journal");

		return false;
	}

	isFound = query.next();

	return true;
}


// private methods

QString CContractJournalComp::Table() const
{
	return authsql::Table(*m_tableNameAttrPtr);
}


bool CContractJournalComp::IsPostgres() const
{
	return m_databaseEngineCompPtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
}


} // namespace imtauthdb


