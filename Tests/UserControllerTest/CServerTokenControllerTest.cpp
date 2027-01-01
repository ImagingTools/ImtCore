// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CServerTokenControllerTest.h"


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QMap>
#include <QtCore/QUuid>

// ACF includes
#include <icomp/TMakeComponentWrap.h>
#include <icomp/TModelCompWrap.h>
#include <icomp/TSimComponentWrap.h>
#include <icomp/TSimComponentsFactory.h>
#include <ilog/CMessage.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CPersonalAccessToken.h>
#include <imtauth/CServerInstance.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/IClientProductCatalog.h>
#include <imtauth/IPersonalAccessTokenManager.h>
#include <imtauthgql/CServerTokenControllerComp.h>
#include <imtbase/CObjectCollectionBase.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtlic/CFeatureInfo.h>
#include <imtlic/CProductInfoComp.h>
#include <imtservergql/IServerTokenReceiver.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ServerTokens.h>


namespace
{


static const QByteArray s_viewTickets = "/Tickets/ViewTickets";
static const QByteArray s_editTickets = "/Tickets/EditTickets";


/**
	Registered servers in memory. Reads and writes can be made to fail like a database that went away.
	Filters are ignored, as by a collection that does not know them: the controller checks what it selected.
*/
class CTestInstanceCollectionComp:
			public icomp::CComponentBase,
			public imtbase::CObjectCollectionBase
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestInstanceCollectionComp);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
	I_END_COMPONENT;

	bool m_isReadFailing = false;
	bool m_isWriteFailing = false;

	virtual Ids GetElementIds(
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr,
				ilog::IMessageConsumer* logPtr = nullptr) const override
	{
		if (m_isReadFailing){
			if (logPtr != nullptr){
				logPtr->AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_ERROR, 0, QStringLiteral("connection lost"), "CTestInstanceCollectionComp")));
			}

			return Ids();
		}

		return imtbase::CObjectCollectionBase::GetElementIds(offset, count, selectionParamsPtr, logPtr);
	}

	virtual Id InsertNewObject(
				const QByteArray& typeId,
				const QString& name,
				const QString& description,
				const istd::IChangeable* defaultValuePtr = nullptr,
				const Id& proposedElementId = Id(),
				const idoc::IDocumentMetaInfo* dataMetaInfoPtr = nullptr,
				const idoc::IDocumentMetaInfo* elementMetaInfoPtr = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override
	{
		if (m_isWriteFailing){
			return Id();
		}

		return imtbase::CObjectCollectionBase::InsertNewObject(typeId, name, description, defaultValuePtr, proposedElementId, dataMetaInfoPtr, elementMetaInfoPtr, operationContextPtr);
	}

	virtual bool SetObjectData(
				const Id& objectId,
				const istd::IChangeable& object,
				CompatibilityMode mode = CM_WITHOUT_REFS,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override
	{
		if (m_isWriteFailing){
			return false;
		}

		return imtbase::CObjectCollectionBase::SetObjectData(objectId, object, mode, operationContextPtr);
	}

protected:
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& /*typeId*/) const override
	{
		return new imtauth::CIdentifiableServerInstance;
	}
};


