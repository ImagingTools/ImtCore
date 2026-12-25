// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CUserConnectionControllerTest.h"


// Qt includes
#include <QtCore/QMap>
#include <QtCore/QUuid>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CTenantDirectoryProfile.h>
#include <imtauth/CTenantInfo.h>
#include <imtauth/CTenantMembership.h>
#include <imtauth/CUserInfo.h>
#include <imtauthgql/CUserConnectionControllerComp.h>
#include <imtauthgql/TenantAccess.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/UserConnections.h>


namespace
{


namespace sdlauth = sdl::V1_0::imtauth;


/// Alpha, owned by Olga, and Beta, owned by Fedor
class CTestTenantManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestTenantManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantManager);
	I_END_COMPONENT;

	QMap<QByteArray, QByteArray> m_owners = {{"alpha", "olga"}, {"beta", "fedor"}};

	virtual QByteArrayList GetTenantIds() const override { return m_owners.keys(); }
	virtual imtauth::ITenantInfoUniquePtr GetTenant(const QByteArray& tenantId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		if (!m_owners.contains(tenantId)){
			return imtauth::ITenantInfoUniquePtr();
		}

		imtauth::ITenantInfoUniquePtr tenantPtr(new imtauth::CIdentifiableTenantInfo);
		tenantPtr->SetTenantId(tenantId);
		tenantPtr->SetOwnerId(m_owners.value(tenantId));
		tenantPtr->SetCreatorId(m_owners.value(tenantId));
		tenantPtr->SetActive(true);

		return tenantPtr;
	}
	virtual QByteArrayList GetOwnedOrCreatedTenantIds(const QByteArray& /*userId*/, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return {};
	}
	virtual QByteArrayList GetChildTenantIds(const QByteArray& /*tenantId*/, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return {};
	}
	virtual QByteArrayList FindTenantIdsByName(const QString& /*tenantName*/) const override { return {}; }
	virtual QByteArrayList GetTenantPermissions(const QByteArray& /*tenantId*/) const override { return {}; }
	virtual QByteArray CreateTenant(
				const QString& /*tenantName*/,
				const QString& /*description*/ = QString(),
				const QByteArray& /*ownerId*/ = QByteArray(),
				const QByteArray& /*creatorId*/ = QByteArray(),
				const QByteArray& /*parentTenantId*/ = QByteArray()) override { return {}; }
	virtual QByteArray CreatePartnerTenant(
				const QByteArray& /*tenantId*/,
				const QString& /*tenantName*/,
				const QString& /*description*/,
				const QByteArray& /*ownerId*/,
				const QByteArray& /*creatorTenantId*/,
				const QByteArrayList& /*permissions*/) override { return QByteArray(); }
	virtual bool RemoveTenant(const QByteArray& /*tenantId*/) override { return false; }
	virtual bool UpdateTenant(
				const QByteArray& /*tenantId*/,
				const QString& /*tenantName*/,
				const QString& /*description*/,
				const QByteArray& /*ownerId*/ = QByteArray(),
				bool /*updateOwner*/ = false) override { return false; }
	virtual bool SetTenantActive(const QByteArray& /*tenantId*/, bool /*isActive*/) override { return false; }
	virtual bool SetTenantPermissions(const QByteArray& /*tenantId*/, const QByteArrayList& /*permissions*/) override { return false; }
	virtual QByteArray GetSystemTenantId() const override { return {}; }
	virtual bool EnsureSystemTenant() override { return false; }
};


/// Anna views the connections of Alpha, Boris answers and removes them
class CTestMembershipManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantMembershipManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestMembershipManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantMembershipManager);
	I_END_COMPONENT;

	QMap<QByteArray, QByteArrayList> m_permissionsOfAlphaMembers = {
		{"anna", {imtauthgql::s_viewOrganizationConnectionsPermission}},
		{"boris", {imtauthgql::s_connectOrganizationPermission, imtauthgql::s_removeOrganizationConnectionPermission}}};

	virtual MembershipIds GetMembershipsByTenant(const QByteArray& /*tenantId*/, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return {};
	}
	virtual MembershipIds GetMembershipsByUser(const QByteArray& /*userId*/, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return {};
	}
	virtual imtauth::ITenantMembershipUniquePtr GetMembership(const QByteArray& /*membershipId*/) const override { return {}; }
	virtual imtauth::ITenantMembershipUniquePtr FindMembership(const QByteArray& userId, const QByteArray& tenantId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		if (!IsMember(userId, tenantId)){
			return {};
		}

		imtauth::ITenantMembershipUniquePtr membershipPtr(new imtauth::CIdentifiableTenantMembership);
		membershipPtr->SetUserId(userId);
		membershipPtr->SetTenantId(tenantId);
		membershipPtr->SetActive(true);
		membershipPtr->SetOrganizationPermissions(m_permissionsOfAlphaMembers.value(userId));

		return membershipPtr;
	}
	virtual QByteArray AddMembership(const QByteArray& /*userId*/, const QByteArray& /*tenantId*/) override { return {}; }
	virtual bool RemoveMembership(const QByteArray& /*membershipId*/) override { return false; }
	virtual bool UpdateMembershipOrganizationPermissions(const QByteArray& /*membershipId*/, const QByteArrayList& /*permissions*/) override { return false; }
	bool FindMemberships(const QByteArrayList& userIds, const QByteArray& tenantId, std::vector<imtauth::ITenantMembershipUniquePtr>& memberships) const override
	{
		memberships.clear();
		for (const QByteArray& userId : userIds){
			imtauth::ITenantMembershipUniquePtr membershipPtr = FindMembership(userId, tenantId);
			if (membershipPtr.IsValid()){
				memberships.push_back(std::move(membershipPtr));
			}
		}

		return true;
	}
	virtual bool IsMember(const QByteArray& userId, const QByteArray& tenantId) const override
	{
		return tenantId == "alpha" && m_permissionsOfAlphaMembers.contains(userId);
	}
};


