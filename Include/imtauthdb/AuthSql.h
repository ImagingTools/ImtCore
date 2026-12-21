// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/ContractState.h>
#include <imtdb/imtsql.h>


/**
	Pieces of the SQL of the tables of the users and the contracts, in PostgreSQL and SQLite.
*/
namespace imtauthdb::authsql
{


/**
	The name of a user as the lists of users show it, read from its current row: the name of an active user, the ID of
	a user without a name or of a removed one. The alias names the row of the table of the users; without one the columns
	are named alone, as in the index on the table.
*/
inline QString UserName(const QString& alias, bool isPostgres)
{
	const QString prefix = alias.isEmpty() ? QString() : alias + QStringLiteral(".");
	const QString userId = imtdb::sql::AsText(prefix + QStringLiteral(R"("DocumentId")"), isPostgres);

	return QStringLiteral(R"(CASE WHEN %1"State" = 'Active' THEN COALESCE(NULLIF(%1"Name", ''), %2) ELSE %2 END)").arg(prefix, userId);
}


/**
	The key a list of users is sorted by. The table of the users keeps an index on it for its current rows, active or
	removed (CUserDatabaseDelegateComp): a list sorted so reads its portion along the index instead of sorting every row.
*/
inline QString UserNameKey(const QString& alias, bool isPostgres)
{
	return imtdb::sql::NameSortKey(UserName(alias, isPostgres), isPostgres);
}


/**
	The state of a contract at a time, from the columns of the table of the contracts: the stored state is the one of
	its last change, the schedule saved with it tells what its dates made of it since. A row without a schedule keeps
	its stored state.
	\param alias		The table with its dot, e.g. "contract.", or empty.
	\param timeLiteral	The time as imtdb::sql::TimeLiteral gives it.
*/
inline QString ContractStateAt(const QString& alias, const QString& timeLiteral)
{
	const QString signedState = QString::number(int(imtauth::CS_SIGNED));
	const QString activeState = QString::number(int(imtauth::CS_ACTIVE));

	return QStringLiteral(
				R"((CASE WHEN %1"State" NOT IN (%2, %3) THEN %1"State" )"
				R"(WHEN %1"EndsAt" IS NOT NULL AND %1"EndsAt" <= %4 THEN %1"EndState" )"
				R"(WHEN %1"StartsAt" IS NULL THEN %1"State" WHEN %1"StartsAt" > %4 THEN %2 ELSE %3 END))")
				.arg(alias, signedState, activeState, timeLiteral);
}


/// The states of the list, for an IN condition
inline QString StateList(std::initializer_list<imtauth::ContractState> states)
{
	QStringList values;
	for (imtauth::ContractState state : states){
		values.append(QString::number(int(state)));
	}

	return values.join(QStringLiteral(", "));
}


} // namespace imtauthdb::authsql