/**
	Tokens in memory, issued with a counter as their value.
*/
class CTestTokenManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::IPersonalAccessTokenManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestTokenManagerComp);
		I_REGISTER_INTERFACE(imtauth::IPersonalAccessTokenManager);
	I_END_COMPONENT;

	struct Token
	{
		QByteArray rawToken;
		QByteArray clientProductId;
		QByteArrayList scopes;
		bool isRevoked = false;
	};

	QMap<QByteArray, Token> m_tokens;

	/// The token of a client product that is not revoked, empty if there is none
	QByteArrayList WorkingTokenIds(const QByteArray& clientProductId) const
	{
		QByteArrayList retVal;
		for (auto it = m_tokens.cbegin(); it != m_tokens.cend(); ++it){
			if (it->clientProductId == clientProductId && !it->isRevoked){
				retVal.append(it.key());
			}
		}

		return retVal;
	}

	// reimplemented (imtauth::IPersonalAccessTokenManager)
	virtual TokenCreationResult CreateToken(
				const QByteArray& /*userId*/,
				const QByteArray& /*productId*/,
				const QString& /*name*/,
				const QString& /*description*/,
				const QByteArrayList& scopes,
				const QDateTime& /*expiresAt*/,
				const QByteArray& clientProductId = QByteArray(),
				const QByteArray& /*tenantId*/ = QByteArray()) override
	{
		Token token;
		token.rawToken = "imt_srv_" + QByteArray::number(m_tokens.count() + 1);
		token.clientProductId = clientProductId;
		token.scopes = scopes;

		const QByteArray tokenId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
		m_tokens.insert(tokenId, token);

		TokenCreationResult result;
		result.tokenId = tokenId;
		result.rawToken = token.rawToken;
		result.success = true;

		return result;
	}

	virtual bool ValidateToken(
				const QByteArray& /*rawToken*/,
				QByteArray& /*userId*/,
				QByteArray& /*tokenId*/,
				QByteArrayList& /*scopes*/,
				QByteArray* /*productIdPtr*/ = nullptr,
				QByteArray* /*clientProductIdPtr*/ = nullptr,
				bool* /*isCheckFailedPtr*/ = nullptr,
				QByteArray* /*tenantIdPtr*/ = nullptr) const override
	{
		return false;
	}

	virtual QByteArrayList GetServerTokenIds(const QByteArray& clientProductId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		QByteArrayList retVal;
		for (auto it = m_tokens.cbegin(); it != m_tokens.cend(); ++it){
			if (it->clientProductId == clientProductId){
				retVal.append(it.key());
			}
		}

		return retVal;
	}

	virtual QByteArrayList GetTokenIds(const QByteArray& /*userId*/) const override
	{
		return QByteArrayList();
	}

	virtual imtauth::IPersonalAccessTokenSharedPtr GetToken(const QByteArray& tokenId) const override
	{
		if (!m_tokens.contains(tokenId)){
			return imtauth::IPersonalAccessTokenSharedPtr();
		}

		const Token& token = m_tokens[tokenId];
		imtauth::CPersonalAccessToken* tokenPtr = new imtauth::CPersonalAccessToken;
		tokenPtr->SetId(tokenId);
		tokenPtr->SetClientProductId(token.clientProductId);
		tokenPtr->SetScopes(token.scopes);
		tokenPtr->SetRevoked(token.isRevoked);
		tokenPtr->SetTokenHash(QCryptographicHash::hash(token.rawToken, QCryptographicHash::Sha256).toHex());

		return imtauth::IPersonalAccessTokenSharedPtr(tokenPtr);
	}

	virtual bool RevokeToken(const QByteArray& tokenId) override
	{
		if (!m_tokens.contains(tokenId)){
			return false;
		}

		m_tokens[tokenId].isRevoked = true;

		return true;
	}

	virtual bool SetTokenScopes(const QByteArray& tokenId, const QByteArrayList& scopes) override
	{
		if (!m_tokens.contains(tokenId) || m_tokens[tokenId].isRevoked){
			return false;
		}

		m_tokens[tokenId].scopes = scopes;

		return true;
	}

	virtual bool UpdateLastUsedAt(const QByteArray& /*tokenId*/) override
	{
		return true;
	}

	virtual bool DeleteToken(const QByteArray& tokenId) override
	{
		return m_tokens.remove(tokenId) > 0;
	}

	virtual DeletionResult DeleteActiveToken(const QByteArray& /*tokenId*/) override
	{
		return DR_FAILED;
	}

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& /*archive*/) override
	{
		return false;
	}
};


/**
	Client products in memory.
*/
class CTestClientProductCatalogComp:
			public icomp::CComponentBase,
			virtual public imtauth::IClientProductCatalog
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestClientProductCatalogComp);
		I_REGISTER_INTERFACE(imtauth::IClientProductCatalog);
	I_END_COMPONENT;

	QMap<QByteArray, QString> m_products;

	// reimplemented (imtauth::IClientProductCatalog)
	virtual bool IsClientProduct(const QByteArray& productId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return m_products.contains(productId);
	}

	virtual QString GetClientProductName(const QByteArray& productId) const override
	{
		return m_products.value(productId);
	}

	virtual bool AddClientProduct(const QByteArray& productId, const QString& name, QString& /*errorMessage*/, bool* isAddedPtr = nullptr) override
	{
		const bool isAdded = !m_products.contains(productId);
		if (isAdded){
			m_products.insert(productId, name);
		}

		if (isAddedPtr != nullptr){
			*isAddedPtr = isAdded;
		}

		return true;
	}
};


/**
	The receiver of this server: only whether it takes server tokens is asked.
*/
class CTestReceiverComp:
			public icomp::CComponentBase,
			virtual public imtservergql::IServerTokenReceiver
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestReceiverComp);
		I_REGISTER_INTERFACE(imtservergql::IServerTokenReceiver);
	I_END_COMPONENT;

	bool m_isEnabled = true;

	// reimplemented (imtservergql::IServerTokenReceiver)
	virtual QByteArray GetServerProductId() const override
	{
		return "Puma";
	}

	virtual imtauth::IPersonalAccessTokenManager* GetTokenManager() const override
	{
		return nullptr;
	}

	virtual bool IsEnabled() const override
	{
		return m_isEnabled;
	}
};


class CAdminUserInfo: public imtauth::CUserInfo
{
public:
	// reimplemented (imtauth::IUserInfo)
	virtual bool IsAdmin() const override
	{
		return true;
	}

	// reimplemented (istd::IChangeable)
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override
	{
		istd::IChangeableUniquePtr retVal(new CAdminUserInfo);
		if (!retVal->CopyFrom(*this, mode)){
			return nullptr;
		}

		return retVal;
	}
};