/// The code ALPHA connects to Alpha; Beta has the code BETA, but takes no connections by code
class CTestConnectionCodesComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantConnectionRequestManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestConnectionCodesComp);
		I_REGISTER_INTERFACE(imtauth::ITenantConnectionRequestManager);
	I_END_COMPONENT;

	virtual bool AreConnectionCodesEnabled() const override { return true; }
	virtual QString GetConnectionCode(const QByteArray& /*tenantId*/) override { return {}; }
	virtual bool GetAllowConnectionsByCode(const QByteArray& tenantId) override { return tenantId == "alpha"; }
	virtual QString RegenerateConnectionCode(const QByteArray& /*tenantId*/) override { return {}; }
	virtual bool SetAllowConnectionsByCode(const QByteArray& /*tenantId*/, bool /*allow*/) override { return false; }
	virtual QByteArray FindTenantByConnectionCode(const QString& connectionCode) const override
	{
		return connectionCode == QStringLiteral("ALPHA") ? QByteArrayLiteral("alpha") : (connectionCode == QStringLiteral("BETA") ? QByteArrayLiteral("beta") : QByteArray());
	}
	virtual QByteArray CreateConnectionRequest(const QByteArray&, const QString&, const QString& = QString(), QString* = nullptr) override { return {}; }
	virtual QByteArray CreateConnectionRequestToTenant(const QByteArray&, const QByteArray&, const QString& = QString(), QString* = nullptr) override { return {}; }
	virtual QByteArray ApproveConnectionRequest(const QByteArray& /*requestId*/, const QByteArray& /*approvingTenantId*/) override { return {}; }
	virtual bool RejectConnectionRequest(const QByteArray& /*requestId*/, const QByteArray& /*tenantId*/) override { return false; }
	virtual bool CancelConnectionRequest(const QByteArray& /*requestId*/, const QByteArray& /*tenantId*/) override { return false; }
	virtual QByteArrayList GetConnectionRequestIds(const QByteArray& /*tenantId*/) const override { return {}; }
	virtual bool GetConnectionRequest(const QByteArray& /*requestId*/, imtauth::TenantConnectionRequest& /*request*/) const override { return false; }
	virtual QByteArrayList GetConnectionIds(const QByteArray& /*tenantId*/) const override { return {}; }
	virtual QByteArrayList GetConnectedTenantIds(const QByteArray& /*tenantId*/) const override { return {}; }
	virtual bool GetConnection(const QByteArray& /*connectionId*/, imtauth::TenantConnection& /*connection*/) const override { return false; }
	virtual bool RemoveConnection(const QByteArray& /*connectionId*/, const QByteArray& /*tenantId*/) override { return false; }
	virtual bool AreConnected(const QByteArray& /*tenantId*/, const QByteArray& /*otherTenantId*/) const override { return false; }
	virtual QByteArray EnsureConnection(const QByteArray& /*tenantId*/, const QByteArray& /*otherTenantId*/) override { return {}; }
};


/// Beta is listed in the directory, Alpha is not
class CTestDirectoryComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantDirectory
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestDirectoryComp);
		I_REGISTER_INTERFACE(imtauth::ITenantDirectory);
	I_END_COMPONENT;

	virtual imtauth::ITenantDirectoryProfileUniquePtr GetProfile(const QByteArray& tenantId) const override
	{
		imtauth::ITenantDirectoryProfileUniquePtr profilePtr(new imtauth::CTenantDirectoryProfile);
		profilePtr->SetTenantId(tenantId);
		profilePtr->SetListed(tenantId == "beta");

		return profilePtr;
	}
	virtual bool SetProfile(const imtauth::ITenantDirectoryProfile& /*profile*/, QString& /*errorMessage*/) override { return false; }
};


