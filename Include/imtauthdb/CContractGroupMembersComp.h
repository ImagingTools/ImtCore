// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IContractGroupMembers.h>
#include <imtdb/IDatabaseEngine.h>


namespace imtauthdb
{


/**
	The users of the groups of the internal contracts, read from the tables of the users, the memberships and the
	answers with a fixed number of queries: a group can have tens of thousands of users, so none of them is read alone.
	The users, the memberships and the answers must be in the same database.
*/
class CContractGroupMembersComp:
			public ilog::CLoggerComponentBase,
			virtual public imtauth::IContractGroupMembers
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CContractGroupMembersComp);
		I_REGISTER_INTERFACE(imtauth::IContractGroupMembers);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database of the users, the memberships and the answers", true, "DatabaseEngine");
		I_ASSIGN(m_usersTableNameAttrPtr, "UsersTableName", "Table of the users", true, "Users");
		I_ASSIGN(m_membershipsTableNameAttrPtr, "MembershipsTableName", "Table of the memberships", true, "TenantMemberships");
		I_ASSIGN(m_acceptancesTableNameAttrPtr, "AcceptancesTableName", "Table of the answers of the users", true, "ContractMemberAcceptances");
	I_END_COMPONENT;

	// reimplemented (imtauth::IContractGroupMembers)
	virtual bool ListMembers(const imtauth::ContractGroupMemberListRequest& request, imtauth::ContractGroupMemberPage& page) const override;
	virtual bool GetMembers(const imtauth::ContractGroupMemberScope& scope, imtauth::ContractGroupMemberEntries& members) const override;
	virtual bool FilterMembers(const imtauth::ContractGroupMemberScope& scope, const QByteArrayList& userIds, QByteArrayList& memberIds) const override;
	virtual bool GetUnansweredMemberIds(
				const imtauth::ContractGroupMemberScope& scope,
				const QByteArray& afterUserId,
				int count,
				QByteArrayList& userIds) const override;

private:
	/**
		The rows of the users of the groups: "UserId", "UserName", "Groups" (the JSON array of the document), "Answer",
		"AnsweredAt" and "SortKey". Empty when the scope selects nobody.
		\param userIdsPtr	[optional] Only these users.
	*/
	QString CreateMemberRows(const imtauth::ContractGroupMemberScope& scope, const QByteArrayList* userIdsPtr = nullptr) const;
	bool ReadEntries(const QString& query, imtauth::ContractGroupMemberEntries& entries) const;
	bool SelectIds(const QString& query, QByteArrayList& ids) const;
	QString Table(const QByteArray& tableName) const;
	bool IsPostgres() const;

	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_ATTR(QByteArray, m_usersTableNameAttrPtr);
	I_ATTR(QByteArray, m_membershipsTableNameAttrPtr);
	I_ATTR(QByteArray, m_acceptancesTableNameAttrPtr);
};


} // namespace imtauthdb


