// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CContractGrantProviderComp.h>


// Qt includes
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

// ImtCore includes
#include <imtauth/ContractState.h>
#include <imtauthdb/AuthSql.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


// reimplemented (imtauth::IContractGrantProvider)

bool CContractGrantProviderComp::GetGrantsInForce(
			const QByteArrayList& granteeTenantIds,
			const QByteArrayList& groupIds,
			const QByteArray& grantorTenantId,
			const QByteArray& productId,
			imtauth::ContractGrants& grants) const
{
	grants.clear();

	QStringList grantees;
	for (const QByteArray& granteeId : granteeTenantIds){
		if (!granteeId.isEmpty() && granteeId != grantorTenantId){
			grantees.append(imtdb::sql::Literal(granteeId));
		}
	}

	QStringList groups;
	for (const QByteArray& groupId : groupIds){
		if (!groupId.isEmpty()){
			groups.append(imtdb::sql::Literal(groupId));
		}
	}

	if (grantees.isEmpty() || groups.isEmpty() || productId.isEmpty()){
		return true;
	}

	const QString now = imtdb::sql::TimeLiteral(QDateTime::currentDateTimeUtc());
	const QString groupList = groups.join(QLatin1Char(','));
	const QString receivedGroups = QStringLiteral(R"("%1")").arg(QString::fromUtf8(*m_receivedGroupsTableNameAttrPtr));

	// The groups the grantee chose for the allocation, else for the contract, else for all its contracts of the product
	const QString chosenFor = QStringLiteral(R"(SELECT 1 FROM %1 chosen WHERE chosen."ContractId" = %2 AND chosen."TenantId" = allocation."GranteeTenantId" AND chosen."AllocationId" = %3)")
				.arg(receivedGroups);
	const QString forAllocation = chosenFor.arg(QStringLiteral(R"(allocation."ContractId")"), QStringLiteral(R"(allocation."AllocationId")"));
	const QString forContract = chosenFor.arg(QStringLiteral(R"(allocation."ContractId")"), QStringLiteral("''"));
	const QString forOrganization = chosenFor.arg(imtdb::sql::Literal(imtauth::GetOrganizationRecordId(productId)), QStringLiteral("''"));
	const QString ofUser = QStringLiteral(R"( AND chosen."GroupId" IN (%1))").arg(groupList);
	const QString groupCondition = QStringLiteral(
				"(EXISTS (%1%4) OR (NOT EXISTS (%1) AND (EXISTS (%2%4) OR (NOT EXISTS (%2) AND EXISTS (%3%4)))))")
				.arg(forAllocation, forContract, forOrganization, ofUser);

	QString grantorCondition;
	if (!grantorTenantId.isEmpty()){
		grantorCondition = QStringLiteral(R"( AND bound."GrantorTenantId" = %1)").arg(imtdb::sql::Literal(grantorTenantId));
	}

	// The distinct grants first, then one allocation in force for each: thousands of contracts between two organizations give one grant
	const QString queryText = QStringLiteral(
				R"(SELECT grant_set."GrantorTenantId", grant_set."GranteeTenantId", grant_set."PermissionIds" )"
				R"(FROM (SELECT DISTINCT bound."GrantorTenantId", bound."GranteeTenantId", bound."PermissionIds" FROM "%1" bound )"
				R"(WHERE bound."GranteeTenantId" IN (%3) AND bound."ProductId" = %4%5 AND bound."Bound" = 1) grant_set )"
				R"(WHERE EXISTS (SELECT 1 FROM "%1" allocation JOIN "%2" contract ON contract."Id" = allocation."ContractId" )"
				R"(WHERE allocation."GranteeTenantId" = grant_set."GranteeTenantId" AND allocation."GrantorTenantId" = grant_set."GrantorTenantId" )"
				R"(AND allocation."PermissionIds" = grant_set."PermissionIds" AND allocation."ProductId" = %4 AND allocation."Bound" = 1 )"
				R"(AND (allocation."ValidFrom" IS NULL OR allocation."ValidFrom" <= %6) AND (allocation."ValidUntil" IS NULL OR allocation."ValidUntil" > %6) )"
				R"(AND %7 = %8 AND %9))")
				.arg(QString::fromUtf8(*m_allocationsTableNameAttrPtr),
							QString::fromUtf8(*m_contractsTableNameAttrPtr),
							grantees.join(QLatin1Char(',')),
							imtdb::sql::Literal(productId),
							grantorCondition,
							now,
							authsql::ContractStateAt(QStringLiteral("contract."), now),
							QString::number(int(imtauth::CS_ACTIVE)),
							groupCondition);

	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(queryText.toUtf8(), &sqlError, true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "ContractGrants");

		return false;
	}

	while (query.next()){
		imtauth::ContractGrant grant;
		grant.grantorTenantId = query.value(0).toByteArray();
		grant.granteeTenantId = query.value(1).toByteArray();
		grant.permissionIds = query.value(2).toByteArray().split(',');
		grant.permissionIds.removeAll(QByteArray());
		if (!grant.permissionIds.isEmpty()){
			grants.append(grant);
		}
	}

	return true;
}


} // namespace imtauthdb


