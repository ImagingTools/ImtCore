// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QMutex>
#include <QtCore/QSet>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IContractAudience.h>
#include <imtdb/IDatabaseEngine.h>


namespace imtauthdb
{


/**
	The users the contracts with people address, in their own table: a list can have tens of thousands of users, so it
	is added to with one statement per portion, read a page at a time and counted by the database. The users, the
	memberships, the bindings of the creators and the answers must be in the same database.
	The table is made when it is first used.
*/
class CContractAudienceComp:
			public ilog::CLoggerComponentBase,
			virtual public imtauth::IContractAudience
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CContractAudienceComp);
		I_REGISTER_INTERFACE(imtauth::IContractAudience);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database of the lists, the users, the memberships and the answers", true, "DatabaseEngine");
		I_ASSIGN(m_audienceTableNameAttrPtr, "AudienceTableName", "Table of the users the contracts address", true, "ContractAudience");
		I_ASSIGN(m_acceptancesTableNameAttrPtr, "AcceptancesTableName", "Table of the answers of the users", true, "ContractMemberAcceptances");
		I_ASSIGN(m_usersTableNameAttrPtr, "UsersTableName", "Table of the users", true, "Users");
		I_ASSIGN(m_membershipsTableNameAttrPtr, "MembershipsTableName", "Table of the memberships", true, "TenantMemberships");
		I_ASSIGN(m_tenantsTableNameAttrPtr, "TenantsTableName", "Table of the organizations: their owners", true, "Tenants");
		I_ASSIGN(m_bindingsTableNameAttrPtr, "BindingsTableName", "Table of the tenant bindings, holding the organization that created a user", true, "TenantEntityBindings");
		I_ASSIGN(m_creatorBindingEntityTypeAttrPtr, "CreatorBindingEntityType", "Entity type of the bindings of the creating organization, as the users delegate writes them", true, "CreatedUsers");
		I_ASSIGN(m_connectionsTableNameAttrPtr, "ConnectionsTableName", "Table of the users connected to the organizations, as CUserTenantConnectionsComp keeps them", true, "UserTenantConnections");
		I_ASSIGN(m_revisionsTableNameAttrPtr, "RevisionsTableName", "Table of the revisions of the lists", true, "ContractAudienceRevisions");
		I_ASSIGN(m_contractsTableNameAttrPtr, "ContractsTableName", "Table of the contracts: SQLite has no migrations, so there the lists of the removed ones are removed when the lists are first used", true, "TenantContracts");
	I_END_COMPONENT;

	/**
		The statements making the table and its indexes, each run alone; they make only what is missing.
	*/
	static QStringList GetTableStatements(const QString& tableName, const QByteArray& driverId);

	/**
		The statements making the table of the revisions of the lists.
	*/
	static QStringList GetRevisionTableStatements(const QString& tableName);

	// reimplemented (imtauth::IContractAudience)
	virtual bool AddUsers(const imtauth::ContractAudienceAddRequest& request, imtauth::ContractAudienceChange& change) override;
	virtual bool RemoveUsers(const QByteArray& contractId, const QByteArrayList& userIds, imtauth::ContractAudienceChange& change) override;
	virtual bool RemoveAudience(const QByteArray& contractId) override;
	virtual bool ListAudience(const imtauth::ContractAudienceListRequest& request, imtauth::ContractAudiencePage& page) const override;
	virtual bool ListCandidates(const imtauth::ContractAudienceCandidateRequest& request, imtauth::ContractAudienceCandidatePage& page) const override;
	virtual bool GetUserAudiences(const QByteArray& userId, imtauth::UserAudienceEntries& entries) const override;
	virtual bool FindEntry(const QByteArray& contractId, const QByteArray& userId, bool& isFound, int& acceptanceRequired) const override;
	virtual bool FilterAudience(const QByteArray& contractId, const QByteArrayList& userIds, QByteArrayList& audienceUserIds) const override;
	virtual bool GetUnansweredUserIds(
				const QByteArray& contractId,
				bool isAcceptanceRequired,
				bool isAsked,
				const QByteArray& afterUserId,
				int count,
				QByteArrayList& userIds) const override;
	virtual bool FilterBoundAudience(
				const QByteArray& contractId,
				bool isAcceptanceRequired,
				const QByteArrayList& userIds,
				QByteArrayList& boundUserIds) const override;
	virtual bool GetAudienceRevisions(const QByteArrayList& contractIds, QHash<QByteArray, qint64>& revisions) const override;
	virtual bool TouchAudience(const QByteArray& contractId) override;

private:
	/**
		The statement making the revision of the list of the contract grow.
	*/
	QString CreateRevisionStatement(const QByteArray& contractId) const;
	bool EnsureTable() const;

	/**
		Remove the lists whose contract is gone: the drafts removed before RemoveAudience left them.
	*/
	bool RemoveOrphanedAudiences() const;

	/**
		The users of \c userIds the organization can add: active users that are its members, its owner or created by it.
	*/
	bool SelectEligible(const QByteArray& tenantId, const QByteArrayList& userIds, QSet<QByteArray>& eligibleIds) const;

	/**
		The active users with these logins or e-mail addresses, by the identifier.
	*/
	bool ResolveIdentifiers(const QStringList& identifiers, QHash<QString, QByteArray>& userIds) const;

	/**
		The rows (UserId, IsMember) of the users the organization can add, active or not; UserId has the type of the users' key.
		With \a userIdsPtr only the rows of these users.
	*/
	QString CreateEligibleQuery(const QByteArray& tenantId, const QByteArrayList* userIdsPtr = nullptr) const;
	/**
		Whether the user of the row u is a member of the organization: an active membership or its ownership.
		\a memberJoin is the join of the memberships the condition reads, empty when the organization can have none.
	*/
	QString CreateMemberCondition(const QByteArray& tenantId, QString& memberJoin) const;

	bool SelectIds(const QString& query, QSet<QByteArray>& ids) const;
	bool Exec(const QString& statement, int* affectedRowsPtr = nullptr) const;
	void RefreshStatistics(int addedCount) const;

	bool IsPostgres() const;

private:
	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_ATTR(QByteArray, m_audienceTableNameAttrPtr);
	I_ATTR(QByteArray, m_acceptancesTableNameAttrPtr);
	I_ATTR(QByteArray, m_usersTableNameAttrPtr);
	I_ATTR(QByteArray, m_membershipsTableNameAttrPtr);
	I_ATTR(QByteArray, m_tenantsTableNameAttrPtr);
	I_ATTR(QByteArray, m_bindingsTableNameAttrPtr);
	I_ATTR(QByteArray, m_creatorBindingEntityTypeAttrPtr);
	I_ATTR(QByteArray, m_connectionsTableNameAttrPtr);
	I_ATTR(QByteArray, m_revisionsTableNameAttrPtr);
	I_ATTR(QByteArray, m_contractsTableNameAttrPtr);

	mutable QMutex m_tableMutex;
	mutable bool m_isTableReady = false;
	/// One change of the lists at a time: the check of the users already listed and the insert are one step
	QMutex m_changeMutex;
};


} // namespace imtauthdb