/**
	The connections and the requests in memory, as CUserTenantConnectionsComp keeps them: one pending request between a
	user and an organization, an approved one connects them, the connection to the creator stays.
*/
class CTestConnectionsComp:
			public icomp::CComponentBase,
			virtual public imtauth::IUserTenantConnections
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestConnectionsComp);
		I_REGISTER_INTERFACE(imtauth::IUserTenantConnections);
	I_END_COMPONENT;

	QList<imtauth::UserConnectionRequest> m_requests;
	/// "<tenant>|<user>" and its channel
	QMap<QString, imtauth::UserConnection::Channel> m_connections;
	/// The user of a login or an e-mail
	QMap<QString, QByteArray> m_users = {{"eva", "eva"}, {"eva@example.org", "eva"}, {"anna", "anna"}, {"kira", "kira"}};
	/// Forced counts of the pending requests, -1 to count them
	int m_pendingCount = -1;
	mutable QList<imtauth::UserConnectionListRequest> m_connectionListRequests;
	mutable QList<imtauth::UserConnectionRequestListRequest> m_requestListRequests;

	static QString Key(const QByteArray& tenantId, const QByteArray& userId)
	{
		return QString::fromUtf8(tenantId + '|' + userId);
	}

	virtual bool AddRequest(imtauth::UserConnectionRequest& request, bool& isDuplicate) override
	{
		isDuplicate = false;
		for (const imtauth::UserConnectionRequest& item : std::as_const(m_requests)){
			const bool isSame = item.tenantId == request.tenantId
						&& item.userId == request.userId
						&& (!request.userId.isEmpty() || item.identifier.toLower() == request.identifier.trimmed().toLower());
			if (isSame && item.status == imtauth::UserConnectionRequest::S_PENDING){
				isDuplicate = true;

				return true;
			}
		}

		request.requestId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
		request.status = imtauth::UserConnectionRequest::S_PENDING;
		request.createdAt = QDateTime::currentDateTimeUtc();
		m_requests.append(request);

		return true;
	}
	virtual bool GetRequest(const QByteArray& requestId, imtauth::UserConnectionRequest& request, bool& isFound) const override
	{
		isFound = false;
		for (const imtauth::UserConnectionRequest& item : m_requests){
			if (item.requestId == requestId){
				request = item;
				isFound = true;
			}
		}

		return true;
	}
	virtual bool CloseRequest(
				const QByteArray& requestId,
				imtauth::UserConnectionRequest::Status status,
				const QByteArray& respondedByUserId,
				bool& isClosed) override
	{
		isClosed = false;
		for (imtauth::UserConnectionRequest& item : m_requests){
			if (item.requestId != requestId || item.status != imtauth::UserConnectionRequest::S_PENDING){
				continue;
			}

			if (status == imtauth::UserConnectionRequest::S_APPROVED){
				if (item.userId.isEmpty()){
					return true;
				}

				if (!m_connections.contains(Key(item.tenantId, item.userId))){
					m_connections.insert(Key(item.tenantId, item.userId), item.channel);
				}
			}

			item.status = status;
			item.respondedByUserId = respondedByUserId;
			isClosed = true;
		}

		return true;
	}
	virtual bool CountPendingRequests(
				const QByteArray& tenantId,
				const QByteArray& userId,
				imtauth::UserConnectionRequest::Direction direction,
				int& count) const override
	{
		count = 0;
		for (const imtauth::UserConnectionRequest& item : m_requests){
			const bool isOfSide = tenantId.isEmpty() ? item.userId == userId : item.tenantId == tenantId;
			count += (isOfSide && item.direction == direction && item.status == imtauth::UserConnectionRequest::S_PENDING) ? 1 : 0;
		}

		if (m_pendingCount >= 0){
			count = m_pendingCount;
		}

		return true;
	}
	virtual bool ListRequests(const imtauth::UserConnectionRequestListRequest& request, imtauth::UserConnectionRequestPage& page) const override
	{
		m_requestListRequests.append(request);
		page = imtauth::UserConnectionRequestPage();
		for (imtauth::UserConnectionRequest item : m_requests){
			const bool isOfSide = request.tenantId.isEmpty() ? item.userId == request.userId : item.tenantId == request.tenantId;
			const bool isOfDirection = request.direction < 0 || int(item.direction) == request.direction;
			if (isOfSide && isOfDirection && (request.status < 0 || int(item.status) == request.status)){
				item.userName = (item.direction == imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES && item.status != imtauth::UserConnectionRequest::S_APPROVED)
							? item.identifier
							: QString::fromUtf8(item.userId);
				page.requests.append(item);
			}
		}

		page.totalCount = int(page.requests.size());

		return true;
	}
	virtual bool Connect(
				const QByteArray& tenantId,
				const QByteArray& userId,
				imtauth::UserConnection::Channel channel,
				const QByteArray& /*connectedByUserId*/,
				bool& isNew) override
	{
		isNew = !m_connections.contains(Key(tenantId, userId));
		if (isNew){
			m_connections.insert(Key(tenantId, userId), channel);
		}

		return true;
	}
	virtual bool Disconnect(const QByteArray& tenantId, const QByteArray& userId, bool& isRemoved) override
	{
		isRemoved = m_connections.value(Key(tenantId, userId), imtauth::UserConnection::C_CREATION) != imtauth::UserConnection::C_CREATION;
		if (isRemoved){
			m_connections.remove(Key(tenantId, userId));
		}

		return true;
	}
	virtual bool FindConnection(
				const QByteArray& tenantId,
				const QByteArray& userId,
				bool& isConnected,
				imtauth::UserConnection::Channel& channel) const override
	{
		isConnected = m_connections.contains(Key(tenantId, userId));
		channel = m_connections.value(Key(tenantId, userId), imtauth::UserConnection::C_CODE);

		return true;
	}
	virtual bool ListConnections(const imtauth::UserConnectionListRequest& request, imtauth::UserConnectionPage& page) const override
	{
		m_connectionListRequests.append(request);
		page = imtauth::UserConnectionPage();
		for (auto iter = m_connections.cbegin(); iter != m_connections.cend(); ++iter){
			const QStringList parts = iter.key().split(QLatin1Char('|'));
			imtauth::UserConnection connection;
			connection.tenantId = parts.value(0).toUtf8();
			connection.tenantName = parts.value(0);
			connection.userId = parts.value(1).toUtf8();
			connection.userName = parts.value(1);
			connection.channel = iter.value();
			if (request.tenantId.isEmpty() ? connection.userId == request.userId : connection.tenantId == request.tenantId){
				page.connections.append(connection);
			}
		}

		page.totalCount = int(page.connections.size());

		return true;
	}
	virtual bool FindUser(const QString& identifier, QByteArray& userId) const override
	{
		userId = m_users.value(identifier.trimmed());

		return true;
	}

	const imtauth::UserConnectionRequest* FindRequest(const QByteArray& requestId) const
	{
		for (const imtauth::UserConnectionRequest& item : m_requests){
			if (item.requestId == requestId){
				return &item;
			}
		}

		return nullptr;
	}
};


