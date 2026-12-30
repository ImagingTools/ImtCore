// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QDateTime>
#include <QtCore/QList>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	A connection of a user to an organization: the organization may add the user to its contracts and sees the user
	among its counterparties; the user sees the organization among its own. A connection gives no access.
*/
struct UserConnection
{
	/// How the user and the organization came to be connected
	enum Channel
	{
		/// The user asked by the connection code of the organization
		C_CODE = 0,
		/// The user asked an organization listed in the directory
		C_DIRECTORY = 1,
		/// The organization invited the user by its login or e-mail
		C_INVITATION = 2,
		/// The user accepted a contract of the organization
		C_CONTRACT = 3,
		/// The organization created the user: connected for ever
		C_CREATION = 4
	};

	QByteArray tenantId;
	QString tenantName;
	QByteArray userId;
	QString userName;
	Channel channel = C_CODE;
	QDateTime connectedAt;
};


struct UserConnectionListRequest
{
	/// The connections of the organization, or of the user: one of both
	QByteArray tenantId;
	QByteArray userId;
	/// A part of the name of the other side, case ignored
	QString text;
	int offset = 0;
	/// -1 for all to the end, 0 for the count only
	int count = 50;
};


struct UserConnectionPage
{
	QList<UserConnection> connections;
	/// The connections the request selects, of every portion
	int totalCount = 0;
};


/**
	A request to connect a user and an organization: the user asks the organization, or the organization invites the user.
	The other side answers it.
*/
struct UserConnectionRequest
{
	enum Direction
	{
		D_USER_ASKS = 0,
		D_ORGANIZATION_INVITES = 1
	};

	enum Status
	{
		S_PENDING = 0,
		S_APPROVED = 1,
		S_REJECTED = 2,
		S_CANCELED = 3
	};

	QByteArray requestId;
	QByteArray tenantId;
	QString tenantName;
	/// Empty for an invitation the login or e-mail of which no single user has: it is never answered
	QByteArray userId;
	/// The name of the user who asked; an invitation shows its identifier instead until it is accepted
	QString userName;
	/// The login or e-mail the organization invited by
	QString identifier;
	Direction direction = D_USER_ASKS;
	UserConnection::Channel channel = UserConnection::C_CODE;
	QString message;
	Status status = S_PENDING;
	QDateTime createdAt;
	QByteArray createdByUserId;
	QDateTime respondedAt;
	QByteArray respondedByUserId;
};


struct UserConnectionRequestListRequest
{
	/// The requests of the organization, or of the user: one of both
	QByteArray tenantId;
	QByteArray userId;
	/// -1 for both directions
	int direction = -1;
	/// -1 for every status
	int status = UserConnectionRequest::S_PENDING;
	/// A part of the name of the other side or of the identifier of an invitation, case ignored
	QString text;
	int offset = 0;
	/// -1 for all to the end, 0 for the count only
	int count = 50;
};


struct UserConnectionRequestPage
{
	QList<UserConnectionRequest> requests;
	int totalCount = 0;
};


/**
	The connections of the users to the organizations and the requests to make them.
	The users an organization created are connected to it for ever, by the binding of their creator: they are listed
	among the connections, are never removed and are not stored again.
	The lists are read from the indexes of the organization and of the user, a portion at a time: their cost depends on
	the connections of the one side, not on the number of users.
*/
class IUserTenantConnections: virtual public istd::IPolymorphic
{
public:
	/**
		Store a pending request; its ID, creation time and status are given.
		\param isDuplicate	Set when the same pending request exists already: nothing is stored.
		\return False if the request could not be stored.
	*/
	virtual bool AddRequest(UserConnectionRequest& request, bool& isDuplicate) = 0;

	/**
		\return False if the storage could not be read; a request not found leaves \c isFound false.
	*/
	virtual bool GetRequest(const QByteArray& requestId, UserConnectionRequest& request, bool& isFound) const = 0;

	/**
		Close a pending request; an approved one connects its user and organization in the same transaction.
		\param isClosed	False when the request was not pending any more: nothing is changed.
		\return False if the storage could not be changed.
	*/
	virtual bool CloseRequest(
				const QByteArray& requestId,
				UserConnectionRequest::Status status,
				const QByteArray& respondedByUserId,
				bool& isClosed) = 0;

	/**
		The pending requests the user asked (D_USER_ASKS) or the organization sent (D_ORGANIZATION_INVITES).
	*/
	virtual bool CountPendingRequests(const QByteArray& tenantId, const QByteArray& userId, UserConnectionRequest::Direction direction, int& count) const = 0;

	virtual bool ListRequests(const UserConnectionRequestListRequest& request, UserConnectionRequestPage& page) const = 0;

	/**
		Connect a user to an organization; a connection that exists is kept as it is.
		\param isNew	Set when the connection was made now.
	*/
	virtual bool Connect(const QByteArray& tenantId, const QByteArray& userId, UserConnection::Channel channel, const QByteArray& connectedByUserId, bool& isNew) = 0;

	/**
		Remove a stored connection; the connection to the creator is not removed.
		\param isRemoved	Set when a connection was removed.
	*/
	virtual bool Disconnect(const QByteArray& tenantId, const QByteArray& userId, bool& isRemoved) = 0;

	/**
		\param channel	The channel of the connection found; C_CREATION for the creator.
	*/
	virtual bool FindConnection(const QByteArray& tenantId, const QByteArray& userId, bool& isConnected, UserConnection::Channel& channel) const = 0;

	virtual bool ListConnections(const UserConnectionListRequest& request, UserConnectionPage& page) const = 0;

	/**
		The active user that has this login, or this e-mail alone.
		\param userId	Empty when no single user has it.
	*/
	virtual bool FindUser(const QString& identifier, QByteArray& userId) const = 0;
};


} // namespace imtauth


