// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <functional>

// Qt includes
#include <QtCore/QMutex>

// ImtCore includes
#include <imtauth/IClientProductCatalog.h>
#include <imtauth/IPersonalAccessToken.h>
#include <imtauth/IPersonalAccessTokenManager.h>
#include <imtauth/IServerInstance.h>
#include <imtbase/IObjectCollection.h>
#include <imtlic/CProductInfo.h>
#include <imtlic/IFeatureInfoProvider.h>
#include <imtlic/IProductInfo.h>
#include <imtsdl/TElementList.h>
#include <imtservergql/IServerTokenReceiver.h>

// Generated includes
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ServerTokens_fwd.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Permissions.h>


namespace imtauthgql
{


/**
	Servers of products and their tokens. The server of a product registers itself (RequestServerEnrollment, anonymous, proven
	by the secret it generated) and is pending until a superuser of this server authorizes it; at its next request it gets
	its token. One token per server, issued by this server for itself.
	It is a handler of its own so that product servers, which forward the personal access token commands, do not forward these.
*/
class CServerTokenControllerComp: public sdl::V1_0::imtauth::CServerTokensGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CServerTokensGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CServerTokenControllerComp);
		I_ASSIGN(m_tokenManagerCompPtr, "PersonalAccessTokenManager", "Personal access token manager", true, "PersonalAccessTokenManager");
		I_ASSIGN(m_clientProductCatalogCompPtr, "ClientProductCatalog", "Products whose servers may be given a token of this server", true, "ClientProductCatalog");
		I_ASSIGN(m_offerResetUserPasswordAttrPtr, "OfferResetUserPassword", "Allow explicit administrative password reset delegation", true, false);
		I_ASSIGN(m_organizationPermissionsCompPtr, "OrganizationsPermissionsProvider", "Organization permissions assignable to server tokens, separate from product roles", false, "OrganizationsPermissionsProvider");
		I_ASSIGN(m_permissionTreeCompPtr, "PermissionTree", "Permissions of this server, given to the roles of the products", true, "PermissionTree");
		I_ASSIGN(m_receiverCompPtr, "ServerTokenReceiver", "While it takes the servers of products without tokens, the permissions of this server are given without a token too", false, "ServerTokenReceiver");
		I_ASSIGN(m_instanceCollectionCompPtr, "ServerInstanceCollection", "Servers of products that registered themselves; without it no server can register", false, "ServerInstanceCollection");
		I_ASSIGN(m_instanceFactoryCompPtr, "ServerInstanceFactory", "Factory of the registered servers", false, "ServerInstanceFactory");
		I_ASSIGN(m_instanceTypeIdAttrPtr, "ServerInstanceTypeId", "Type ID of the registered servers in their collection", true, "ServerInstance");
		I_ASSIGN(m_clientProductPerInstanceAttrPtr, "ClientProductPerInstance", "Every server is a client product of its own, <ProductId>-<InstanceName> (a catalog of installations); otherwise the servers of a product share it", true, false);
		I_ASSIGN(m_maxPendingInstancesAttrPtr, "MaxPendingInstances", "Most servers waiting for the authorization at a time", true, 50);
		I_ASSIGN(m_pendingLifetimeAttrPtr, "PendingLifetime", "Seconds a pending server that stopped asking is kept", true, 7 * 24 * 3600);
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtauth::CServerTokensGqlHandlerCompBase)
	virtual sdl::V1_0::imtauth::CServerInstanceList OnGetServerInstanceList(
				const sdl::V1_0::imtauth::CGetServerInstanceListGqlRequest& getServerInstanceListRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CServerTokenReceiver OnGetServerTokenReceiver(
				const sdl::V1_0::imtauth::CGetServerTokenReceiverGqlRequest& getServerTokenReceiverRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CServerFeatureList OnGetServerTokenFeatures(
				const sdl::V1_0::imtauth::CGetServerTokenFeaturesGqlRequest& getServerTokenFeaturesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CRequestServerEnrollmentPayload OnRequestServerEnrollment(
				const sdl::V1_0::imtauth::CRequestServerEnrollmentGqlRequest& requestServerEnrollmentRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CServerInstanceScopesPayload OnAuthorizeServerInstance(
				const sdl::V1_0::imtauth::CAuthorizeServerInstanceGqlRequest& authorizeServerInstanceRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CServerInstanceScopesPayload OnUpdateServerInstanceScopes(
				const sdl::V1_0::imtauth::CUpdateServerInstanceScopesGqlRequest& updateServerInstanceScopesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CServerInstanceChangePayload OnRejectServerInstance(
				const sdl::V1_0::imtauth::CRejectServerInstanceGqlRequest& rejectServerInstanceRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CServerInstanceChangePayload OnRemoveServerInstance(
				const sdl::V1_0::imtauth::CRemoveServerInstanceGqlRequest& removeServerInstanceRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

private:
	typedef istd::TUniqueInterfacePtr<imtauth::IServerInstance> InstancePtr;

	enum TokenState
	{
		TS_NONE,
		TS_WORKING,
		TS_REVOKED,
		TS_UNKNOWN
	};

	bool CheckSuperuserSession(const ::imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	bool CheckInstanceCollection(QString& errorMessage) const;
	QByteArray GetOwnProductId() const;

	/**
		The stored server; null when it is not stored or could not be read (\c isReadPtr tells which).
	*/
	InstancePtr GetInstance(const QByteArray& instanceId, bool* isReadPtr = nullptr) const;
	bool StoreInstance(const QByteArray& instanceId, const imtauth::IServerInstance& instance, bool isNew) const;

	/**
		Remove the pending servers that stopped asking.
		\return The number of pending servers left, -1 if they could not be read.
	*/
	int PurgePendingInstances() const;

	/**
		The state of the token of the server: a token not in the list of its client product is gone.
	*/
	TokenState GetTokenState(const imtauth::IServerInstance& instance) const;

	/**
		Revoke the token of the server, if it has a working one; the server keeps the token ID.
	*/
	bool RevokeInstanceToken(const imtauth::IServerInstance& instance) const;

	/**
		Issue a new token to the server and store its ID in the server.
		\return The value of the token, empty on failure.
	*/
	QByteArray IssueInstanceToken(imtauth::IServerInstance& instance, QString& errorMessage) const;

	/**
		Check the permissions of a token and complete them: a group stands for its permissions,
		then the ones every token holds and the ones they require are added.
	*/
	bool NormalizeScopes(QByteArrayList& scopes, QString& errorMessage) const;

	/**
		The tree a token is given from: this server with the roots of the permissions a token may hold.
	*/
	void BuildTokenTree(imtlic::CProductInfo& tree) const;

	/**
		Calls the visitor for each root of the permission tree of this server.
		\return false if this server has no permission tree.
	*/
	bool VisitTreeFeatures(const std::function<void(const QByteArray&, const imtlic::IFeatureInfo&)>& visitor) const;

private:
	I_REF(imtauth::IPersonalAccessTokenManager, m_tokenManagerCompPtr);
	I_REF(imtauth::IClientProductCatalog, m_clientProductCatalogCompPtr);
	I_REF(imtlic::IProductInfo, m_permissionTreeCompPtr);
	I_ATTR(bool, m_offerResetUserPasswordAttrPtr);
	I_REF(imtlic::IFeatureInfoProvider, m_organizationPermissionsCompPtr);
	I_REF(imtservergql::IServerTokenReceiver, m_receiverCompPtr);
	I_REF(imtbase::IObjectCollection, m_instanceCollectionCompPtr);
	I_FACT(imtauth::IServerInstance, m_instanceFactoryCompPtr);
	I_ATTR(QByteArray, m_instanceTypeIdAttrPtr);
	I_ATTR(bool, m_clientProductPerInstanceAttrPtr);
	I_ATTR(int, m_maxPendingInstancesAttrPtr);
	I_ATTR(int, m_pendingLifetimeAttrPtr);

	// One change at a time: two requests of the same server must not both register it or both issue its token
	mutable QMutex m_instanceMutex;
};


} // namespace imtauthgql