class CTestUserConnectionControllerComp: public imtauthgql::CUserConnectionControllerComp
{
public:
	using imtauthgql::CUserConnectionControllerComp::OnGetMyConnections;
	using imtauthgql::CUserConnectionControllerComp::OnGetMyConnectionRequests;
	using imtauthgql::CUserConnectionControllerComp::OnGetUserConnections;
	using imtauthgql::CUserConnectionControllerComp::OnGetUserConnectionRequests;
	using imtauthgql::CUserConnectionControllerComp::OnRequestConnection;
	using imtauthgql::CUserConnectionControllerComp::OnCancelMyConnectionRequest;
	using imtauthgql::CUserConnectionControllerComp::OnAnswerConnectionInvitation;
	using imtauthgql::CUserConnectionControllerComp::OnRemoveMyConnection;
	using imtauthgql::CUserConnectionControllerComp::OnInviteUserConnection;
	using imtauthgql::CUserConnectionControllerComp::OnAnswerUserConnectionRequest;
	using imtauthgql::CUserConnectionControllerComp::OnCancelUserConnectionInvitation;
	using imtauthgql::CUserConnectionControllerComp::OnRemoveUserConnection;
};


/// What a command answered: its error, else "ok" and the request it made
struct Answer
{
	QString errorMessage;
	QByteArray requestId;

	bool IsDone() const
	{
		return errorMessage.isEmpty();
	}
};


class CFixture
{
public:
	CFixture()
	{
		tenants->InitComponent();
		memberships->InitComponent();
		codes->InitComponent();
		directory->InitComponent();
		connections->InitComponent();

		controller->SetRef("UserConnections", connections);
		controller->SetRef("TenantManager", tenants);
		controller->SetRef("MembershipManager", memberships);
		controller->SetRef("ConnectionRequestManager", codes);
		controller->SetRef("TenantDirectory", directory);
		controller->InitComponent();
	}

