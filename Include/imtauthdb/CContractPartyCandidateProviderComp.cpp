// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CContractPartyCandidateProviderComp.h>


// Qt includes
#include <QtCore/QUuid>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtauth/ContractState.h>
#include <imtauth/ITenantConnectionInfo.h>
#include <imtauthdb/AuthSql.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


// reimplemented (imtauth::IContractPartyCandidateProvider)

bool CContractPartyCandidateProviderComp::ListPartyCandidates(
			const imtauth::ContractPartyCandidateListRequest& request,
			imtauth::ContractPartyCandidatePage& page) const
{
	page = imtauth::ContractPartyCandidatePage();

	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	// The IDs of the organizations are UUIDs in PostgreSQL: another one is no organization there
	if (request.tenantId.isEmpty() || (IsPostgres() && QUuid::fromString(QString::fromUtf8(request.tenantId)).isNull())){
		return true;
	}

	QHash<QByteArray, bool> partners;
	if (!ReadPartners(request.tenantId, request.productId, partners)){
		return false;
	}

	partners.remove(request.tenantId);
	for (const QByteArray& excludedId : request.excludedTenantIds){
		partners.remove(excludedId);
	}

	QByteArrayList partnerIds;
	for (auto iter = partners.constBegin(); iter != partners.constEnd(); ++iter){
		// A group of an internal contract is no organization
		if (!IsPostgres() || !QUuid::fromString(QString::fromUtf8(iter.key())).isNull()){
			partnerIds.append(iter.key());
		}
	}

	if (partnerIds.isEmpty()){
		return true;
	}

	// Inactive organizations and the groups, which are no organizations, drop out here
	QString condition = QStringLiteral(R"("Id" IN (%1) AND "IsActive" = TRUE)").arg(imtdb::SqlValueList(partnerIds));
	const QString text = request.text.trimmed();
	if (!text.isEmpty()){
		condition += QStringLiteral(" AND ") + imtdb::CreateContainsIgnoringCaseCondition(QStringLiteral(R"("Name")"), text);
	}

	const QString tenantsTableName = QStringLiteral(R"("%1")").arg(QString::fromUtf8(*m_tenantsTableNameAttrPtr));

	QSqlError sqlError;
	QSqlQuery countQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT COUNT(*) FROM %1 WHERE %2;)").arg(tenantsTableName, condition).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !countQuery.next()){
		SendErrorMessage(0, sqlError.text(), "Contract party candidates");

		return false;
	}

	page.totalCount = countQuery.value(0).toInt();
	if (request.count == 0 || page.totalCount == 0){
		return true;
	}

	const int offset = qMax(0, request.offset);
	QString portion;
	if (request.count > 0){
		portion = QStringLiteral(" LIMIT %1 OFFSET %2").arg(request.count).arg(offset);
	}
	else if (offset > 0){
		// SQLite takes no OFFSET without a LIMIT
		portion = IsPostgres() ? QStringLiteral(" OFFSET %1").arg(offset) : QStringLiteral(" LIMIT -1 OFFSET %1").arg(offset);
	}

	QSqlQuery selectQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT "Id", "Name" FROM %1 WHERE %2 ORDER BY "Name", "Id"%3;)").arg(tenantsTableName, condition, portion).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract party candidates");

		return false;
	}

	while (selectQuery.next()){
		const QSqlRecord record = selectQuery.record();

		imtauth::ContractPartyCandidate candidate;
		candidate.tenantId = imtdb::VariantToByteArray(record.value(QStringLiteral("Id")));
		candidate.tenantName = record.value(QStringLiteral("Name")).toString();
		candidate.isInAddressBook = partners.value(candidate.tenantId, false);
		page.candidates.append(candidate);
	}

	return true;
}


// private methods

bool CContractPartyCandidateProviderComp::ReadPartners(const QByteArray& tenantId, const QByteArray& productId, QHash<QByteArray, bool>& partners) const
{
	const QString tenantLiteral = imtdb::SqlLiteral(QString::fromUtf8(tenantId));

	// The other side of every active connection of the organization: both sides are indexed
	const QString connectionsQuery = QStringLiteral(
				R"(SELECT CASE WHEN "TenantAId" = %1 THEN "TenantBId" ELSE "TenantAId" END AS "PartnerId" FROM "%2" )"
				R"(WHERE ("TenantAId" = %1 OR "TenantBId" = %1) AND "Status" = %3;)")
				.arg(tenantLiteral, QString::fromUtf8(*m_connectionsTableNameAttrPtr))
				.arg(int(imtauth::ITenantConnectionInfo::CS_ACTIVE));

	// The other parties of the contracts of the organization that are signed or in force
	const QString partiesQuery = QStringLiteral(
				R"(SELECT DISTINCT other."TenantId" AS "PartnerId" FROM "%1" own )"
				R"(JOIN "%2" contract ON contract."Id" = own."ContractId" )"
				R"(JOIN "%1" other ON other."ContractId" = own."ContractId" )"
				R"(WHERE own."TenantId" = %3 AND contract."ProductId" = %4 AND %5 IN (%6);)")
				.arg(
							QString::fromUtf8(*m_partiesTableNameAttrPtr),
							QString::fromUtf8(*m_contractsTableNameAttrPtr),
							tenantLiteral,
							imtdb::SqlLiteral(QString::fromUtf8(productId)),
							authsql::ContractStateAt(QStringLiteral("contract."), authsql::TimeLiteral(QDateTime::currentDateTimeUtc())),
							authsql::StateList({imtauth::CS_SIGNED, imtauth::CS_ACTIVE}));

	const QList<std::pair<QString, bool>> queries = {{connectionsQuery, true}, {partiesQuery, false}};
	for (const std::pair<QString, bool>& query : queries){
		QSqlError sqlError;
		QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(query.first.toUtf8(), &sqlError, true);
		if (sqlError.type() != QSqlError::NoError){
			SendErrorMessage(0, sqlError.text(), "Contract party candidates");

			return false;
		}

		while (sqlQuery.next()){
			const QByteArray partnerId = imtdb::VariantToByteArray(sqlQuery.value(0));
			if (!partnerId.isEmpty()){
				// The address book comes first and wins
				if (!partners.contains(partnerId)){
					partners.insert(partnerId, query.second);
				}
			}
		}
	}

	return true;
}


bool CContractPartyCandidateProviderComp::IsPostgres() const
{
	return m_databaseEngineCompPtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
}


} // namespace imtauthdb


