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
#include <imtauthdb/imtauthdb.h>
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
	columns += GetStateColumns(*contractPtr);
	columns.append(GetFrameworkColumn(contractPtr));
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
				|| imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("GrantorTenantId"))
				|| imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("AudienceTenantId"))
				|| imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("OfferingOnly"))
				|| imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("OfferingUserIds"))
				|| imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("InitiatorTenantIds"))
				|| imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("PartyTenantIds"))
				|| imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("LastNumberPrefix"))
				|| imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("EndingWithinDays"))
				|| imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("TimeChangesWithin"))
				|| imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("FrameworkIds"))
				|| imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, QByteArrayLiteral("PendingEndsOnly")))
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

	// The concluded contracts of the organization with a list of users: the list is a party with the ID of the contract
	iprm::TParamsPtr<iprm::ITextParam> audienceParamPtr(&filterParams, "AudienceTenantId", false);
	if (audienceParamPtr.IsValid()){
		const QString table = GetQuotedTableName();
		conditions.append(QStringLiteral(
					R"("InitiatorTenantId" = %1 AND %2 IN (%3) AND EXISTS (SELECT 1 FROM "%4" audience )"
					R"(WHERE audience."ContractId" = %5."Id" AND audience."TenantId" = %6 || %5."Id"))")
					.arg(
								TextLiteral(audienceParamPtr->GetText()),
								imtauthdb::ContractStateAt(QString(), TimeLiteral(QDateTime::currentDateTimeUtc())),
								imtauthdb::ContractStateList({imtauth::CS_SIGNED, imtauth::CS_ACTIVE}),
								QString::fromUtf8(*m_partiesTableNameAttrPtr),
								table,
								TextLiteral(QString::fromUtf8(imtauth::GetAudiencePartyId(QByteArray())))));
	}

	// The contracts that offer their terms to users: they need the acceptance or have a list of users
	iprm::TParamsPtr<iprm::ITextParam> offeringParamPtr(&filterParams, "OfferingOnly", false);
	if (offeringParamPtr.IsValid() && offeringParamPtr->GetText() == QStringLiteral("1")){
		const QString table = GetQuotedTableName();
		conditions.append(QStringLiteral(
					R"(("PersonalAcceptanceRequired" = 1 OR EXISTS (SELECT 1 FROM "%1" audience WHERE audience."ContractId" = %2."Id" AND audience."TenantId" = %3 || %2."Id")))")
					.arg(QString::fromUtf8(*m_partiesTableNameAttrPtr), table, TextLiteral(QString::fromUtf8(imtauth::GetAudiencePartyId(QByteArray())))));
	}

	// The lists of the IDs separated by commas: no ID selects nothing. The groups of a contract that needs the acceptance may
	// have any user, the other offering contracts concern only the users of their lists
	const QList<QPair<QByteArray, QString>> idLists = {
				{QByteArrayLiteral("OfferingUserIds"), QStringLiteral(R"(("PersonalAcceptanceRequired" = 1 OR "Id" IN (SELECT "ContractId" FROM "%1" WHERE "UserId" IN (%2) AND "RemovedAt" IS NULL)))").arg(QString::fromUtf8(*m_audienceTableNameAttrPtr))},
				{QByteArrayLiteral("InitiatorTenantIds"), QStringLiteral(R"("InitiatorTenantId" IN (%1))")},
				{QByteArrayLiteral("PartyTenantIds"), QStringLiteral(R"("Id" IN (SELECT "ContractId" FROM "%1" WHERE "TenantId" IN (%2)))").arg(QString::fromUtf8(*m_partiesTableNameAttrPtr))}};
	for (const QPair<QByteArray, QString>& idList : idLists){
		iprm::TParamsPtr<iprm::ITextParam> idsParamPtr(&filterParams, idList.first, false);
		if (!idsParamPtr.IsValid()){
			continue;
		}

		QStringList ids;
		for (const QString& id : idsParamPtr->GetText().split(QLatin1Char(','), Qt::SkipEmptyParts)){
			ids.append(TextLiteral(id.trimmed()));
		}

		conditions.append(ids.isEmpty() ? QStringLiteral("1 = 0") : idList.second.arg(ids.join(QLatin1Char(','))));
	}

	// The contract of the initiator with the highest number of the prefix: the numbers of a prefix grow in length, then
	// in text. It needs the one initiator of "InitiatorTenantIds"
	iprm::TParamsPtr<iprm::ITextParam> numberPrefixParamPtr(&filterParams, "LastNumberPrefix", false);
	if (numberPrefixParamPtr.IsValid()){
		iprm::TParamsPtr<iprm::ITextParam> initiatorParamPtr(&filterParams, "InitiatorTenantIds", false);
		const QString initiatorId = initiatorParamPtr.IsValid() ? initiatorParamPtr->GetText().trimmed() : QString();
		if (initiatorId.isEmpty() || initiatorId.contains(QLatin1Char(','))){
			return false;
		}

		const QString prefix = numberPrefixParamPtr->GetText();
		conditions.append(QStringLiteral(
					R"("Id" IN (SELECT last."Id" FROM %1 last WHERE last."InitiatorTenantId" = %2 AND substr(last."Number", 1, %3) = %4 )"
					R"(ORDER BY LENGTH(last."Number") DESC, last."Number" DESC LIMIT 1))")
					.arg(GetQuotedTableName(), TextLiteral(initiatorId), QString::number(prefix.size()), TextLiteral(prefix)));
	}

	// The contracts in force whose end or renewal can come within the days: the ones that end in them and the renewing
	// ones, whose period moves with the time. A row saved before the flag of the renewal may renew
	iprm::TParamsPtr<iprm::ITextParam> endingParamPtr(&filterParams, "EndingWithinDays", false);
	if (endingParamPtr.IsValid()){
		const QDateTime now = QDateTime::currentDateTimeUtc();
		conditions.append(QStringLiteral(R"((%1 = %2 AND (COALESCE("Renewing", 1) = 1 OR ("EndsAt" IS NOT NULL AND "EndsAt" <= %3))))")
					.arg(imtauthdb::ContractStateAt(QString(), TimeLiteral(now)),
								QString::number(int(imtauth::CS_ACTIVE)),
								TimeLiteral(now.addDays(qMax(0, endingParamPtr->GetText().toInt())))));
	}

	// The contracts that started or ended, or whose permissions did, after the first time and not later than the second
	iprm::TParamsPtr<iprm::ITextParam> timeChangesParamPtr(&filterParams, "TimeChangesWithin", false);
	if (timeChangesParamPtr.IsValid()){
		const QStringList times = timeChangesParamPtr->GetText().split(QLatin1Char('/'));
		const QDateTime from = QDateTime::fromString(times.value(0), Qt::ISODateWithMs);
		const QDateTime to = QDateTime::fromString(times.value(1), Qt::ISODateWithMs);
		if (!from.isValid() || !to.isValid()){
			return false;
		}

		const QString within = QStringLiteral(R"(("%3" > %1 AND "%3" <= %2))").arg(TimeLiteral(from), TimeLiteral(to));
		conditions.append(QStringLiteral(R"("Id" IN (SELECT "Id" FROM %1 WHERE %2 UNION SELECT "Id" FROM %1 WHERE %3 )"
					R"(UNION SELECT "ContractId" FROM "%4" WHERE %5 UNION SELECT "ContractId" FROM "%4" WHERE %6))")
					.arg(GetQuotedTableName(), within.arg(QStringLiteral("StartsAt")), within.arg(QStringLiteral("EndsAt")),
								QString::fromUtf8(*m_allocationsTableNameAttrPtr), within.arg(QStringLiteral("ValidFrom")), within.arg(QStringLiteral("ValidUntil"))));
	}

	// The contracts concluded under one of the framework contracts, given by their IDs separated by commas
	iprm::TParamsPtr<iprm::ITextParam> frameworksParamPtr(&filterParams, "FrameworkIds", false);
	if (frameworksParamPtr.IsValid()){
		QStringList frameworkIds;
		for (const QString& frameworkId : frameworksParamPtr->GetText().split(QLatin1Char(','), Qt::SkipEmptyParts)){
			frameworkIds.append(TextLiteral(frameworkId.trimmed()));
		}

		conditions.append(frameworkIds.isEmpty() ? QStringLiteral("1 = 0") : QStringLiteral(R"("FrameworkId" IN (%1))").arg(frameworkIds.join(QLatin1Char(','))));
	}

	// The contracts with an end that the contracts under them do not have yet
	iprm::TParamsPtr<iprm::ITextParam> pendingEndsParamPtr(&filterParams, "PendingEndsOnly", false);
	if (pendingEndsParamPtr.IsValid() && pendingEndsParamPtr->GetText() == QStringLiteral("1")){
		conditions.append(QStringLiteral(R"("PendingEnds" = 1)"));
	}

	// The contracts that asked their users for the acceptance and have ended by now: their offers are withdrawn
	iprm::TParamsPtr<iprm::ITextParam> endedParamPtr(&filterParams, "EndedOffersOnly", false);
	if (endedParamPtr.IsValid() && endedParamPtr->GetText() == QStringLiteral("1")){
		conditions.append(QStringLiteral(R"(("PersonalAcceptanceRequired" = 1 AND %1 IN (%2)))")
					.arg(imtauthdb::ContractStateAt(QString(), TimeLiteral(QDateTime::currentDateTimeUtc())),
								imtauthdb::ContractStateList({imtauth::CS_SUPERSEDED, imtauth::CS_EXPIRED, imtauth::CS_TERMINATED, imtauth::CS_CANCELLED})));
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

	return EnsureIndexes() && EnsureAudienceTable() && EnsureStateColumns();
}