class CTestServerTokenControllerComp: public imtauthgql::CServerTokenControllerComp
{
public:
	using imtauthgql::CServerTokenControllerComp::OnRequestServerEnrollment;
	using imtauthgql::CServerTokenControllerComp::OnGetServerInstanceList;
	using imtauthgql::CServerTokenControllerComp::OnAuthorizeServerInstance;
	using imtauthgql::CServerTokenControllerComp::OnUpdateServerInstanceScopes;
	using imtauthgql::CServerTokenControllerComp::OnRejectServerInstance;
	using imtauthgql::CServerTokenControllerComp::OnRemoveServerInstance;
};


typedef icomp::TModelCompWrap<
			icomp::TMakeComponentWrap<
						imtauth::CIdentifiableServerInstance,
						imtauth::IServerInstance,
						iser::ISerializable,
						istd::IChangeable>> CServerInstanceComp;


/**
	A server of a product as it registers itself.
*/
struct Server
{
	QByteArray productId = "ProLife";
	QByteArray instanceId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	QString instanceName = QStringLiteral("node1");
	QString hostName = QStringLiteral("host-a");
	QString secret = QString::fromLatin1(QCryptographicHash::hash(QUuid::createUuid().toByteArray(), QCryptographicHash::Sha256).toHex());
	/// The token the server holds, empty without one
	QByteArray token;
};


struct Answer
{
	QString status;
	QByteArray clientProductId;
	QString verificationCode;
	QByteArray token;
	bool serverTokensEnabled = false;
	bool hasScopes = false;
	QByteArrayList scopes;
	QString errorMessage;
};


class CFixture
{
public:
	enum RequestKind
	{
		RK_SUPERUSER,
		RK_ANONYMOUS,
		RK_USER,
		RK_SUPERUSER_PERSONAL_TOKEN
	};

	explicit CFixture(bool clientProductPerInstance = false, int maxPendingInstances = 50)
	{
		permissionTree->InitComponent();
		permissionTree->SetProductId("Puma");

		imtlic::CFeatureInfo* viewPtr = new imtlic::CFeatureInfo;
		viewPtr->SetFeatureId("ViewTickets");
		viewPtr->SetIsPermission(true);

		imtlic::CFeatureInfo* editPtr = new imtlic::CFeatureInfo;
		editPtr->SetFeatureId("EditTickets");
		editPtr->SetIsPermission(true);
		editPtr->SetRequirements({s_viewTickets});

		imtlic::CIdentifiableFeatureInfo tickets;
		tickets.SetFeatureId("Tickets");
		tickets.SetIsPermission(true);
		tickets.InsertSubFeature(imtlic::IFeatureInfo::FeatureInfoPtr(viewPtr));
		tickets.InsertSubFeature(imtlic::IFeatureInfo::FeatureInfoPtr(editPtr));
		permissionTree->AddFeature("Tickets", tickets);

		instances->InitComponent();
		tokens->InitComponent();
		catalog->InitComponent();
		receiver->InitComponent();

		controller->SetRef("PersonalAccessTokenManager", tokens);
		controller->SetRef("ServerTokenReceiver", receiver);
		controller->SetRef("ClientProductCatalog", catalog);
		controller->SetRef("PermissionTree", permissionTree);
		controller->SetRef("ServerInstanceCollection", instances);
		controller->SetFactory("ServerInstanceFactory", &instanceFactory);
		controller->SetBoolAttr("ClientProductPerInstance", clientProductPerInstance);
		controller->SetIntAttr("MaxPendingInstances", maxPendingInstances);
		controller->InitComponent();

		admin.SetId("su");
		user.SetId("user");
	}

	Answer Enroll(const Server& server)
	{
		sdl::V1_0::imtauth::CRequestServerEnrollmentInput input;
		input.productId = server.productId;
		input.instanceId = server.instanceId;
		input.instanceName = server.instanceName;
		input.productName = QStringLiteral("ProLife Server");
		input.productVersion = QStringLiteral("5.0");
		input.hostName = server.hostName;
		input.secret = server.secret;
		input.tokenHash = server.token.isEmpty() ? QString() : QString::fromLatin1(QCryptographicHash::hash(server.token, QCryptographicHash::Sha256).toHex());

		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CRequestServerEnrollmentGqlRequest::GetCommandId(), input, RK_ANONYMOUS);

		Answer answer;
		const sdl::V1_0::imtauth::CRequestServerEnrollmentGqlRequest enrollmentRequest(request, false);
		const sdl::V1_0::imtauth::CRequestServerEnrollmentPayload payload = controller->OnRequestServerEnrollment(enrollmentRequest, request, answer.errorMessage);
		answer.status = payload.status ? QString(*payload.status) : QString();
		answer.clientProductId = payload.clientProductId ? QByteArray(*payload.clientProductId) : QByteArray();
		answer.verificationCode = payload.verificationCode ? QString(*payload.verificationCode) : QString();
		answer.token = payload.token ? QByteArray(*payload.token) : QByteArray();
		answer.serverTokensEnabled = payload.serverTokensEnabled && *payload.serverTokensEnabled;
		answer.hasScopes = payload.scopes.HasValue();
		answer.scopes = answer.hasScopes ? payload.scopes->ToList() : QByteArrayList();