	/// The request of the signed in user; nobody for an empty one
	template <typename Input>
	void SetupRequest(imtgql::CGqlRequest& request, const QByteArray& commandId, const Input& input, const QByteArray& userId)
	{
		imtgql::CGqlParamObject inputObject;
		QVERIFY(input.WriteToGraphQlObject(inputObject));

		request.SetCommandId(commandId);
		request.AddParam("input", inputObject);

		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetProductId("Puma");
		if (!userId.isEmpty()){
			m_users[userId].SetId(userId);
			contextPtr->SetUserInfo(&m_users[userId]);
			contextPtr->SetUserId(userId);
		}

		request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));
	}

	Answer Ask(const QByteArray& userId, const QString& connectionCode, const QByteArray& tenantId = QByteArray(), const QString& message = QString())
	{
		sdlauth::CRequestConnectionInput input;
		if (!connectionCode.isNull()){
			input.connectionCode = connectionCode;
		}
		if (!tenantId.isEmpty()){
			input.tenantId = tenantId;
		}
		input.message = message;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdlauth::CRequestConnectionGqlRequest::GetCommandId(), input, userId);

		QString errorMessage;
		const sdlauth::CUserConnectionRequestPayload payload = controller->OnRequestConnection(sdlauth::CRequestConnectionGqlRequest(request, false), request, errorMessage);

		return {payload.errorMessage ? QString(*payload.errorMessage) : QString(), payload.requestId ? QByteArray(*payload.requestId) : QByteArray()};
	}

	Answer Invite(const QByteArray& userId, const QByteArray& tenantId, const QString& identifier)
	{
		sdlauth::CInviteUserConnectionInput input;
		input.tenantId = tenantId;
		input.identifier = identifier;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdlauth::CInviteUserConnectionGqlRequest::GetCommandId(), input, userId);

		QString errorMessage;
		const sdlauth::CUserConnectionRequestPayload payload = controller->OnInviteUserConnection(sdlauth::CInviteUserConnectionGqlRequest(request, false), request, errorMessage);

		return {payload.errorMessage ? QString(*payload.errorMessage) : QString(), payload.requestId ? QByteArray(*payload.requestId) : QByteArray()};
	}

	static Answer Command(const sdlauth::CUserConnectionCommandPayload& payload)
	{
		Answer retVal;
		retVal.errorMessage = payload.errorMessage ? QString(*payload.errorMessage) : QString();
		if (retVal.errorMessage.isEmpty() && !(payload.success && *payload.success)){
			retVal.errorMessage = QStringLiteral("<no success>");
		}

		return retVal;
	}

	Answer AnswerRequest(const QByteArray& userId, const QByteArray& tenantId, const QByteArray& requestId, bool isApproved)
	{
		sdlauth::CAnswerUserConnectionRequestInput input;
		input.tenantId = tenantId;
		input.requestId = requestId;
		input.isApproved = isApproved;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdlauth::CAnswerUserConnectionRequestGqlRequest::GetCommandId(), input, userId);

		QString errorMessage;
		return Command(controller->OnAnswerUserConnectionRequest(sdlauth::CAnswerUserConnectionRequestGqlRequest(request, false), request, errorMessage));
	}

	Answer CancelInvitation(const QByteArray& userId, const QByteArray& tenantId, const QByteArray& requestId)
	{
		sdlauth::CTenantUserConnectionRequestInput input;
		input.tenantId = tenantId;
		input.requestId = requestId;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdlauth::CCancelUserConnectionInvitationGqlRequest::GetCommandId(), input, userId);

		QString errorMessage;
		return Command(controller->OnCancelUserConnectionInvitation(sdlauth::CCancelUserConnectionInvitationGqlRequest(request, false), request, errorMessage));
	}

	Answer AnswerInvitation(const QByteArray& userId, const QByteArray& requestId, bool isAccepted)
	{
		sdlauth::CAnswerConnectionInvitationInput input;
		input.requestId = requestId;
		input.isAccepted = isAccepted;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdlauth::CAnswerConnectionInvitationGqlRequest::GetCommandId(), input, userId);

		QString errorMessage;
		return Command(controller->OnAnswerConnectionInvitation(sdlauth::CAnswerConnectionInvitationGqlRequest(request, false), request, errorMessage));
	}

	Answer CancelMine(const QByteArray& userId, const QByteArray& requestId)
	{
		sdlauth::CMyConnectionRequestInput input;
		input.requestId = requestId;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdlauth::CCancelMyConnectionRequestGqlRequest::GetCommandId(), input, userId);

		QString errorMessage;
		return Command(controller->OnCancelMyConnectionRequest(sdlauth::CCancelMyConnectionRequestGqlRequest(request, false), request, errorMessage));
	}

	Answer RemoveMine(const QByteArray& userId, const QByteArray& tenantId)
	{
		sdlauth::CRemoveMyConnectionInput input;
		input.tenantId = tenantId;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdlauth::CRemoveMyConnectionGqlRequest::GetCommandId(), input, userId);

		QString errorMessage;
		return Command(controller->OnRemoveMyConnection(sdlauth::CRemoveMyConnectionGqlRequest(request, false), request, errorMessage));
	}

	Answer RemoveUser(const QByteArray& callerId, const QByteArray& tenantId, const QByteArray& userId)
	{
		sdlauth::CRemoveUserConnectionInput input;
		input.tenantId = tenantId;
		input.userId = userId;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdlauth::CRemoveUserConnectionGqlRequest::GetCommandId(), input, callerId);

		QString errorMessage;
		return Command(controller->OnRemoveUserConnection(sdlauth::CRemoveUserConnectionGqlRequest(request, false), request, errorMessage));
	}

	/// The connections of the user: "<organization>", or the error
	QStringList MyConnections(const QByteArray& userId, int count = -1)
	{
		sdlauth::CGetMyConnectionsInput input;
		if (count >= 0){
			input.count = count;
		}

		imtgql::CGqlRequest request;
		SetupRequest(request, sdlauth::CGetMyConnectionsGqlRequest::GetCommandId(), input, userId);

		QString errorMessage;
		const sdlauth::CGetUserConnectionsPayload payload = controller->OnGetMyConnections(sdlauth::CGetMyConnectionsGqlRequest(request, false), request, errorMessage);
		if (payload.errorMessage && !payload.errorMessage->isEmpty()){
			return {*payload.errorMessage};
		}

		QStringList retVal;
		for (const auto& connection : payload.connections->ToList()){
			retVal << QString::fromUtf8(*connection.tenantId) + (*connection.isRemovable ? QString() : QStringLiteral(" (stays)"));
		}

		return retVal;
	}

	/// The requests of the organization: "<user or identifier>:<user ID shown>", or the error
	QStringList OrganizationRequests(const QByteArray& callerId, const QByteArray& tenantId, bool isToAnswerOnly = false)
	{
		sdlauth::CGetUserConnectionRequestsInput input;
		input.tenantId = tenantId;
		if (isToAnswerOnly){
			input.toAnswerOnly = true;
		}

		imtgql::CGqlRequest request;
		SetupRequest(request, sdlauth::CGetUserConnectionRequestsGqlRequest::GetCommandId(), input, callerId);

		QString errorMessage;
		const sdlauth::CGetUserConnectionRequestsPayload payload = controller->OnGetUserConnectionRequests(sdlauth::CGetUserConnectionRequestsGqlRequest(request, false), request, errorMessage);
		if (payload.errorMessage && !payload.errorMessage->isEmpty()){
			return {*payload.errorMessage};
		}

		QStringList retVal;
		for (const auto& item : payload.requests->ToList()){
			retVal << *item.userName + QLatin1Char(':') + (item.userId ? QString::fromUtf8(*item.userId) : QStringLiteral("-"));
		}

		return retVal;
	}

	/// The count of the requests of the user, or -1 for an error
	int MyRequestCount(const QByteArray& userId, bool isToAnswerOnly)
	{
		sdlauth::CGetMyConnectionRequestsInput input;
		input.count = 0;
		if (isToAnswerOnly){
			input.toAnswerOnly = true;
		}

		imtgql::CGqlRequest request;
		SetupRequest(request, sdlauth::CGetMyConnectionRequestsGqlRequest::GetCommandId(), input, userId);

		QString errorMessage;
		const sdlauth::CGetUserConnectionRequestsPayload payload = controller->OnGetMyConnectionRequests(sdlauth::CGetMyConnectionRequestsGqlRequest(request, false), request, errorMessage);
		if (payload.errorMessage && !payload.errorMessage->isEmpty()){
			return -1;
		}

		return payload.totalCount.value_or(-1);
	}

	icomp::TSimSharedComponentPtr<CTestTenantManagerComp> tenants;
	icomp::TSimSharedComponentPtr<CTestMembershipManagerComp> memberships;
	icomp::TSimSharedComponentPtr<CTestConnectionCodesComp> codes;
	icomp::TSimSharedComponentPtr<CTestDirectoryComp> directory;
	icomp::TSimSharedComponentPtr<CTestConnectionsComp> connections;
	icomp::TSimSharedComponentPtr<CTestUserConnectionControllerComp> controller;

private:
	QMap<QByteArray, imtauth::CUserInfo> m_users;
};


} // anonymous namespace


