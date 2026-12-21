// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QDateTime>
#include <QtCore/QList>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	A contract a user proposes to an organization. The organization accepts it by a draft of a contract with people,
	the user in its list of users, or declines it; the user may take it back while it is pending.
*/
struct UserContractProposal
{
	enum Status
	{
		S_PENDING = 0,
		S_ACCEPTED = 1,
		S_DECLINED = 2,
		S_WITHDRAWN = 3
	};

	QByteArray proposalId;
	QByteArray productId;
	QByteArray tenantId;
	QString tenantName;
	QByteArray userId;
	QString userName;
	QString name;
	/// Read with one proposal only: a list leaves it empty
	QString terms;
	QString message;
	Status status = S_PENDING;
	/// The draft of an accepted proposal
	QByteArray contractId;
	/// Why the organization declined it
	QString reason;
	QDateTime createdAt;
	QDateTime respondedAt;
	QByteArray respondedByUserId;
};


struct UserContractProposalListRequest
{
	/// The proposals the organization got, or the ones the user sent: one of both
	QByteArray tenantId;
	QByteArray userId;
	/// The proposals of the product; all of them when empty
	QByteArray productId;
	bool isPendingOnly = false;
	/// A part of the name of the proposal or of the other side, case ignored
	QString text;
	int offset = 0;
	/// -1 for all to the end, 0 for the count only
	int count = 50;
};


struct UserContractProposalPage
{
	QList<UserContractProposal> proposals;
	/// The proposals the request selects, of every portion
	int totalCount = 0;
};


/**
	The contracts the users propose to the organizations.
	The lists are read from the indexes of the organization and of the user, a portion at a time, without the terms.
*/
class IUserContractProposals: virtual public istd::IPolymorphic
{
public:
	/**
		Store a pending proposal; its ID, creation time and status are given.
		\return False if the proposal could not be stored.
	*/
	virtual bool AddProposal(UserContractProposal& proposal) = 0;

	/**
		One proposal with its terms.
		\return False if the storage could not be read; a proposal not found leaves \c isFound false.
	*/
	virtual bool GetProposal(const QByteArray& proposalId, UserContractProposal& proposal, bool& isFound) const = 0;

	/**
		Close a pending proposal.
		\param contractId	The draft of an accepted proposal.
		\param reason		Why it was declined.
		\param isClosed		False when the proposal was not pending any more: nothing is changed.
		\return False if the storage could not be changed.
	*/
	virtual bool CloseProposal(
				const QByteArray& proposalId,
				UserContractProposal::Status status,
				const QByteArray& contractId,
				const QString& reason,
				const QByteArray& respondedByUserId,
				bool& isClosed) = 0;

	/**
		The pending proposals the user sent.
	*/
	virtual bool CountPendingProposals(const QByteArray& userId, int& count) const = 0;

	/**
		The pending ones first, then the newer ones.
	*/
	virtual bool ListProposals(const UserContractProposalListRequest& request, UserContractProposalPage& page) const = 0;
};


} // namespace imtauth