		return answer;
	}

	bool Authorize(const QByteArray& instanceId, const QByteArrayList& scopes, QString& errorMessage, RequestKind kind = RK_SUPERUSER)
	{
		sdl::V1_0::imtauth::CServerInstanceScopesInput input;
		input.id = instanceId;
		input.scopes.Emplace().FromList(scopes);

		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CAuthorizeServerInstanceGqlRequest::GetCommandId(), input, kind);

		const sdl::V1_0::imtauth::CAuthorizeServerInstanceGqlRequest authorizeRequest(request, false);
		const sdl::V1_0::imtauth::CServerInstanceScopesPayload payload = controller->OnAuthorizeServerInstance(authorizeRequest, request, errorMessage);

		return payload.success && *payload.success;
	}

	bool UpdateScopes(const QByteArray& instanceId, const QByteArrayList& scopes, QString& errorMessage)
	{
		sdl::V1_0::imtauth::CServerInstanceScopesInput input;
		input.id = instanceId;
		input.scopes.Emplace().FromList(scopes);

		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CUpdateServerInstanceScopesGqlRequest::GetCommandId(), input, RK_SUPERUSER);

		const sdl::V1_0::imtauth::CUpdateServerInstanceScopesGqlRequest updateRequest(request, false);
		const sdl::V1_0::imtauth::CServerInstanceScopesPayload payload = controller->OnUpdateServerInstanceScopes(updateRequest, request, errorMessage);

		return payload.success && *payload.success;
	}

	bool Reject(const QByteArray& instanceId, QString& errorMessage)
	{
		sdl::V1_0::imtbase::CInputId input;
		input.id = instanceId;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CRejectServerInstanceGqlRequest::GetCommandId(), input, RK_SUPERUSER);

		const sdl::V1_0::imtauth::CRejectServerInstanceGqlRequest rejectRequest(request, false);
		const sdl::V1_0::imtauth::CServerInstanceChangePayload payload = controller->OnRejectServerInstance(rejectRequest, request, errorMessage);

		return payload.success && *payload.success;
	}

	bool Remove(const QByteArray& instanceId, QString& errorMessage)
	{
		sdl::V1_0::imtbase::CInputId input;
		input.id = instanceId;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CRemoveServerInstanceGqlRequest::GetCommandId(), input, RK_SUPERUSER);

		const sdl::V1_0::imtauth::CRemoveServerInstanceGqlRequest removeRequest(request, false);
		const sdl::V1_0::imtauth::CServerInstanceChangePayload payload = controller->OnRemoveServerInstance(removeRequest, request, errorMessage);

		return payload.success && *payload.success;
	}

	/// IDs of the servers the list command shows, empty with an error if it is refused
	QByteArrayList List(QString& errorMessage, RequestKind kind = RK_SUPERUSER)
	{
		sdl::V1_0::imtauth::CServerInstanceListInput input;

		imtgql::CGqlRequest request;
		SetupRequest(request, sdl::V1_0::imtauth::CGetServerInstanceListGqlRequest::GetCommandId(), input, kind);

		const sdl::V1_0::imtauth::CGetServerInstanceListGqlRequest listRequest(request, false);
		const sdl::V1_0::imtauth::CServerInstanceList payload = controller->OnGetServerInstanceList(listRequest, request, errorMessage);

		QByteArrayList retVal;
		if (payload.instances){
			for (const auto& instance : *payload.instances){
				if (instance.has_value() && instance->id){
					retVal.append(*instance->id);
				}
			}
		}

		return retVal;
	}

	/// The stored server, null if it is not stored
	istd::TUniqueInterfacePtr<imtauth::IServerInstance> Stored(const QByteArray& instanceId)
	{
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!instances->GetObjectData(instanceId, dataPtr)){
			return istd::TUniqueInterfacePtr<imtauth::IServerInstance>();
		}

		const imtauth::IServerInstance* storedPtr = dynamic_cast<const imtauth::IServerInstance*>(dataPtr.GetPtr());
		if (storedPtr == nullptr){
			return istd::TUniqueInterfacePtr<imtauth::IServerInstance>();
		}

		// The collection keeps identifiable objects: a copy written back needs the ID too
		istd::TUniqueInterfacePtr<imtauth::IServerInstance> retVal(new imtauth::CIdentifiableServerInstance);
		retVal->CopyFrom(*storedPtr);

		return retVal;
	}

	static QString VerificationCode(const Server& server)
	{
		return imtauth::GetVerificationCode(QCryptographicHash::hash(server.secret.toUtf8(), QCryptographicHash::Sha256).toHex());
	}

	icomp::TSimSharedComponentPtr<imtlic::CProductInfoComp> permissionTree;
	icomp::TSimSharedComponentPtr<CTestInstanceCollectionComp> instances;
	icomp::TSimSharedComponentPtr<CTestTokenManagerComp> tokens;
	icomp::TSimSharedComponentPtr<CTestClientProductCatalogComp> catalog;
	icomp::TSimSharedComponentPtr<CTestReceiverComp> receiver;
	icomp::TSimComponentsFactory<CServerInstanceComp> instanceFactory;
	icomp::TSimSharedComponentPtr<CTestServerTokenControllerComp> controller;
	CAdminUserInfo admin;
	imtauth::CUserInfo user;

