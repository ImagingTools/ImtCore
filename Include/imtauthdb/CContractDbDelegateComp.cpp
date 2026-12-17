// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CContractDbDelegateComp.h>


// Qt includes
#include <QtCore/QSet>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ACF includes
#include <iprm/ITextParam.h>
#include <iprm/TParamsPtr.h>

// ImtCore includes
#include <imtbase/imtbase.h>
#include <imtauth/ContractState.h>
#include <imtauthdb/CContractAudienceComp.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


// protected methods

// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)

istd::IChangeableUniquePtr CContractDbDelegateComp::CreateDataObject() const
{
	istd::TUniqueInterfacePtr<imtauth::IContractInfo> objectPtr = m_dataFactoryCompPtr.CreateInstance();

	return objectPtr;
}


bool CContractDbDelegateComp::GetColumns(const istd::IChangeable& object, Columns& columns) const
{
	const imtauth::IContractInfo* contractPtr = dynamic_cast<const imtauth::IContractInfo*>(&object);
	if (contractPtr == nullptr){
		return false;
	}

	columns.append({QStringLiteral("InitiatorTenantId"), IdLiteral(contractPtr->GetInitiatorTenantId())});
	columns.append({QStringLiteral("ProductId"), IdLiteral(contractPtr->GetProductId())});
	columns.append({QStringLiteral("Number"), TextLiteral(contractPtr->GetNumber())});
	columns.append({QStringLiteral("Name"), TextLiteral(contractPtr->GetName())});
	columns.append({QStringLiteral("State"), NumberLiteral(int(imtauth::ComputeContractState(*contractPtr, QDateTime::currentDateTimeUtc()).state))});
	columns.append({QStringLiteral("SubmittedAt"), TimeLiteral(contractPtr->GetSubmittedAt())});
	columns.append({QStringLiteral("CreatedAt"), TimeLiteral(contractPtr->GetCreatedAt())});
	columns.append({QStringLiteral("UpdatedAt"), TimeLiteral(contractPtr->GetUpdatedAt())});

	return true;
}


QString CContractDbDelegateComp::CreateDependentStatements(const QByteArray& objectId, const istd::IChangeable* objectPtr) const
{
	const QString partiesTableName = QStringLiteral(R"("%1")").arg(QString::fromUtf8(*m_partiesTableNameAttrPtr));
	QString retVal = QStringLiteral(R"(DELETE FROM %1 WHERE "ContractId" = %2;)").arg(partiesTableName, IdLiteral(objectId));
	retVal += QStringLiteral(R"(DELETE FROM "%1" WHERE "ContractId" = %2;)").arg(QString::fromUtf8(*m_allocationsTableNameAttrPtr), IdLiteral(objectId));

	const imtauth::IContractInfo* contractPtr = dynamic_cast<const imtauth::IContractInfo*>(objectPtr);
	if (contractPtr == nullptr){
		return retVal;
	}

	// The organizations and the groups: a list of a member selects the contracts of its groups by this index
	QStringList rows;
	QSet<QByteArray> partyIds;
	for (const imtauth::IContractInfo::Party& party : contractPtr->GetParties()){
		if (!party.tenantId.isEmpty() && !partyIds.contains(party.tenantId)){
			partyIds.insert(party.tenantId);
			rows << QStringLiteral("(%1, %2)").arg(IdLiteral(objectId), IdLiteral(party.tenantId));
		}
	}

	if (!rows.isEmpty()){
		retVal += QStringLiteral(R"(INSERT INTO %1 ("ContractId", "TenantId") VALUES %2;)").arg(partiesTableName, rows.join(QStringLiteral(", ")));
	}

	retVal += CreateAllocationRows(objectId, *contractPtr);

	return retVal;
}