void CUserConnectionControllerTest::testRequestConnection_ByTheCodeOrFromTheDirectory()
{
	CFixture fixture;

	// Kira works in no organization: she asks Alpha by its code and Beta from the directory
	const Answer byCode = fixture.Ask("kira", QStringLiteral(" ALPHA "), QByteArray(), QStringLiteral(" Hello "));
	QVERIFY2(byCode.IsDone(), qPrintable(byCode.errorMessage));
	const imtauth::UserConnectionRequest* requestPtr = fixture.connections->FindRequest(byCode.requestId);
	QVERIFY(requestPtr != nullptr);
	QCOMPARE(requestPtr->tenantId, QByteArrayLiteral("alpha"));
	QCOMPARE(requestPtr->userId, QByteArrayLiteral("kira"));
	QCOMPARE(int(requestPtr->direction), int(imtauth::UserConnectionRequest::D_USER_ASKS));
	QCOMPARE(int(requestPtr->channel), int(imtauth::UserConnection::C_CODE));
	QCOMPARE(requestPtr->message, QStringLiteral("Hello"));
	QCOMPARE(requestPtr->createdByUserId, QByteArrayLiteral("kira"));

	const Answer fromDirectory = fixture.Ask("kira", QString(), "beta");
	QVERIFY2(fromDirectory.IsDone(), qPrintable(fromDirectory.errorMessage));
	QCOMPARE(int(fixture.connections->FindRequest(fromDirectory.requestId)->channel), int(imtauth::UserConnection::C_DIRECTORY));

	// Once while pending, whichever side began
	QCOMPARE(fixture.Ask("kira", QStringLiteral("ALPHA")).errorMessage, QStringLiteral("A connection request between the user and the organization is pending already"));

	// Approved, she is connected and asks no more
	QVERIFY(fixture.AnswerRequest("olga", "alpha", byCode.requestId, true).IsDone());
	QCOMPARE(fixture.Ask("kira", QStringLiteral("ALPHA")).errorMessage, QStringLiteral("The user is connected to the organization already"));
}


void CUserConnectionControllerTest::testRequestConnection_Refusals()
{
	CFixture fixture;

	QCOMPARE(fixture.Ask(QByteArray(), QStringLiteral("ALPHA")).errorMessage, QStringLiteral("Nobody is signed in"));
	QCOMPARE(fixture.Ask("kira", QString()).errorMessage, QStringLiteral("Give the connection code of the organization or an organization of the directory"));
	QCOMPARE(fixture.Ask("kira", QStringLiteral("ALPHA"), "beta").errorMessage, QStringLiteral("Give the connection code of the organization or an organization of the directory"));

	// The same answer for a code no organization has and for one that takes no connections by code
	QCOMPARE(fixture.Ask("kira", QStringLiteral("NOPE")).errorMessage, QStringLiteral("No organization connects by this code"));
	QCOMPARE(fixture.Ask("kira", QStringLiteral("BETA")).errorMessage, QStringLiteral("No organization connects by this code"));
	QCOMPARE(fixture.Ask("kira", QString(), "alpha").errorMessage, QStringLiteral("The organization is not listed in the directory"));
	QCOMPARE(fixture.Ask("kira", QString(), "nowhere").errorMessage, QStringLiteral("The organization is not listed in the directory"));

	// Who works in the organization is no contact of it
	QCOMPARE(fixture.Ask("olga", QStringLiteral("ALPHA")).errorMessage, QStringLiteral("The user works in the organization"));
	QCOMPARE(fixture.Ask("anna", QStringLiteral("ALPHA")).errorMessage, QStringLiteral("The user works in the organization"));

	QCOMPARE(fixture.Ask("kira", QStringLiteral("ALPHA"), QByteArray(), QString(1001, QLatin1Char('x'))).errorMessage, QStringLiteral("The message is too long"));

	fixture.connections->m_pendingCount = 20;
	QCOMPARE(fixture.Ask("kira", QStringLiteral("ALPHA")).errorMessage, QStringLiteral("Too many connection requests are pending"));
	QVERIFY(fixture.connections->m_requests.isEmpty());
}


void CUserConnectionControllerTest::testOrganization_AnswersTheRequests()
{
	CFixture fixture;

	const QByteArray kira = fixture.Ask("kira", QStringLiteral("ALPHA")).requestId;
	const QByteArray eva = fixture.Ask("eva", QStringLiteral("ALPHA")).requestId;
	const QByteArray toBeta = fixture.Ask("kira", QString(), "beta").requestId;
	QVERIFY(!kira.isEmpty() && !eva.isEmpty() && !toBeta.isEmpty());

	// Who views the connections does not answer them; a user outside does not either
	QCOMPARE(fixture.AnswerRequest("anna", "alpha", kira, true).errorMessage, QStringLiteral("Access denied: insufficient permissions to manage tenant"));
	QCOMPARE(fixture.AnswerRequest("kira", "alpha", kira, true).errorMessage, QStringLiteral("Access denied: insufficient permissions to manage tenant"));
	QCOMPARE(fixture.AnswerRequest(QByteArray(), "alpha", kira, true).errorMessage, QStringLiteral("Access denied: unauthenticated request context"));

	// A request to another organization is none of Alpha, as one that does not exist
	QCOMPARE(fixture.AnswerRequest("olga", "alpha", toBeta, true).errorMessage, QStringLiteral("The connection request does not concern you"));
	QCOMPARE(fixture.AnswerRequest("olga", "alpha", "missing", true).errorMessage, QStringLiteral("The connection request does not concern you"));

	QVERIFY(fixture.AnswerRequest("boris", "alpha", kira, true).IsDone());
	QCOMPARE(fixture.connections->FindRequest(kira)->respondedByUserId, QByteArrayLiteral("boris"));
	QCOMPARE(fixture.connections->m_connections.value(CTestConnectionsComp::Key("alpha", "kira")), imtauth::UserConnection::C_CODE);
	QCOMPARE(fixture.AnswerRequest("olga", "alpha", kira, false).errorMessage, QStringLiteral("The connection request is not pending"));

	QVERIFY(fixture.AnswerRequest("olga", "alpha", eva, false).IsDone());
	QCOMPARE(int(fixture.connections->FindRequest(eva)->status), int(imtauth::UserConnectionRequest::S_REJECTED));
	QVERIFY(!fixture.connections->m_connections.contains(CTestConnectionsComp::Key("alpha", "eva")));

	// An invitation is not answered by the organization that sent it
	const QByteArray invitation = fixture.Invite("olga", "alpha", QStringLiteral("eva")).requestId;
	QVERIFY(!invitation.isEmpty());
	QCOMPARE(fixture.AnswerRequest("olga", "alpha", invitation, true).errorMessage, QStringLiteral("The connection request does not concern you"));
}