// private methods

CContractDbDelegateComp::Columns CContractDbDelegateComp::GetStateColumns(const imtauth::IContractInfo& contract) const
{
	const QDateTime now = QDateTime::currentDateTimeUtc();
	const imtauth::ContractStateSchedule schedule = imtauth::GetContractStateSchedule(contract, now);

	return {
		{QStringLiteral("State"), NumberLiteral(int(imtauth::ComputeContractState(contract, now).state))},
		{QStringLiteral("StartsAt"), TimeLiteral(schedule.startsAt)},
		{QStringLiteral("EndsAt"), TimeLiteral(schedule.endsAt)},
		{QStringLiteral("EndState"), NumberLiteral(int(schedule.endState))},
		{QStringLiteral("Renewing"), NumberLiteral(imtauth::IsContractRenewing(contract) ? 1 : 0)},
		// NULL in a contract stored before the column: nothing waits there
		{QStringLiteral("PendingEnds"), NumberLiteral(contract.GetPendingEndTenantIds().isEmpty() ? 0 : 1)},
		// Only a contract with groups or a list of users asks its users: the flag of another one selects nothing
		{QStringLiteral("PersonalAcceptanceRequired"), NumberLiteral((imtauth::IsInternalContract(contract) && contract.IsPersonalAcceptanceRequired()) ? 1 : 0)}};
}