bool CContractDbDelegateComp::CreateCustomFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const
{
	if (imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("ProductId"))
				|| imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("PartyTenantId"))
				|| imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("ContractStates"))
				|| imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("GranteeTenantIds"))
				|| imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("GrantorTenantId")))
	{
		return false;
	}

	if (!CreateListConditions(filterParams, conditions)){
		return false;
	}

	// The contracts that give permissions to one of the grantees, from one grantor if it is given
	iprm::TParamsPtr<iprm::ITextParam> granteesParamPtr(&filterParams, "GranteeTenantIds", false);
	iprm::TParamsPtr<iprm::ITextParam> grantorParamPtr(&filterParams, "GrantorTenantId", false);
	if (granteesParamPtr.IsValid()){
		QStringList grantees;
		for (const QString& granteeId : granteesParamPtr->GetText().split(QLatin1Char(','), Qt::SkipEmptyParts)){
			grantees.append(TextLiteral(granteeId.trimmed()));
		}

		// No grantee selects nothing, never every contract
		if (grantees.isEmpty()){
			conditions.append(QStringLiteral("1 = 0"));
		}
		else{
			QString allocationCondition = QStringLiteral(R"("GranteeTenantId" IN (%1))").arg(grantees.join(QLatin1Char(',')));
			if (grantorParamPtr.IsValid() && !grantorParamPtr->GetText().isEmpty()){
				allocationCondition += QStringLiteral(R"( AND "GrantorTenantId" = %1)").arg(TextLiteral(grantorParamPtr->GetText()));
			}

			conditions.append(QStringLiteral(R"("Id" IN (SELECT "ContractId" FROM "%1" WHERE %2))")
						.arg(QString::fromUtf8(*m_allocationsTableNameAttrPtr), allocationCondition));
		}
	}
	else if (grantorParamPtr.IsValid() && !grantorParamPtr->GetText().isEmpty()){
		// A grantor without the grantees would select by a column without its own index
		return false;
	}

	iprm::TParamsPtr<iprm::ITextParam> productParamPtr(&filterParams, "ProductId", false);
	if (productParamPtr.IsValid() && !productParamPtr->GetText().isEmpty()){
		conditions.append(QStringLiteral(R"("ProductId" = %1)").arg(TextLiteral(productParamPtr->GetText())));
	}

	iprm::TParamsPtr<iprm::ITextParam> partyParamPtr(&filterParams, "PartyTenantId", false);
	if (partyParamPtr.IsValid() && !partyParamPtr->GetText().isEmpty()){
		conditions.append(QStringLiteral(R"("Id" IN (SELECT "ContractId" FROM "%1" WHERE "TenantId" = %2))")
					.arg(QString::fromUtf8(*m_partiesTableNameAttrPtr), TextLiteral(partyParamPtr->GetText())));
	}

	// The states stored with the contracts, as numbers separated by commas
	iprm::TParamsPtr<iprm::ITextParam> statesParamPtr(&filterParams, "ContractStates", false);
	if (statesParamPtr.IsValid() && !statesParamPtr->GetText().isEmpty()){
		QStringList states;
		for (const QString& stateText : statesParamPtr->GetText().split(QLatin1Char(','), Qt::SkipEmptyParts)){
			bool isNumber = false;
			const int state = stateText.trimmed().toInt(&isNumber);
			if (isNumber){
				states.append(NumberLiteral(state));
			}
		}

		if (!states.isEmpty()){
			conditions.append(QStringLiteral(R"("State" IN (%1))").arg(states.join(QLatin1Char(','))));
		}
	}

	return BaseClass::CreateCustomFilterConditions(filterParams, conditions);
}


// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)

bool CContractDbDelegateComp::CreateTableIfNeeded()
{
	if (!BaseClass::CreateTableIfNeeded()){
		return false;
	}

	return EnsureIndexes() && EnsureAudienceTable();
}


// private methods