void CUserConnectionControllerTest::testOrganization_InvitesWithoutTellingWhoHasTheIdentifier()
{
	CFixture fixture;

	// A known and an unknown identifier get the same answer; the unknown one is kept without a user
	const Answer known = fixture.Invite("boris", "alpha", QStringLiteral("eva@example.org"));
	const Answer unknown = fixture.Invite("boris", "alpha", QStringLiteral("nobody@example.org"));
	QVERIFY2(known.IsDone(), qPrintable(known.errorMessage));
	QVERIFY2(unknown.IsDone(), qPrintable(unknown.errorMessage));
	QVERIFY(!known.requestId.isEmpty());
	QVERIFY(!unknown.requestId.isEmpty());
	QCOMPARE(fixture.connections->FindRequest(known.requestId)->userId, QByteArrayLiteral("eva"));
	QVERIFY(fixture.connections->FindRequest(unknown.requestId)->userId.isEmpty());
	QCOMPARE(int(fixture.connections->FindRequest(known.requestId)->channel), int(imtauth::UserConnection::C_INVITATION));
	QCOMPARE(fixture.connections->FindRequest(known.requestId)->createdByUserId, QByteArrayLiteral("boris"));

	// Again by another identifier of the same user: no new invitation, and no error to tell it is the same user
	const Answer again = fixture.Invite("boris", "alpha", QStringLiteral("eva"));
	QVERIFY2(again.IsDone(), qPrintable(again.errorMessage));
	QVERIFY(again.requestId.isEmpty());
	QCOMPARE(fixture.connections->m_requests.size(), 2);

	// The organization sees an invitation by its identifier, without the user
	QCOMPARE(fixture.OrganizationRequests("anna", "alpha"), QStringList({QStringLiteral("eva@example.org:-"), QStringLiteral("nobody@example.org:-")}));

	// Its members and its contacts it knows
	QCOMPARE(fixture.Invite("boris", "alpha", QStringLiteral("anna")).errorMessage, QStringLiteral("The user is a member of the organization or connected to it already"));
	QCOMPARE(fixture.Invite("boris", "alpha", QStringLiteral("  ")).errorMessage, QStringLiteral("Give the login or the e-mail of the user"));
	QCOMPARE(fixture.Invite("anna", "alpha", QStringLiteral("kira")).errorMessage, QStringLiteral("Access denied: insufficient permissions to manage tenant"));
	QCOMPARE(fixture.Invite("olga", "beta", QStringLiteral("kira")).errorMessage, QStringLiteral("Access denied: insufficient permissions to manage tenant"));

	fixture.connections->m_pendingCount = 500;
	QCOMPARE(fixture.Invite("boris", "alpha", QStringLiteral("kira")).errorMessage, QStringLiteral("Too many invitations are pending"));
	fixture.connections->m_pendingCount = -1;

	// Canceled by the organization; a request of a user is not its invitation
	QVERIFY(fixture.CancelInvitation("boris", "alpha", unknown.requestId).IsDone());
	QCOMPARE(int(fixture.connections->FindRequest(unknown.requestId)->status), int(imtauth::UserConnectionRequest::S_CANCELED));
	const QByteArray kira = fixture.Ask("kira", QStringLiteral("ALPHA")).requestId;
	QCOMPARE(fixture.CancelInvitation("boris", "alpha", kira).errorMessage, QStringLiteral("The connection request does not concern you"));
	QCOMPARE(fixture.CancelInvitation("anna", "alpha", known.requestId).errorMessage, QStringLiteral("Access denied: insufficient permissions to manage tenant"));
}