private:
	template <typename Input>
	void SetupRequest(imtgql::CGqlRequest& request, const QByteArray& commandId, const Input& input, RequestKind kind)
	{
		imtgql::CGqlParamObject inputObject;
		QVERIFY(input.WriteToGraphQlObject(inputObject));

		request.SetCommandId(commandId);
		request.AddParam("input", inputObject);

		if (kind == RK_ANONYMOUS){
			return;
		}

		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetProductId("Puma");
		if (kind == RK_USER){
			contextPtr->SetUserInfo(&user);
			contextPtr->SetUserId("user");
			contextPtr->SetToken("session");
		}
		else{
			contextPtr->SetUserInfo(&admin);
			contextPtr->SetUserId("su");
			contextPtr->SetToken(kind == RK_SUPERUSER_PERSONAL_TOKEN ? QByteArrayLiteral("imt_pat_1") : QByteArrayLiteral("session"));
		}

		request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));
	}
};


} // anonymous namespace


void CServerTokenControllerTest::testEnrollment_NewServerIsPending()
{
	CFixture fixture;
	const Server server;

	const Answer answer = fixture.Enroll(server);
	QVERIFY2(answer.errorMessage.isEmpty(), qPrintable(answer.errorMessage));
	QCOMPARE(answer.status, QStringLiteral("Pending"));
	QCOMPARE(answer.clientProductId, QByteArrayLiteral("ProLife"));
	QCOMPARE(answer.verificationCode, CFixture::VerificationCode(server));
	QCOMPARE(answer.verificationCode.length(), 9);
	QVERIFY(answer.token.isEmpty());
	QVERIFY(fixture.tokens->m_tokens.isEmpty());
	QVERIFY(fixture.catalog->m_products.isEmpty());

	// Only the hash of the secret is kept
	const auto storedPtr = fixture.Stored(server.instanceId);
	QVERIFY(storedPtr.IsValid());
	QCOMPARE(storedPtr->GetStatus(), imtauth::IServerInstance::S_PENDING);
	QCOMPARE(storedPtr->GetInstanceName(), server.instanceName);
	QCOMPARE(storedPtr->GetHostName(), server.hostName);
	QVERIFY(!storedPtr->GetSecretHash().contains(server.secret.toUtf8()));
	QVERIFY(storedPtr->GetFirstSeenAt().isValid());

	// Asking again changes nothing but the last request
	const Answer again = fixture.Enroll(server);
	QCOMPARE(again.status, QStringLiteral("Pending"));
	QCOMPARE(again.verificationCode, answer.verificationCode);

	QString errorMessage;
	QCOMPARE(fixture.List(errorMessage), QByteArrayList{server.instanceId});
}


void CServerTokenControllerTest::testEnrollment_InvalidInputIsRefused()
{
	CFixture fixture;

	Server dashedProduct;
	dashedProduct.productId = "Pro-Life";
	QVERIFY(!fixture.Enroll(dashedProduct).errorMessage.isEmpty());

	Server noUuid;
	noUuid.instanceId = "node1";
	QVERIFY(!fixture.Enroll(noUuid).errorMessage.isEmpty());

	Server shortSecret;
	shortSecret.secret = QStringLiteral("0123456789");
	QVERIFY(!fixture.Enroll(shortSecret).errorMessage.isEmpty());

	// A server of this product gets no token of it
	Server ownProduct;
	ownProduct.productId = "Puma";
	QVERIFY(!fixture.Enroll(ownProduct).errorMessage.isEmpty());

	QVERIFY(fixture.instances->GetElementIds().isEmpty());
}


void CServerTokenControllerTest::testEnrollment_OtherSecretIsRefused()
{
	CFixture fixture;
	const Server server;
	QVERIFY(fixture.Enroll(server).errorMessage.isEmpty());

	Server impostor = server;
	impostor.secret = Server().secret;
	impostor.hostName = QStringLiteral("host-b");

	const Answer answer = fixture.Enroll(impostor);
	QVERIFY(!answer.errorMessage.isEmpty());
	QVERIFY(answer.status.isEmpty());

	const auto storedPtr = fixture.Stored(server.instanceId);
	QVERIFY(storedPtr.IsValid());
	QCOMPARE(storedPtr->GetLastHostName(), server.hostName);
	QCOMPARE(imtauth::GetVerificationCode(storedPtr->GetSecretHash()), CFixture::VerificationCode(server));
}