QPair<QString, QString> CContractDbDelegateComp::GetFrameworkColumn(const imtauth::IContractInfo* contractPtr) const
{
	// Never NULL: that marks a contract stored before the column
	return {QStringLiteral("FrameworkId"), TextLiteral(contractPtr != nullptr ? QString::fromUtf8(imtauth::GetFrameworkId(*contractPtr)) : QString())};
}


bool CContractDbDelegateComp::EnsureStateColumns()
{
	const bool autoCreateTable = m_autoCreateTableAttrPtr.IsValid() ? *m_autoCreateTableAttrPtr : false;
	if (!autoCreateTable || !m_databaseEngineCompPtr.IsValid()){
		return true;
	}

	const QString table = GetQuotedTableName();
	const QString timeType = (m_databaseEngineCompPtr->GetDatabaseDriverId() == QByteArrayLiteral("QSQLITE")) ? QStringLiteral("TEXT") : QStringLiteral("TIMESTAMP");
	const bool isAdded = imtdb::AddColumnIfMissing(*m_databaseEngineCompPtr, table, QStringLiteral("StartsAt"), timeType)
				&& imtdb::AddColumnIfMissing(*m_databaseEngineCompPtr, table, QStringLiteral("EndsAt"), timeType)
				&& imtdb::AddColumnIfMissing(*m_databaseEngineCompPtr, table, QStringLiteral("EndState"), QStringLiteral("INTEGER"))
				&& imtdb::AddColumnIfMissing(*m_databaseEngineCompPtr, table, QStringLiteral("Renewing"), QStringLiteral("INTEGER"))
				&& imtdb::AddColumnIfMissing(*m_databaseEngineCompPtr, table, QStringLiteral("PersonalAcceptanceRequired"), QStringLiteral("INTEGER"))
				&& imtdb::AddColumnIfMissing(*m_databaseEngineCompPtr, table, QStringLiteral("FrameworkId"), QStringLiteral("TEXT"))
				&& imtdb::AddColumnIfMissing(*m_databaseEngineCompPtr, table, QStringLiteral("PendingEnds"), QStringLiteral("INTEGER"));
	if (!isAdded){
		SendErrorMessage(0, QStringLiteral("The columns of the schedule of the contracts could not be added"));

		return false;
	}

	// The last number of an initiator is read from the end of the first index: a new number must not read every contract.
	// A list is read along the second in the order of the last change, up to its portion. The others find what starts and ends now
	const QString allocationsTable = QString::fromUtf8(*m_allocationsTableNameAttrPtr);
	const QStringList indexes = {
				QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "IdxTenantContractsInitiatorNumber" ON %1 ("InitiatorTenantId", (LENGTH("Number")), "Number"))").arg(table),
				QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "IdxTenantContractsProductUpdatedAt" ON %1 ("ProductId", "UpdatedAt", "Id"))").arg(table),
				QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "IdxTenantContractsStartsAt" ON %1 ("StartsAt"))").arg(table),
				QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "IdxTenantContractsEndsAt" ON %1 ("EndsAt"))").arg(table),
				// The contracts under a framework are read in portions by their IDs
				QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "IdxTenantContractsFrameworkIdId" ON %1 ("FrameworkId", "Id"))").arg(table),
				QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "IdxTenantContractsPendingEnds" ON %1 ("Id") WHERE "PendingEnds" = 1)").arg(table),
				QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "IdxTenantContractAllocationsValidFrom" ON "%1" ("ValidFrom"))").arg(allocationsTable),
				QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "IdxTenantContractAllocationsValidUntil" ON "%1" ("ValidUntil"))").arg(allocationsTable)};
	for (const QString& index : indexes){
		QSqlError indexError;
		m_databaseEngineCompPtr->ExecSqlQuery(index.toUtf8(), &indexError);
		if (indexError.type() != QSqlError::NoError){
			SendErrorMessage(0, QStringLiteral("The index of the contracts could not be made: %1").arg(indexError.text()));

			return false;
		}
	}

	// A contract saved before the columns has none of them yet: every save writes them, so this runs once
	constexpr int s_pageSize = 500;
	int contractCount = 0;
	for (;;){
		QStringList statements;
		int rowCount = 0;
		{
			QSqlError error;
			QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
						QStringLiteral(R"(SELECT "Id", "Data" FROM %1 WHERE "PersonalAcceptanceRequired" IS NULL OR "Renewing" IS NULL OR "FrameworkId" IS NULL ORDER BY "Id" LIMIT %2)")
									.arg(table, QString::number(s_pageSize)).toUtf8(),
						&error);
			if (error.type() != QSqlError::NoError){
				SendErrorMessage(0, QStringLiteral("The contracts could not be read to schedule their states: %1").arg(error.text()));

				return false;
			}

			while (query.next()){
				++rowCount;
				const QByteArray contractId = query.value(0).toByteArray();
				istd::IChangeableUniquePtr objectPtr = CreateObjectFromRecord(query.record(), nullptr);
				const imtauth::IContractInfo* contractPtr = dynamic_cast<const imtauth::IContractInfo*>(objectPtr.GetPtr());

				// One that cannot be read keeps its stored state and is not read again: it needs no acceptance it could ask
				Columns columns = (contractPtr != nullptr)
							? GetStateColumns(*contractPtr)
							: Columns({{QStringLiteral("PersonalAcceptanceRequired"), NumberLiteral(0)}, {QStringLiteral("Renewing"), NumberLiteral(0)}});
				columns.append(GetFrameworkColumn(contractPtr));
				if (contractPtr == nullptr){
					SendWarningMessage(0, QStringLiteral("The contract '%1' could not be read; its state is not scheduled").arg(QString::fromUtf8(contractId)));
				}

				QStringList assignments;
				for (const QPair<QString, QString>& column : std::as_const(columns)){
					assignments.append(QStringLiteral(R"("%1" = %2)").arg(column.first, column.second));
				}

				statements.append(QStringLiteral(R"(UPDATE %1 SET %2 WHERE "Id" = %3)").arg(table, assignments.join(QStringLiteral(", ")), IdLiteral(contractId)));
				++contractCount;
			}
		}

		for (QString& statement : statements){
			QSqlError error;
			m_databaseEngineCompPtr->ExecSqlQuery(statement.replace('\b', ';').toUtf8(), &error);
			if (error.type() != QSqlError::NoError){
				SendErrorMessage(0, QStringLiteral("The state of a contract could not be scheduled: %1").arg(error.text()));

				return false;
			}
		}

		if (rowCount < s_pageSize){
			break;
		}
	}

	if (contractCount > 0){
		SendInfoMessage(0, QStringLiteral("Scheduled the states of %1 stored contracts").arg(contractCount));
	}

	return true;
}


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
	const QString stateNow = imtauthdb::ContractStateAt(QString(), TimeLiteral(QDateTime::currentDateTimeUtc()));
	const QString concludedStates = imtauthdb::ContractStateList({imtauth::CS_SIGNED, imtauth::CS_ACTIVE});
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
			visibleParts.append(QStringLiteral(R"(("InitiatorTenantId" = %1 AND %2 IN (%3) AND "Id" IN (SELECT "ContractId" FROM "%4" WHERE "TenantId" IN (%5))))")
						.arg(tenantLiteral,
									stateNow,
									concludedStates,
									partiesTableName,
									groups.join(QLatin1Char(','))));
		}
	}

	// The concluded contracts of the organization addressing the user, found by the index of the users of the lists
	iprm::TParamsPtr<iprm::ITextParam> audienceUserParamPtr(&filterParams, "ListAudienceUserId", false);
	if (audienceUserParamPtr.IsValid() && !audienceUserParamPtr->GetText().isEmpty()){
		visibleParts.append(QStringLiteral(R"(("InitiatorTenantId" = %1 AND %2 IN (%3) AND "Id" IN (SELECT "ContractId" FROM "%4" WHERE "UserId" = %5 AND "RemovedAt" IS NULL)))")
					.arg(tenantLiteral,
								stateNow,
								concludedStates,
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

		// The rights of a user are read from these rows: what the allocation gives and when, without the contract
		QDateTime validFrom;
		QDateTime validUntil;
		const bool isBound = imtauth::GetAllocationWindow(contract, allocation, validFrom, validUntil);
		QByteArrayList permissionIds = allocation.permissionIds;
		std::sort(permissionIds.begin(), permissionIds.end());

		rows << QStringLiteral("(%1, %2, %3, %4, %5, %6, %7, %8, %9)").arg(
					IdLiteral(objectId),
					IdLiteral(allocation.allocationId),
					IdLiteral(contract.GetProductId()),
					IdLiteral(allocation.grantorTenantId),
					IdLiteral(allocation.granteeTenantId),
					TextLiteral(QString::fromUtf8(permissionIds.join(','))),
					NumberLiteral(isBound ? 1 : 0),
					TimeLiteral(validFrom),
					TimeLiteral(validUntil));
	}

	if (rows.isEmpty()){
		return QString();
	}

	return QStringLiteral(R"(INSERT INTO "%1" ("ContractId", "AllocationId", "ProductId", "GrantorTenantId", "GranteeTenantId", "PermissionIds", "Bound", "ValidFrom", "ValidUntil") VALUES %2;)")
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