void CUserConnectionControllerTest::testUser_AnswersTheInvitationsAndRemovesItsConnections()
{
	CFixture fixture;

	const QByteArray invitation = fixture.Invite("olga", "alpha", QStringLiteral("eva")).requestId;
	const QByteArray kiraAsks = fixture.Ask("kira", QString(), "beta").requestId;
	QVERIFY(!invitation.isEmpty() && !kiraAsks.isEmpty());

	// Only its user answers an invitation, and a user cancels only what it asked
	QCOMPARE(fixture.AnswerInvitation("kira", invitation, true).errorMessage, QStringLiteral("The connection request does not concern you"));
	QCOMPARE(fixture.AnswerInvitation(QByteArray(), invitation, true).errorMessage, QStringLiteral("Nobody is signed in"));
	QCOMPARE(fixture.AnswerInvitation("kira", kiraAsks, true).errorMessage, QStringLiteral("The connection request does not concern you"));
	QCOMPARE(fixture.CancelMine("eva", kiraAsks).errorMessage, QStringLiteral("The connection request does not concern you"));
	QCOMPARE(fixture.CancelMine("eva", invitation).errorMessage, QStringLiteral("The connection request does not concern you"));

	QVERIFY(fixture.AnswerInvitation("eva", invitation, true).IsDone());
	QCOMPARE(fixture.connections->m_connections.value(CTestConnectionsComp::Key("alpha", "eva")), imtauth::UserConnection::C_INVITATION);
	QCOMPARE(fixture.AnswerInvitation("eva", invitation, false).errorMessage, QStringLiteral("The connection request is not pending"));
	QVERIFY(fixture.CancelMine("kira", kiraAsks).IsDone());
	QCOMPARE(int(fixture.connections->FindRequest(kiraAsks)->status), int(imtauth::UserConnectionRequest::S_CANCELED));

	QCOMPARE(fixture.MyConnections("eva"), QStringList({QStringLiteral("alpha")}));
	QVERIFY(fixture.RemoveMine("eva", "alpha").IsDone());
	QCOMPARE(fixture.MyConnections("eva"), QStringList());
	QCOMPARE(fixture.RemoveMine("eva", "alpha").errorMessage, QStringLiteral("The user is not connected to the organization"));

	// The organization that created a user stays connected to it, for both sides
	fixture.connections->m_connections.insert(CTestConnectionsComp::Key("alpha", "kira"), imtauth::UserConnection::C_CREATION);
	QCOMPARE(fixture.MyConnections("kira"), QStringList({QStringLiteral("alpha (stays)")}));
	QCOMPARE(fixture.RemoveMine("kira", "alpha").errorMessage, QStringLiteral("The organization created the user: the connection stays"));
	QCOMPARE(fixture.RemoveUser("boris", "alpha", "kira").errorMessage, QStringLiteral("The organization created the user: the connection stays"));

	// The organization removes a connection with the right to remove them
	fixture.connections->m_connections.insert(CTestConnectionsComp::Key("alpha", "eva"), imtauth::UserConnection::C_CODE);
	QCOMPARE(fixture.RemoveUser("anna", "alpha", "eva").errorMessage, QStringLiteral("Access denied: insufficient permissions to manage tenant"));
	QVERIFY(fixture.RemoveUser("boris", "alpha", "eva").IsDone());
	QVERIFY(!fixture.connections->m_connections.contains(CTestConnectionsComp::Key("alpha", "eva")));
}


void CUserConnectionControllerTest::testLists_PortionsAndAccess()
{
	CFixture fixture;

	// A portion, never all: 50 by default, at most 100, 0 for the count
	QCOMPARE(fixture.MyConnections("kira"), QStringList());
	QCOMPARE(fixture.MyConnections("kira", 1000), QStringList());
	QCOMPARE(fixture.MyConnections("kira", 0), QStringList());
	QCOMPARE(fixture.connections->m_connectionListRequests.size(), 3);
	QCOMPARE(fixture.connections->m_connectionListRequests[0].count, 50);
	QCOMPARE(fixture.connections->m_connectionListRequests[1].count, 100);
	QCOMPARE(fixture.connections->m_connectionListRequests[2].count, 0);
	QCOMPARE(fixture.connections->m_connectionListRequests[0].userId, QByteArrayLiteral("kira"));
	QVERIFY(fixture.connections->m_connectionListRequests[0].tenantId.isEmpty());

	QCOMPARE(fixture.MyConnections(QByteArray()), QStringList({QStringLiteral("Nobody is signed in")}));

	// The requests of the organization for who views its connections, a request of a user with the user
	QVERIFY(!fixture.Ask("kira", QStringLiteral("ALPHA")).requestId.isEmpty());
	QCOMPARE(fixture.OrganizationRequests("anna", "alpha"), QStringList({QStringLiteral("kira:kira")}));
	QCOMPARE(fixture.OrganizationRequests("kira", "alpha"), QStringList({QStringLiteral("Access denied: insufficient permissions to manage tenant")}));
	QCOMPARE(fixture.OrganizationRequests("anna", QByteArray()), QStringList({QStringLiteral("Give the organization")}));
	QCOMPARE(fixture.connections->m_requestListRequests.last().tenantId, QByteArrayLiteral("alpha"));
	QCOMPARE(fixture.connections->m_requestListRequests.last().status, int(imtauth::UserConnectionRequest::S_PENDING));
}


void CUserConnectionControllerTest::testLists_TheRequestsToAnswer()
{
	CFixture fixture;

	// Both sides see the requests of both directions; the ones to answer are the requests of the other side
	QVERIFY(!fixture.Ask("eva", QStringLiteral("ALPHA")).requestId.isEmpty());
	QVERIFY(!fixture.Invite("boris", "alpha", QStringLiteral("kira")).requestId.isEmpty());

	QCOMPARE(fixture.OrganizationRequests("anna", "alpha").size(), 2);
	QCOMPARE(fixture.connections->m_requestListRequests.last().direction, -1);
	QCOMPARE(fixture.OrganizationRequests("anna", "alpha", true), QStringList({QStringLiteral("eva:eva")}));
	QCOMPARE(fixture.connections->m_requestListRequests.last().direction, int(imtauth::UserConnectionRequest::D_USER_ASKS));

	QCOMPARE(fixture.MyRequestCount("kira", false), 1);
	QCOMPARE(fixture.MyRequestCount("kira", true), 1);
	QCOMPARE(fixture.connections->m_requestListRequests.last().direction, int(imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES));
	QCOMPARE(fixture.MyRequestCount("eva", false), 1);
	QCOMPARE(fixture.MyRequestCount("eva", true), 0);
}


I_ADD_TEST(CUserConnectionControllerTest);