void CServerTokenControllerTest::testAuthorization_TokenOnNextRequest()
{
	CFixture fixture;
	Server server;
	QVERIFY(fixture.Enroll(server).errorMessage.isEmpty());

	QString errorMessage;
	QVERIFY2(fixture.Authorize(server.instanceId, {s_editTickets}, errorMessage), qPrintable(errorMessage));
	QCOMPARE(fixture.catalog->m_products.value("ProLife"), QStringLiteral("ProLife Server"));

	// The token is not issued to the administrator, only to the server
	QVERIFY(fixture.tokens->m_tokens.isEmpty());

	const Answer authorized = fixture.Enroll(server);
	QVERIFY2(authorized.errorMessage.isEmpty(), qPrintable(authorized.errorMessage));
	QCOMPARE(authorized.status, QStringLiteral("Authorized"));
	QVERIFY(!authorized.token.isEmpty());
	QVERIFY(authorized.serverTokensEnabled);

	const QByteArrayList tokenIds = fixture.tokens->WorkingTokenIds("ProLife");
	QCOMPARE(tokenIds.count(), 1);
	const CTestTokenManagerComp::Token token = fixture.tokens->m_tokens.value(tokenIds.first());
	QCOMPARE(token.rawToken, authorized.token);
	QCOMPARE(token.scopes, QByteArrayList({s_viewTickets, s_editTickets}));
	QCOMPARE(fixture.Stored(server.instanceId)->GetTokenId(), tokenIds.first());

	// A server that kept its token gets none
	server.token = authorized.token;
	const Answer kept = fixture.Enroll(server);
	QCOMPARE(kept.status, QStringLiteral("Authorized"));
	QVERIFY(kept.token.isEmpty());
	QCOMPARE(fixture.tokens->WorkingTokenIds("ProLife"), tokenIds);

	// A server that lost it gets a new one, the lost one is revoked
	server.token.clear();
	const Answer renewed = fixture.Enroll(server);
	QVERIFY(!renewed.token.isEmpty());
	QVERIFY(renewed.token != authorized.token);
	QVERIFY(fixture.tokens->m_tokens.value(tokenIds.first()).isRevoked);
	QCOMPARE(fixture.tokens->WorkingTokenIds("ProLife").count(), 1);

	// A server holding another token (a restored database, a shared store) gets its own again
	server.token = authorized.token;
	const Answer replaced = fixture.Enroll(server);
	QVERIFY(!replaced.token.isEmpty());
	QVERIFY(replaced.token != renewed.token);
	QCOMPARE(fixture.tokens->WorkingTokenIds("ProLife").count(), 1);
	QCOMPARE(fixture.tokens->m_tokens.value(fixture.tokens->WorkingTokenIds("ProLife").first()).rawToken, replaced.token);

	// Authorized twice is refused
	QVERIFY(!fixture.Authorize(server.instanceId, {s_viewTickets}, errorMessage));
}


void CServerTokenControllerTest::testAuthorization_NeedsSuperuserSession()
{
	CFixture fixture;
	const Server server;
	QVERIFY(fixture.Enroll(server).errorMessage.isEmpty());

	for (const CFixture::RequestKind kind : {CFixture::RK_ANONYMOUS, CFixture::RK_USER, CFixture::RK_SUPERUSER_PERSONAL_TOKEN}){
		QString errorMessage;
		QVERIFY(!fixture.Authorize(server.instanceId, {s_viewTickets}, errorMessage, kind));
		QVERIFY(!errorMessage.isEmpty());

		errorMessage.clear();
		QVERIFY(fixture.List(errorMessage, kind).isEmpty());
		QVERIFY(!errorMessage.isEmpty());
	}

	QCOMPARE(fixture.Stored(server.instanceId)->GetStatus(), imtauth::IServerInstance::S_PENDING);
	QVERIFY(fixture.catalog->m_products.isEmpty());

	// An unknown permission is refused
	QString errorMessage;
	QVERIFY(!fixture.Authorize(server.instanceId, {"/Tickets/DeleteTickets"}, errorMessage));
	QCOMPARE(fixture.Stored(server.instanceId)->GetStatus(), imtauth::IServerInstance::S_PENDING);
}


