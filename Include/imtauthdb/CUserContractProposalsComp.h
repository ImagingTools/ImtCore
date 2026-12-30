// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IUserContractProposals.h>
#include <imtdb/IDatabaseEngine.h>


namespace imtauthdb
{


/**
	The contracts the users propose, in a table of the database of the users and the organizations: the lists join
	their names in one query. The component creates its table.
*/
class CUserContractProposalsComp:
			public ilog::CLoggerComponentBase,
			virtual public imtauth::IUserContractProposals
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CUserContractProposalsComp);
		I_REGISTER_INTERFACE(imtauth::IUserContractProposals);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database of the users and the organizations", true, "DatabaseEngine");
		I_ASSIGN(m_proposalsTableNameAttrPtr, "ProposalsTableName", "Table of the proposals", true, "UserContractProposals");
		I_ASSIGN(m_usersTableNameAttrPtr, "UsersTableName", "Table of the users", true, "Users");
		I_ASSIGN(m_tenantsTableNameAttrPtr, "TenantsTableName", "Table of the organizations", true, "Tenants");
	I_END_COMPONENT;

	/**
		The statements that create the table and its indexes, for a database of this driver.
	*/
	static QStringList GetTableStatements(const QString& proposalsTableName, const QByteArray& driverId);

	// reimplemented (imtauth::IUserContractProposals)
	virtual bool AddProposal(imtauth::UserContractProposal& proposal) override;
	virtual bool GetProposal(const QByteArray& proposalId, imtauth::UserContractProposal& proposal, bool& isFound) const override;
	virtual bool CloseProposal(
				const QByteArray& proposalId,
				imtauth::UserContractProposal::Status status,
				const QByteArray& contractId,
				const QString& reason,
				const QByteArray& respondedByUserId,
				bool& isClosed) override;
	virtual bool CountPendingProposals(const QByteArray& userId, int& count) const override;
	virtual bool ListProposals(const imtauth::UserContractProposalListRequest& request, imtauth::UserContractProposalPage& page) const override;

private:
	bool EnsureTable() const;
	bool Exec(const QString& statement, int* affectedRowsPtr = nullptr) const;
	/// The columns of a proposal with the names of its user and organization; the terms only when asked
	QString CreateSelect(bool withTerms) const;
	bool IsPostgres() const;

private:
	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_ATTR(QByteArray, m_proposalsTableNameAttrPtr);
	I_ATTR(QByteArray, m_usersTableNameAttrPtr);
	I_ATTR(QByteArray, m_tenantsTableNameAttrPtr);

	mutable QMutex m_tableMutex;
	mutable bool m_isTableReady = false;
};


} // namespace imtauthdb