bool CContractDbDelegateComp::CreateListConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const
{
	static const QByteArrayList listParamIds = {
		QByteArrayLiteral("ListTenantId"),
		QByteArrayLiteral("ListOrganization"),
		QByteArrayLiteral("ListGroupIds"),
		QByteArrayLiteral("ListText"),
		QByteArrayLiteral("ListSentOnly"),
		QByteArrayLiteral("ListExcludedId"),
		QByteArrayLiteral("ListPartyId"),
		QByteArrayLiteral("ListAudienceUserId")};
	for (const QByteArray& paramId : listParamIds){
		if (imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, paramId)){
			return false;
		}
	}

	iprm::TParamsPtr<iprm::ITextParam> tenantParamPtr(&filterParams, "ListTenantId", false);
	if (!tenantParamPtr.IsValid()){
		return true;
	}

	const QString tenantLiteral = TextLiteral(tenantParamPtr->GetText());
	const QString partiesTableName = QString::fromUtf8(*m_partiesTableNameAttrPtr);
	QStringList visibleParts;

	// The contracts of the organization: a draft only for its initiator
	iprm::TParamsPtr<iprm::ITextParam> organizationParamPtr(&filterParams, "ListOrganization", false);
	if (organizationParamPtr.IsValid() && organizationParamPtr->GetText() == QStringLiteral("1")){
		visibleParts.append(QStringLiteral(R"(("Id" IN (SELECT "ContractId" FROM "%1" WHERE "TenantId" = %2) AND ("SubmittedAt" IS NOT NULL OR "InitiatorTenantId" = %2)))")
					.arg(partiesTableName, tenantLiteral));
	}

	// The concluded internal contracts of the organization binding a group of the user
	iprm::TParamsPtr<iprm::ITextParam> groupsParamPtr(&filterParams, "ListGroupIds", false);
	if (groupsParamPtr.IsValid()){
		QStringList groups;
		for (const QString& groupId : groupsParamPtr->GetText().split(QLatin1Char(','), Qt::SkipEmptyParts)){
			groups.append(TextLiteral(groupId.trimmed()));
		}

		if (!groups.isEmpty()){
			visibleParts.append(QStringLiteral(R"(("InitiatorTenantId" = %1 AND "State" IN (%2, %3) AND "Id" IN (SELECT "ContractId" FROM "%4" WHERE "TenantId" IN (%5))))")
						.arg(tenantLiteral,
									NumberLiteral(imtauth::CS_SIGNED),
									NumberLiteral(imtauth::CS_ACTIVE),
									partiesTableName,
									groups.join(QLatin1Char(','))));
		}
	}

	// The concluded contracts of the organization addressing the user, found by the index of the users of the lists
	iprm::TParamsPtr<iprm::ITextParam> audienceUserParamPtr(&filterParams, "ListAudienceUserId", false);
	if (audienceUserParamPtr.IsValid() && !audienceUserParamPtr->GetText().isEmpty()){
		visibleParts.append(QStringLiteral(R"(("InitiatorTenantId" = %1 AND "State" IN (%2, %3) AND "Id" IN (SELECT "ContractId" FROM "%4" WHERE "UserId" = %5 AND "RemovedAt" IS NULL)))")
					.arg(tenantLiteral,
								NumberLiteral(imtauth::CS_SIGNED),
								NumberLiteral(imtauth::CS_ACTIVE),
								QString::fromUtf8(*m_audienceTableNameAttrPtr),
								TextLiteral(audienceUserParamPtr->GetText())));
	}

	// Nothing to see is nothing, never every contract
	conditions.append(visibleParts.isEmpty() ? QStringLiteral("1 = 0") : QStringLiteral("(%1)").arg(visibleParts.join(QStringLiteral(" OR "))));

	iprm::TParamsPtr<iprm::ITextParam> textParamPtr(&filterParams, "ListText", false);
	if (textParamPtr.IsValid() && !textParamPtr->GetText().trimmed().isEmpty()){
		conditions.append(QStringLiteral("(%1 OR %2)").arg(
					imtdb::CreateContainsIgnoringCaseCondition(QStringLiteral(R"("Number")"), textParamPtr->GetText().trimmed()),
					imtdb::CreateContainsIgnoringCaseCondition(QStringLiteral(R"("Name")"), textParamPtr->GetText().trimmed())));
	}

	// A sent contract has its number, which a reference shows
	iprm::TParamsPtr<iprm::ITextParam> sentOnlyParamPtr(&filterParams, "ListSentOnly", false);
	if (sentOnlyParamPtr.IsValid() && sentOnlyParamPtr->GetText() == QStringLiteral("1")){
		conditions.append(QStringLiteral(R"("SubmittedAt" IS NOT NULL)"));
	}

	iprm::TParamsPtr<iprm::ITextParam> excludedParamPtr(&filterParams, "ListExcludedId", false);
	if (excludedParamPtr.IsValid() && !excludedParamPtr->GetText().isEmpty()){
		conditions.append(QStringLiteral(R"("Id" <> %1)").arg(TextLiteral(excludedParamPtr->GetText())));
	}

	iprm::TParamsPtr<iprm::ITextParam> partyParamPtr(&filterParams, "ListPartyId", false);
	if (partyParamPtr.IsValid() && !partyParamPtr->GetText().isEmpty()){
		conditions.append(QStringLiteral(R"("Id" IN (SELECT "ContractId" FROM "%1" WHERE "TenantId" = %2))")
					.arg(partiesTableName, TextLiteral(partyParamPtr->GetText())));
	}

	return true;
}


QString CContractDbDelegateComp::CreateAllocationRows(const QByteArray& objectId, const imtauth::IContractInfo& contract) const
{
	QStringList rows;
	for (const imtauth::IContractInfo::Allocation& allocation : contract.GetAllocations()){
		if (allocation.allocationId.isEmpty() || allocation.granteeTenantId.isEmpty()){
			continue;
		}

		rows << QStringLiteral("(%1, %2, %3, %4, %5)").arg(
					IdLiteral(objectId),
					IdLiteral(allocation.allocationId),
					IdLiteral(contract.GetProductId()),
					IdLiteral(allocation.grantorTenantId),
					IdLiteral(allocation.granteeTenantId));
	}

	if (rows.isEmpty()){
		return QString();
	}

	return QStringLiteral(R"(INSERT INTO "%1" ("ContractId", "AllocationId", "ProductId", "GrantorTenantId", "GranteeTenantId") VALUES %2;)")
				.arg(QString::fromUtf8(*m_allocationsTableNameAttrPtr), rows.join(QStringLiteral(", ")));
}


