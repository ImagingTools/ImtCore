// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CUserActionDatabaseDelegateComp.h>


// ACF includes
#include <iprm/TParamsPtr.h>
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtauth/IUserGroupFilter.h>
#include <imtbase/imtbase.h>


namespace imtauthdb
{

namespace
{

QString GetSqlResourcePath(const imtdb::IDatabaseEngine& databaseEngine, const QString& fileName)
{
	const QByteArray databaseDriverId = databaseEngine.GetDatabaseDriverId();
	const bool isSqlite = databaseDriverId.compare(QByteArrayLiteral("QSQLITE"), Qt::CaseInsensitive) == 0;
	const QString prefix = isSqlite ? QStringLiteral(":/SQL/SQLite/") : QStringLiteral(":/SQL/Postgres/");
	return prefix + fileName;
}

} // namespace


// protected methods

// reimplemented (imtdb::CSqlDatabaseDocumentDelegateComp)

bool CUserActionDatabaseDelegateComp::CreateCustomFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const
{
	if (imtbase::HasParameterOfAnotherType<imtauth::IUserGroupFilter>(filterParams, QByteArrayLiteral("GroupFilter"))){
		return false;
	}

	const iprm::IParamsSet::Ids paramIds = filterParams.GetParamIds();
	if (paramIds.contains("UserActionScope")){
		const iprm::TParamsPtr<iprm::ITextParam> scopePtr(&filterParams, "UserActionScope", false);
		if (!scopePtr.IsValid() || scopePtr->GetText().isEmpty()){
			conditions << QStringLiteral("1 = 0");
			return true;
		}

		// Legacy rows without trusted scope are not silently assigned to an organization or personal space.
		conditions << QStringLiteral(R"(root."DataMetaInfo"->>'scope' = '%1')").arg(SqlEncode(scopePtr->GetText()));
	}

	if (paramIds.contains("GroupFilter")){
		const iprm::TParamsPtr<imtauth::IUserGroupFilter> filterPtr(&filterParams, "GroupFilter", false);
		if (!filterPtr.IsValid() || filterPtr->GetUserId().isEmpty()){
			return false;
		}

		const QString actor = QStringLiteral(R"(root."DataMetaInfo"->>'userId' = '%1')")
					.arg(SqlEncode(QString::fromUtf8(filterPtr->GetUserId())));
		const QByteArrayList groupIds = filterPtr->GetGroupIds();
		if (groupIds.isEmpty() || !TableExists(QByteArrayLiteral("Users"))){
			conditions << actor;
		}
		else{
			QStringList quotedIds;
			for (const QByteArray& groupId : groupIds){
				quotedIds << QStringLiteral("'%1'").arg(SqlEncode(QString::fromUtf8(groupId)));
			}

			const QString groupCondition = IsSQLite()
						? QStringLiteral(R"(EXISTS (SELECT 1 FROM json_each(users."Document", '$.Groups') WHERE value IN (%1)))").arg(quotedIds.join(','))
						: QStringLiteral(R"(users."Document"->'Groups' ?| ARRAY[%1])").arg(quotedIds.join(','));
			conditions << QStringLiteral("(%1 OR %2)").arg(actor, groupCondition);
		}
	}

	return true;
}


QByteArray CUserActionDatabaseDelegateComp::CreateJoinTablesQuery() const
{
	if (!TableExists(QByteArrayLiteral("Users"))){
		return QByteArray();
	}

	return QByteArray(R"(
			LEFT JOIN "Users" AS users
				ON (
					CAST(users."DocumentId" AS TEXT) = root."DataMetaInfo"->>'userId'
					AND users."State" = 'Active'
				)
	)");
}


} // namespace imtauthdb