void CServerTokenControllerTest::testUpdateScopes_ChangesToken()
{
	CFixture fixture;
	Server server;
	QVERIFY(fixture.Enroll(server).errorMessage.isEmpty());

	QString errorMessage;
	QVERIFY(fixture.Authorize(server.instanceId, {s_editTickets}, errorMessage));
	const Answer authorized = fixture.Enroll(server);
	QVERIFY(!authorized.token.isEmpty());
	QCOMPARE(authorized.scopes, QByteArrayList({s_viewTickets, s_editTickets}));
	server.token = authorized.token;

	QVERIFY2(fixture.UpdateScopes(server.instanceId, {s_viewTickets}, errorMessage), qPrintable(errorMessage));

	// The server keeps its token and learns its new permissions at its next request
	const Answer updated = fixture.Enroll(server);
	QVERIFY2(updated.errorMessage.isEmpty(), qPrintable(updated.errorMessage));
	QVERIFY(updated.token.isEmpty());
	QCOMPARE(updated.scopes, QByteArrayList{s_viewTickets});

	const QByteArrayList tokenIds = fixture.tokens->WorkingTokenIds("ProLife");
	QCOMPARE(tokenIds.count(), 1);
	QCOMPARE(fixture.tokens->m_tokens.value(tokenIds.first()).scopes, QByteArrayList{s_viewTickets});
	QCOMPARE(fixture.Stored(server.instanceId)->GetScopes(), QByteArrayList{s_viewTickets});
}


void CServerTokenControllerTest::testReject_RevokesToken()
{
	CFixture fixture;
	const Server server;
	QVERIFY(fixture.Enroll(server).errorMessage.isEmpty());

	QString errorMessage;
	QVERIFY(fixture.Authorize(server.instanceId, {s_viewTickets}, errorMessage));
	QVERIFY(!fixture.Enroll(server).token.isEmpty());

	QVERIFY2(fixture.Reject(server.instanceId, errorMessage), qPrintable(errorMessage));
	QVERIFY(fixture.tokens->WorkingTokenIds("ProLife").isEmpty());

	const Answer answer = fixture.Enroll(server);
	QVERIFY(answer.errorMessage.isEmpty());
	QCOMPARE(answer.status, QStringLiteral("Rejected"));
	QVERIFY(answer.token.isEmpty());
	QVERIFY(fixture.tokens->WorkingTokenIds("ProLife").isEmpty());
}


void CServerTokenControllerTest::testRemove_RevokesAndForgets()
{
	CFixture fixture;
	const Server server;
	QVERIFY(fixture.Enroll(server).errorMessage.isEmpty());

	QString errorMessage;
	QVERIFY(fixture.Authorize(server.instanceId, {s_viewTickets}, errorMessage));
	QVERIFY(!fixture.Enroll(server).token.isEmpty());

	QVERIFY2(fixture.Remove(server.instanceId, errorMessage), qPrintable(errorMessage));
	QVERIFY(fixture.tokens->WorkingTokenIds("ProLife").isEmpty());
	QVERIFY(!fixture.Stored(server.instanceId).IsValid());

	// It registers again as a new server and waits
	const Answer answer = fixture.Enroll(server);
	QCOMPARE(answer.status, QStringLiteral("Pending"));
	QVERIFY(answer.token.isEmpty());
}


void CServerTokenControllerTest::testCatalogRemoval_ServerWaitsAgain()
{
	CFixture fixture;
	Server server;
	QVERIFY(fixture.Enroll(server).errorMessage.isEmpty());

	QString errorMessage;
	QVERIFY(fixture.Authorize(server.instanceId, {s_viewTickets}, errorMessage));
	QVERIFY(!fixture.Enroll(server).token.isEmpty());

	fixture.catalog->m_products.remove("ProLife");

	server.token = fixture.tokens->m_tokens.value(fixture.tokens->WorkingTokenIds("ProLife").first()).rawToken;
	const Answer answer = fixture.Enroll(server);
	QVERIFY2(answer.errorMessage.isEmpty(), qPrintable(answer.errorMessage));
	QCOMPARE(answer.status, QStringLiteral("Pending"));
	QVERIFY(answer.token.isEmpty());
	QVERIFY(fixture.tokens->WorkingTokenIds("ProLife").isEmpty());

	// It is authorized anew
	QVERIFY2(fixture.Authorize(server.instanceId, {s_viewTickets}, errorMessage), qPrintable(errorMessage));
	QVERIFY(!fixture.Enroll(server).token.isEmpty());
}


void CServerTokenControllerTest::testPendingLimit_StaleServersAreRemoved()
{
	CFixture fixture(false, 2);
	const Server first;
	const Server second;
	QVERIFY(fixture.Enroll(first).errorMessage.isEmpty());
	QVERIFY(fixture.Enroll(second).errorMessage.isEmpty());

	const Server third;
	QVERIFY(!fixture.Enroll(third).errorMessage.isEmpty());
	QVERIFY(!fixture.Stored(third.instanceId).IsValid());

	// A known server is not limited
	QVERIFY(fixture.Enroll(first).errorMessage.isEmpty());

	// A server that stopped asking makes room
	auto stalePtr = fixture.Stored(second.instanceId);
	stalePtr->SetLastSeenAt(QDateTime::currentDateTimeUtc().addDays(-8));
	QVERIFY(fixture.instances->SetObjectData(second.instanceId, *stalePtr));

	QVERIFY(fixture.Enroll(third).errorMessage.isEmpty());
	QVERIFY(fixture.Stored(third.instanceId).IsValid());
	QVERIFY(!fixture.Stored(second.instanceId).IsValid());
	QVERIFY(fixture.Stored(first.instanceId).IsValid());
}