bool CContractDbDelegateComp::EnsureIndexes()
{
	const bool autoCreateTable = m_autoCreateTableAttrPtr.IsValid() ? *m_autoCreateTableAttrPtr : false;
	if (!autoCreateTable || !m_databaseEngineCompPtr.IsValid()){
		return true;
	}

	const QString allocationsTableName = QString::fromUtf8(*m_allocationsTableNameAttrPtr);
	if (TableExists(allocationsTableName)){
		return true;
	}

	const QByteArray scriptPath = m_createTableScriptPathAttrPtr.IsValid() ? *m_createTableScriptPathAttrPtr : QByteArray();
	if (scriptPath.isEmpty()){
		return false;
	}

	// One transaction with the new table: a fill that fails leaves no table, and the next start fills it again
	if (!m_databaseEngineCompPtr->BeginTransaction()){
		return false;
	}

	// The script makes only the tables it is missing
	if (!ExecuteTableScript(scriptPath, allocationsTableName)){
		m_databaseEngineCompPtr->CancelTransaction();

		return false;
	}

	// The contracts stored before the index, a page at a time: their permissions, and their parties with the groups
	constexpr int s_pageSize = 500;
	int contractCount = 0;
	for (int offset = 0; ; offset += s_pageSize){
		QStringList statements;
		int rowCount = 0;
		{
			QSqlError error;
			QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
						QStringLiteral(R"(SELECT "Id", "Data" FROM %1 ORDER BY "Id" LIMIT %2 OFFSET %3)")
									.arg(GetQuotedTableName(), QString::number(s_pageSize), QString::number(offset)).toUtf8(),
						&error);
			if (error.type() != QSqlError::NoError){
				m_databaseEngineCompPtr->CancelTransaction();
				SendErrorMessage(0, QStringLiteral("The contracts could not be read to index them: %1").arg(error.text()));

				return false;
			}

			while (query.next()){
				++rowCount;
				const QByteArray contractId = query.value(0).toByteArray();
				istd::IChangeableUniquePtr objectPtr = CreateObjectFromRecord(query.record(), nullptr);
				if (dynamic_cast<const imtauth::IContractInfo*>(objectPtr.GetPtr()) == nullptr){
					// The contract cannot give anything while it cannot be read; it is indexed when it is saved again
					SendWarningMessage(0, QStringLiteral("The contract '%1' could not be read; it is not indexed").arg(QString::fromUtf8(contractId)));

					continue;
				}

				statements += imtdb::SplitSqlStatements(CreateDependentStatements(contractId, objectPtr.GetPtr()));
				++contractCount;
			}
		}

		for (QString& statement : statements){
			statement = statement.trimmed();
			if (statement.isEmpty()){
				continue;
			}

			QSqlError error;
			m_databaseEngineCompPtr->ExecSqlQuery(statement.replace('\b', ';').toUtf8(), &error);
			if (error.type() != QSqlError::NoError){
				m_databaseEngineCompPtr->CancelTransaction();
				SendErrorMessage(0, QStringLiteral("The contracts could not be indexed: %1").arg(error.text()));

				return false;
			}
		}

		if (rowCount < s_pageSize){
			break;
		}
	}

	if (!m_databaseEngineCompPtr->FinishTransaction()){
		return false;
	}

	SendInfoMessage(0, QStringLiteral("Indexed the permissions and the parties of %1 stored contracts").arg(contractCount));

	return true;
}


bool CContractDbDelegateComp::EnsureAudienceTable()
{
	const bool autoCreateTable = m_autoCreateTableAttrPtr.IsValid() ? *m_autoCreateTableAttrPtr : false;
	if (!autoCreateTable || !m_databaseEngineCompPtr.IsValid()){
		return true;
	}

	for (const QString& statement : CContractAudienceComp::GetTableStatements(QString::fromUtf8(*m_audienceTableNameAttrPtr), m_databaseEngineCompPtr->GetDatabaseDriverId())){
		QSqlError error;
		m_databaseEngineCompPtr->ExecSqlQuery(statement.toUtf8(), &error);
		if (error.type() != QSqlError::NoError){
			SendErrorMessage(0, QStringLiteral("The table of the users of the contracts could not be made: %1").arg(error.text()));

			return false;
		}
	}

	return true;
}


} // namespace imtauthdb