void CServerTokenControllerTest::testClientProductPerInstance()
{
	CFixture fixture(true);
	const Server server;

	const Answer answer = fixture.Enroll(server);
	QVERIFY2(answer.errorMessage.isEmpty(), qPrintable(answer.errorMessage));
	QCOMPARE(answer.clientProductId, QByteArrayLiteral("ProLife-node1"));

	// The name is the client ID of the installation: another server cannot take it
	const Server sameName;
	QVERIFY(!fixture.Enroll(sameName).errorMessage.isEmpty());

	Server badName;
	badName.instanceName = QStringLiteral("node 2");
	QVERIFY(!fixture.Enroll(badName).errorMessage.isEmpty());

	QString errorMessage;
	QVERIFY(fixture.Authorize(server.instanceId, {s_viewTickets}, errorMessage));
	QCOMPARE(fixture.catalog->m_products.value("ProLife-node1"), QStringLiteral("ProLife Server (node1)"));

	QVERIFY(!fixture.Enroll(server).token.isEmpty());
	QCOMPARE(fixture.tokens->WorkingTokenIds("ProLife-node1").count(), 1);
	QVERIFY(fixture.tokens->WorkingTokenIds("ProLife").isEmpty());
}


void CServerTokenControllerTest::testReadFailure_RefusesEnrollment()
{
	CFixture fixture;
	const Server server;
	QVERIFY(fixture.Enroll(server).errorMessage.isEmpty());

	QString errorMessage;
	QVERIFY(fixture.Authorize(server.instanceId, {s_viewTickets}, errorMessage));

	// An unreadable server is not a new one: neither registered again nor given a token
	fixture.instances->m_isReadFailing = true;
	const Answer answer = fixture.Enroll(server);
	QVERIFY(!answer.errorMessage.isEmpty());
	QVERIFY(answer.token.isEmpty());
	QVERIFY(fixture.tokens->m_tokens.isEmpty());

	const Server other;
	QVERIFY(!fixture.Enroll(other).errorMessage.isEmpty());

	errorMessage.clear();
	QVERIFY(fixture.List(errorMessage).isEmpty());
	QVERIFY(!errorMessage.isEmpty());

	fixture.instances->m_isReadFailing = false;
	QVERIFY(!fixture.Stored(other.instanceId).IsValid());
	QCOMPARE(fixture.Stored(server.instanceId)->GetStatus(), imtauth::IServerInstance::S_AUTHORIZED);
}


void CServerTokenControllerTest::testStoreFailure_RevokesIssuedToken()
{
	CFixture fixture;
	const Server server;
	QVERIFY(fixture.Enroll(server).errorMessage.isEmpty());

	QString errorMessage;
	QVERIFY(fixture.Authorize(server.instanceId, {s_viewTickets}, errorMessage));

	// A token the server is not stored with is not given away
	fixture.instances->m_isWriteFailing = true;
	const Answer answer = fixture.Enroll(server);
	QVERIFY(!answer.errorMessage.isEmpty());
	QVERIFY(answer.token.isEmpty());
	QCOMPARE(fixture.tokens->m_tokens.count(), 1);
	QVERIFY(fixture.tokens->WorkingTokenIds("ProLife").isEmpty());

	fixture.instances->m_isWriteFailing = false;
	const Answer stored = fixture.Enroll(server);
	QVERIFY2(stored.errorMessage.isEmpty(), qPrintable(stored.errorMessage));
	QVERIFY(!stored.token.isEmpty());
	QCOMPARE(fixture.tokens->WorkingTokenIds("ProLife").count(), 1);
}


void CServerTokenControllerTest::testTokensDisabled_NoTokenIsIssued()
{
	CFixture fixture;
	fixture.receiver->m_isEnabled = false;
	Server server;
	QVERIFY(fixture.Enroll(server).errorMessage.isEmpty());

	// Servers are still registered and authorized, so the setting can be turned on later
	QString errorMessage;
	QVERIFY2(fixture.Authorize(server.instanceId, {s_viewTickets}, errorMessage), qPrintable(errorMessage));

	const Answer disabled = fixture.Enroll(server);
	QVERIFY2(disabled.errorMessage.isEmpty(), qPrintable(disabled.errorMessage));
	QCOMPARE(disabled.status, QStringLiteral("Authorized"));
	QVERIFY(!disabled.serverTokensEnabled);
	QVERIFY(disabled.token.isEmpty());
	QVERIFY(!disabled.hasScopes);
	QVERIFY(fixture.tokens->m_tokens.isEmpty());

	// Turned on, the next request gets the token
	fixture.receiver->m_isEnabled = true;
	const Answer enabled = fixture.Enroll(server);
	QVERIFY(enabled.serverTokensEnabled);
	QVERIFY(!enabled.token.isEmpty());
	QCOMPARE(fixture.tokens->WorkingTokenIds("ProLife").count(), 1);
}


I_ADD_TEST(CServerTokenControllerTest);


