// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CUserControllerTest.h"
#include "CTestMfaManagerComp.h"


// STL includes
#include <atomic>
#include <functional>
#include <thread>

// Qt includes
#include <QtCore/QEventLoop>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QDir>
#include <QtCore/QSemaphore>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtCore/QThread>
#include <QtCore/QUuid>

// ACF includes
#include <ibase/IApplicationInfo.h>
#include <icomp/TMakeComponentWrap.h>
#include <icomp/TSimComponentWrap.h>
#include <icomp/TSimComponentsFactory.h>
#include <iprm/CIdParam.h>
#include <iprm/TParamsPtr.h>
#include <iser/CMinimalVersionInfo.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CObjectCollectionBase.h>
#include <imtbase/IComplexCollectionFilter.h>
#include <imtauth/CAccountLockoutControllerComp.h>
#include <imtauth/CCredentialControllerComp.h>
#include <imtauth/CPasswordPolicyControllerComp.h>
#include <imtauth/CPendingConfirmationStoreComp.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/CUserInfoComp.h>
#include <imtauth/CSessionInfo.h>
#include <imtauth/CSetupTokenComp.h>
#include <imtauth/ISession.h>
#include <imtauth/CTenantInfo.h>
#include <imtauth/CTenantInvitation.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/CUserVerification.h>
#include <imtauth/CUserVerificationControllerComp.h>
#include <imtauth/IPasswordHashStore.h>
#include <imtauth/ISecurityAuditLog.h>
#include <imtauth/SecurityAudit.h>
#include <imtauth/IUserVerificationCodeSender.h>
#include <imtauth/UserIdentifiers.h>
#include <imtauth/imtauth.h>
#include <imtauthgui/CSetupStatusThread.h>
#include <imtauthgql/CClientRequestRemoteSuperuserProviderComp.h>
#include <imtauthgql/CUserCollectionControllerComp.h>
#include <imtauthgql/CRemoteSuperuserControllerComp.h>
#include <imtauthgql/CUserControllerComp.h>
#include <imtclientgql/IGqlClient.h>
#include <imtcrypt/CMD5HashCalculator.h>
#include <imtcrypt/CPasswordHasherComp.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/CGqlResponse.h>
#include <imtgql/IGqlRequestHandler.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Users.h>


namespace
{


/**
	Users selected like the SQL user table does: by the login ("Id"), the e-mail ("Mail") and the password hash.
	A password hash is replaced in place like the SQL user table does, in the hash and in the password history.
*/
class CTestUserCollectionComp:
			public icomp::CComponentBase,
			public imtbase::CObjectCollectionBase,
			virtual public imtauth::IPasswordHashStore
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestUserCollectionComp);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
		I_REGISTER_INTERFACE(imtbase::IObjectCollectionInfo);
		I_REGISTER_INTERFACE(imtbase::ICollectionInfo);
		I_REGISTER_INTERFACE(imtauth::IPasswordHashStore);
	I_END_COMPONENT;

	bool m_isIteratorUnsupported = false;

	virtual imtbase::IObjectCollectionIterator* CreateObjectCollectionIterator(
				const QByteArray& objectId, int offset, int count, const iprm::IParamsSet* selectionParamsPtr) const override
	{
		return m_isIteratorUnsupported ? nullptr : imtbase::CObjectCollectionBase::CreateObjectCollectionIterator(objectId, offset, count, selectionParamsPtr);
	}

	// reimplemented (imtauth::IPasswordHashStore)
	virtual bool ReplacePasswordHash(const QByteArray& userObjectId, const QByteArray& oldHash, const QByteArray& newHash) const override
	{
		DataPtr dataPtr;
		if (oldHash.isEmpty() || newHash.isEmpty() || !imtbase::CObjectCollectionBase::GetObjectData(userObjectId, dataPtr)){
			return false;
		}

		const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
		if (userInfoPtr == nullptr){
			return false;
		}

		istd::IChangeableUniquePtr userCopyPtr = userInfoPtr->CloneMe();
		imtauth::IUserInfo* userCopyInfoPtr = dynamic_cast<imtauth::IUserInfo*>(userCopyPtr.GetPtr());
		if (userCopyInfoPtr == nullptr){
			return false;
		}

		if (userCopyInfoPtr->GetPasswordHash() == oldHash){
			userCopyInfoPtr->SetPasswordHash(newHash);
		}

		QByteArrayList passwordHistory = userCopyInfoPtr->GetPasswordHistory();
		for (QByteArray& passwordHash : passwordHistory){
			if (passwordHash == oldHash){
				passwordHash = newHash;
			}
		}
		userCopyInfoPtr->SetPasswordHistory(passwordHistory);

		++m_replacedHashCount;

		return const_cast<CTestUserCollectionComp*>(this)->SetObjectData(userObjectId, *userCopyInfoPtr);
	}

	mutable int m_replacedHashCount = 0;

	// reimplemented (imtbase::ICollectionInfo)
	virtual Ids GetElementIds(
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr,
				ilog::IMessageConsumer* logPtr = nullptr) const override
	{
		const Ids allIds = imtbase::CObjectCollectionBase::GetElementIds(0, -1, nullptr, logPtr);

		iprm::TParamsPtr<imtbase::IComplexCollectionFilter> complexFilterPtr(selectionParamsPtr, "ComplexFilter", false);
		if (!complexFilterPtr.IsValid()){
			return allIds.mid(offset, count);
		}

		Ids retVal;
		for (const QByteArray& objectId : allIds){
			DataPtr dataPtr;
			if (!GetObjectData(objectId, dataPtr)){
				continue;
			}

			const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
			const imtauth::ISession* sessionPtr = dynamic_cast<const imtauth::ISession*>(dataPtr.GetPtr());
			const imtbase::IComplexCollectionFilter::FilterExpression expression = complexFilterPtr->GetFilterExpression();
			const bool isAnyField = expression.logicalOperation == imtbase::IComplexCollectionFilter::LO_OR;
			bool isMatch = !isAnyField && (userInfoPtr != nullptr || sessionPtr != nullptr);
			for (const imtbase::IComplexCollectionFilter::FieldFilter& fieldFilter : expression.fieldFilters){
				const QString filterValue = fieldFilter.filterValue.toString();
				bool isFieldMatch = false;
				if (userInfoPtr != nullptr && fieldFilter.fieldId == "Id"){
					isFieldMatch = QString::fromUtf8(userInfoPtr->GetId()) == filterValue;
				}
				else if (userInfoPtr != nullptr && fieldFilter.fieldId == "Mail"){
					isFieldMatch = userInfoPtr->GetMail() == filterValue;
				}
				else if (userInfoPtr != nullptr && fieldFilter.fieldId == imtauth::UserIdentifiers::s_mailKeyColumn){
					isFieldMatch = imtauth::UserIdentifiers::CreateMailKey(userInfoPtr->GetMail()) == filterValue;
				}
				else if (userInfoPtr != nullptr && fieldFilter.fieldId == "PasswordHash"){
					isFieldMatch = QString::fromUtf8(userInfoPtr->GetPasswordHash()) == filterValue;
				}
				else if (sessionPtr != nullptr && fieldFilter.fieldId == "UserId"){
					isFieldMatch = QString::fromUtf8(sessionPtr->GetUserId()) == filterValue;
				}

				isMatch = isAnyField ? (isMatch || isFieldMatch) : (isMatch && isFieldMatch);
			}

			if (isMatch){
				retVal.append(objectId);
			}
		}

		return retVal.mid(offset, count);
	}

	// Runs once, right after the next object is read, while the reader is still inside the read
	mutable std::function<void()> m_afterLoadHook;

	// reimplemented (imtbase::IObjectCollection)
	virtual bool GetObjectData(const Id& objectId, DataPtr& dataPtr, const iprm::IParamsSet* dataConfigurationPtr = nullptr) const override
	{
		const bool retVal = imtbase::CObjectCollectionBase::GetObjectData(objectId, dataPtr, dataConfigurationPtr);
		if (m_afterLoadHook){
			const std::function<void()> hook = m_afterLoadHook;
			m_afterLoadHook = nullptr;
			hook();
		}

		return retVal;
	}

protected:
	// reimplemented (imtbase::CObjectCollectionBase)
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& typeId) const override
	{
		if (typeId == "UserVerification"){
			return new imtauth::CIdentifiableUserVerificationInfo;
		}

		if (typeId == "Session"){
			return new imtauth::CSessionInfo;
		}

		return new imtauth::CIdentifiableUserInfo;
	}
};


/**
	Keeps the sent codes instead of mailing them.
*/
class CTestCodeSenderComp:
			public icomp::CComponentBase,
			virtual public imtauth::IUserVerificationCodeSender
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestCodeSenderComp);
		I_REGISTER_INTERFACE(imtauth::IUserVerificationCodeSender);
	I_END_COMPONENT;

	// reimplemented (imtauth::IUserVerificationCodeSender)
	virtual bool SendCode(const imtauth::IUserInfo& userInfo, const QByteArray& verificationCode) const override
	{
		if (m_isFailing){
			return false;
		}

		m_codes.insert(userInfo.GetMail(), verificationCode);
		++m_sentCount;

		return true;
	}

	mutable QHash<QString, QByteArray> m_codes;
	mutable int m_sentCount = 0;
	bool m_isFailing = false;
};


/**
	The controller with its request handlers callable from the test.
*/
// Keeps the reported security events
class CRecordingAuditLogComp:
			public icomp::CComponentBase,
			virtual public imtauth::ISecurityAuditLog
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CRecordingAuditLogComp);
		I_REGISTER_INTERFACE(imtauth::ISecurityAuditLog);
	I_END_COMPONENT;

	virtual void ReportSecurityEvent(const Event& event) const override
	{
		m_events.append(event);
	}

	QList<Event> EventsOf(const QByteArray& eventId) const
	{
		QList<Event> retVal;
		for (const Event& event : m_events){
			if (event.eventId == eventId){
				retVal.append(event);
			}
		}

		return retVal;
	}

	mutable QList<Event> m_events;
};


class CTestUserControllerComp: public imtauthgql::CUserControllerComp
{
public:
	typedef imtauthgql::CUserControllerComp BaseClass;

	I_BEGIN_COMPONENT(CTestUserControllerComp);
	I_END_COMPONENT;

	using BaseClass::OnChangePassword;
	using BaseClass::OnSendEmailCode;
	using BaseClass::OnCheckEmailCode;
	using BaseClass::OnCheckEmail;
	using BaseClass::OnGetUserObjectId;
	using BaseClass::OnRegisterUser;
	using BaseClass::OnConfirmRegistration;
	using BaseClass::OnCheckSuperuserExists;
	using BaseClass::OnCreateSuperuser;
};


// The network between a desktop client and the server: a request reaches the GraphQL handler of the server
class CLoopbackGqlClientComp: public icomp::CComponentBase, virtual public imtclientgql::IGqlClient
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CLoopbackGqlClientComp)
		I_REGISTER_INTERFACE(imtclientgql::IGqlClient);
	I_END_COMPONENT

	const imtgql::IGqlRequestHandler* handlerPtr = nullptr;

	GqlResult SendRequest(GqlRequestPtr requestPtr, imtbase::IUrlParam* /*urlParamPtr*/) const override
	{
		const imtgql::CGqlRequest* gqlRequestPtr = dynamic_cast<const imtgql::CGqlRequest*>(requestPtr.GetPtr());
		if (handlerPtr == nullptr || gqlRequestPtr == nullptr){
			return {{}, EC_INVALID_REQUEST, QStringLiteral("Invalid loopback request")};
		}

		// Shaped as the GraphQL servlet answers
		QString errorMessage;
		const QJsonObject result = handlerPtr->CreateResponse(*gqlRequestPtr, errorMessage);
		QJsonObject root;
		if (result.isEmpty()){
			root.insert("errors", QJsonArray{QJsonObject{{"message", errorMessage}}});
		}
		else{
			const QJsonValue data = result.contains("data") ? result.value("data") : QJsonValue(result);
			root.insert("data", QJsonObject{{QString::fromUtf8(gqlRequestPtr->GetCommandId()), data}});
		}

		auto* responsePtr = new imtgql::CGqlResponse(requestPtr);
		responsePtr->SetResponseData(QJsonDocument(root).toJson(QJsonDocument::Compact));
		GqlResponsePtr retVal;
		retVal.SetPtr(responsePtr);

		return {retVal, EC_NONE, {}};
	}

	bool SendRequestNoWait(GqlRequestPtr /*requestPtr*/, imtbase::IUrlParam* /*urlParamPtr*/) const override
	{
		return false;
	}
};


class CTestApplicationInfoComp: public icomp::CComponentBase, virtual public ibase::IApplicationInfo
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CTestApplicationInfoComp)
		I_REGISTER_INTERFACE(ibase::IApplicationInfo);
	I_END_COMPONENT

	CTestApplicationInfoComp()
		:m_versionInfo(&m_versionedObject, false)
	{
	}

	// reimplemented (ibase::IApplicationInfo)
	QString GetApplicationAttribute(int /*attributeId*/, bool /*allowTranslation*/) const override
	{
		return QString();
	}

	int GetMainVersionId() const override
	{
		return 0;
	}

	const iser::IVersionInfo& GetVersionInfo() const override
	{
		return m_versionInfo;
	}

private:
	iprm::CIdParam m_versionedObject;
	iser::CMinimalVersionInfo m_versionInfo;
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


typedef icomp::TMakeComponentWrap<imtcrypt::CMD5HashCalculator, imtcrypt::IHashGenerator> CHashCalculatorComp;


/**
	Counts the password verifications of the hasher it passes the calls to, to compare the work of two answers.
*/
class CCountingPasswordHasherComp:
			public icomp::CComponentBase,
			virtual public imtcrypt::IPasswordHasher
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CCountingPasswordHasherComp);
		I_REGISTER_INTERFACE(imtcrypt::IPasswordHasher);
		I_ASSIGN(m_passwordHasherCompPtr, "PasswordHasher", "Hasher the calls are passed to", true, "PasswordHasher");
	I_END_COMPONENT;

	// reimplemented (imtcrypt::IPasswordHasher)
	virtual QByteArray HashPassword(const QByteArray& password) const override
	{
		return m_passwordHasherCompPtr->HashPassword(password);
	}

	virtual VerificationResult VerifyPassword(const QByteArray& login, const QByteArray& password, const QByteArray& storedHash) const override
	{
		++m_verificationCount;

		return m_passwordHasherCompPtr->VerifyPassword(login, password, storedHash);
	}

	mutable int m_verificationCount = 0;

private:
	I_REF(imtcrypt::IPasswordHasher, m_passwordHasherCompPtr);
};


QByteArray NewId()
{
	return QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
}


struct ChangeResult
{
	bool success = false;
	QString message;
	QStringList violatedRules;
};


/**
	Invitations selected like the SQL invitation table does, by the inviter; loads and removals can be made to fail.
*/
class CTestInvitationCollectionComp:
			public icomp::CComponentBase,
			public imtbase::CObjectCollectionBase
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestInvitationCollectionComp);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
		I_REGISTER_INTERFACE(imtbase::IObjectCollectionInfo);
		I_REGISTER_INTERFACE(imtbase::ICollectionInfo);
	I_END_COMPONENT;

	QSet<QByteArray> m_loadFailingIds;
	bool m_isRemovalFailing = false;
	mutable int m_iteratorCreations = 0;
	mutable imtbase::IComplexCollectionFilter::FilterExpression m_iteratorFilter;
	bool m_isIteratorReadFailing = false;
	bool m_isIteratorUnsupported = false;

	virtual int GetElementsCount(const iprm::IParamsSet* selectionParamsPtr = nullptr, ilog::IMessageConsumer* logPtr = nullptr) const override
	{
		return m_isIteratorReadFailing ? -1 : imtbase::CObjectCollectionBase::GetElementsCount(selectionParamsPtr, logPtr);
	}

	virtual imtbase::IObjectCollectionIterator* CreateObjectCollectionIterator(
				const QByteArray& objectId, int offset, int count, const iprm::IParamsSet* selectionParamsPtr) const override
	{
		++m_iteratorCreations;
		if (m_isIteratorUnsupported){
			return nullptr;
		}
		iprm::TParamsPtr<imtbase::IComplexCollectionFilter> filterPtr(selectionParamsPtr, "ComplexFilter", false);
		if (filterPtr.IsValid()){
			m_iteratorFilter = filterPtr->GetFilterExpression();
		}
		// Deliberately return every row to exercise the controller's exact in-memory match.
		return imtbase::CObjectCollectionBase::CreateObjectCollectionIterator(objectId, offset, count, selectionParamsPtr);
	}
	// reimplemented (imtbase::ICollectionInfo)
	virtual Ids GetElementIds(
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr,
				ilog::IMessageConsumer* logPtr = nullptr) const override
	{
		const Ids allIds = imtbase::CObjectCollectionBase::GetElementIds(0, -1, nullptr, logPtr);

		iprm::TParamsPtr<imtbase::IComplexCollectionFilter> complexFilterPtr(selectionParamsPtr, "ComplexFilter", false);
		if (!complexFilterPtr.IsValid()){
			return allIds.mid(offset, count);
		}

		Ids retVal;
		for (const QByteArray& objectId : allIds){
			DataPtr dataPtr;
			if (!imtbase::CObjectCollectionBase::GetObjectData(objectId, dataPtr)){
				continue;
			}

			const imtauth::ITenantInvitation* invitationPtr = dynamic_cast<const imtauth::ITenantInvitation*>(dataPtr.GetPtr());
			if (complexFilterPtr->GetFilterExpression().logicalOperation == imtbase::IComplexCollectionFilter::LO_OR){
				// Deliberately ignore multi-column filters; the fallback decides which rows are exact matches.
				retVal.append(objectId);
				continue;
			}
			bool isMatch = invitationPtr != nullptr;
			for (const imtbase::IComplexCollectionFilter::FieldFilter& fieldFilter : complexFilterPtr->GetFilterExpression().fieldFilters){
				isMatch = isMatch && fieldFilter.fieldId == "InvitedByUserId"
							&& QString::fromUtf8(invitationPtr->GetInvitedByUserId()) == fieldFilter.filterValue.toString();
			}

			if (isMatch){
				retVal.append(objectId);
			}
		}

		return retVal.mid(offset, count);
	}

	// reimplemented (imtbase::IObjectCollection)
	virtual bool GetObjectData(const Id& objectId, DataPtr& dataPtr, const iprm::IParamsSet* dataConfigurationPtr = nullptr) const override
	{
		if (m_loadFailingIds.contains(objectId)){
			return false;
		}

		return imtbase::CObjectCollectionBase::GetObjectData(objectId, dataPtr, dataConfigurationPtr);
	}

	virtual bool RemoveElements(const Ids& elementIds, const imtbase::IOperationContext* operationContextPtr = nullptr) override
	{
		if (m_isRemovalFailing){
			return false;
		}

		return imtbase::CObjectCollectionBase::RemoveElements(elementIds, operationContextPtr);
	}

protected:
	// reimplemented (imtbase::CObjectCollectionBase)
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& /*typeId*/) const override
	{
		return new imtauth::CIdentifiableTenantInvitation;
	}
};


/**
	One organization created by a user, whose reads can be made to fail.
*/
class CTestTenantManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestTenantManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantManager);
	I_END_COMPONENT;

	QByteArray m_creatorId;
	QByteArray m_tenantId = NewId();
	bool m_isSelectionFailing = false;
	bool m_isLoadFailing = false;

	// reimplemented (imtauth::ITenantManager)
	virtual QByteArrayList GetTenantIds() const override { return {m_tenantId}; }
	virtual imtauth::ITenantInfoUniquePtr GetTenant(const QByteArray& tenantId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = !m_isLoadFailing;
		}
		if (m_isLoadFailing || tenantId != m_tenantId){
			return imtauth::ITenantInfoUniquePtr();
		}

		imtauth::ITenantInfoUniquePtr retVal(new imtauth::CIdentifiableTenantInfo);
		retVal->SetCreatorId(m_creatorId);
		retVal->SetOwnerId(NewId());

		return retVal;
	}
	virtual QByteArrayList GetOwnedOrCreatedTenantIds(const QByteArray& userId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = !m_isSelectionFailing;
		}

		return !m_isSelectionFailing && userId == m_creatorId ? QByteArrayList({m_tenantId}) : QByteArrayList();
	}
	virtual QByteArrayList GetChildTenantIds(const QByteArray& /*tenantId*/, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return QByteArrayList();
	}
	virtual QByteArrayList FindTenantIdsByName(const QString& /*tenantName*/) const override { return QByteArrayList(); }
	virtual QByteArrayList GetTenantPermissions(const QByteArray& /*tenantId*/) const override { return QByteArrayList(); }
	virtual QByteArray CreateTenant(const QString& /*tenantName*/, const QString& /*description*/, const QByteArray& /*ownerId*/, const QByteArray& /*creatorId*/, const QByteArray& /*parentTenantId*/) override { return QByteArray(); }
	virtual QByteArray CreatePartnerTenant(
				const QByteArray& /*tenantId*/,
				const QString& /*tenantName*/,
				const QString& /*description*/,
				const QByteArray& /*ownerId*/,
				const QByteArray& /*creatorTenantId*/,
				const QByteArrayList& /*permissions*/) override { return QByteArray(); }
	virtual bool RemoveTenant(const QByteArray& /*tenantId*/) override { return false; }
	virtual bool UpdateTenant(const QByteArray& /*tenantId*/, const QString& /*tenantName*/, const QString& /*description*/, const QByteArray& /*ownerId*/, bool /*updateOwner*/) override { return false; }
	virtual bool SetTenantActive(const QByteArray& /*tenantId*/, bool /*isActive*/) override { return false; }
	virtual bool SetTenantPermissions(const QByteArray& /*tenantId*/, const QByteArrayList& /*permissions*/) override { return false; }
	virtual QByteArray GetSystemTenantId() const override { return QByteArray(); }
	virtual bool EnsureSystemTenant() override { return false; }
};


/**
	The user collection controller with its removal check callable from the test.
*/
class CTestUserCollectionControllerComp: public imtauthgql::CUserCollectionControllerComp
{
public:
	typedef imtauthgql::CUserCollectionControllerComp BaseClass;

	I_BEGIN_COMPONENT(CTestUserCollectionControllerComp);
	I_END_COMPONENT;

	using BaseClass::OnAfterRemoveElements;
	using BaseClass::OnBeforeRemoveElements;
};


class CRemovalFixture
{
public:
	CRemovalFixture()
	{
		users->InitComponent();
		invitations->InitComponent();
		tenants->InitComponent();
		controller->SetRef("ObjectCollection", users);
		controller->SetRef("InvitationCollection", invitations);
		controller->SetRef("TenantManager", tenants);
		controller->InitComponent();
	}

	QByteArray AddInvitation(const QByteArray& invitedByUserId, const QByteArray& targetUserId = QByteArray(), const QByteArray& revokedByUserId = QByteArray())
	{
		const QByteArray invitationId = NewId();

		imtauth::CIdentifiableTenantInvitation invitation;
		invitation.SetObjectUuid(invitationId);
		invitation.SetUserId(targetUserId.isEmpty() ? NewId() : targetUserId);
		invitation.SetTenantId(NewId());
		invitation.SetInvitedByUserId(invitedByUserId);
		invitation.SetRevokedByUserId(revokedByUserId);
		invitations->InsertNewObject("TenantInvitation", QString(), QString(), &invitation, invitationId);

		return invitationId;
	}

	// The removed users are stored: the removal reads each of them first
	bool RemoveUsers(const QByteArrayList& userIds, QString& errorMessage)
	{
		for (const QByteArray& userId : userIds){
			imtauth::CIdentifiableUserInfo user;
			user.SetObjectUuid(userId);
			users->InsertNewObject("User", QString(), QString(), &user, userId);
		}

		return controller->OnBeforeRemoveElements(userIds, imtgql::CGqlRequest(), errorMessage);
	}

	icomp::TSimSharedComponentPtr<CTestUserCollectionComp> users;
	icomp::TSimSharedComponentPtr<CTestInvitationCollectionComp> invitations;
	icomp::TSimSharedComponentPtr<CTestTenantManagerComp> tenants;
	icomp::TSimSharedComponentPtr<CTestUserCollectionControllerComp> controller;
};


class CFixture
{
public:
	/**
		\param withPasswordHasher	Hash new passwords salted (PBKDF2) as a configured server does; without it only the
									hashes of the older format are made and compared.
		\param withPasswordHashStore	Renew old hashes at sign-in through the user collection as the password hash store.
		\param withSharedPendingStore	Give the controllers one store of the registrations that wait for their code, as a server
									does for its workers; without it each controller keeps its own.
		\param withSetupToken		Require the setup token to create the superuser.
		\param withLockoutAndPolicy	Limit the attempts (3), make assigned passwords temporary (7 days), offer a second factor.
	*/
	explicit CFixture(
				bool withPasswordHasher = false,
				bool withPasswordHashStore = true,
				bool withSharedPendingStore = false,
				bool withSetupToken = false,
				bool withLockoutAndPolicy = false)
	{
		users->InitComponent();
		hashCalculator->InitComponent();
		codeSender->InitComponent();

		if (withPasswordHasher){
			passwordHasher->SetIntAttr("Iterations", imtcrypt::CPasswordHasher::MIN_ITERATIONS);
			passwordHasher->SetRef("LegacyHashGenerator", hashCalculator);
			passwordHasher->InitComponent();

			countingPasswordHasher->SetRef("PasswordHasher", passwordHasher);
			countingPasswordHasher->InitComponent();

			credentials->SetRef("PasswordHasher", countingPasswordHasher);
		}

		if (withPasswordHashStore){
			credentials->SetRef("PasswordHashStore", users);
		}

		credentials->SetRef("HashCalculator", hashCalculator);
		credentials->SetRef("UserCollection", users);
		credentials->InitComponent();

		verifications->InitComponent();
		verification->SetRef("UserVerificationCollection", verifications);
		verification->SetIntAttr("CodeValidityPeriod", 180);
		verification->InitComponent();

		sessions->InitComponent();
		registrationCodeSender->InitComponent();
		noticeSender->InitComponent();
		audit->InitComponent();
		mfa->InitComponent();
		lockout->SetIntAttr("MaxFailedAttempts", 3);
		lockout->SetIntAttr("FailedAttemptsPeriod", 300);
		lockout->SetIntAttr("LockoutDuration", 900);
		lockout->InitComponent();
		policy->SetBoolAttr("TemporaryAssignedPasswords", true);
		policy->SetIntAttr("TemporaryPasswordLifetime", 7);
		policy->SetRef("HashCalculator", hashCalculator);
		policy->InitComponent();
		if (withSetupToken){
			setupToken->SetStringAttr("FilePath", setupDirectory.filePath("setup-token.txt"));
			setupToken->InitComponent();
		}

		if (withSharedPendingStore){
			pendingStore->InitComponent();
		}

		isPendingStoreShared = withSharedPendingStore;
		isPasswordHasherSet = withPasswordHasher;
		isSetupTokenSet = withSetupToken;
		isLockoutAndPolicySet = withLockoutAndPolicy;

		WireController(controller);
	}

	/**
		Makes another request handler of the same server: everything is shared with the first one, as the trees
		of the workers share the collections, and the registrations that wait for their code only if the store is shared.
	*/
	void AddWorker()
	{
		WireController(worker);
	}

	QByteArray AddUser(const QByteArray& login, const QString& password, const QByteArray& externalSystemId = QByteArray(), const QByteArray& productId = QByteArray())
	{
		const QByteArray objectId = NewId();

		imtauth::CIdentifiableUserInfo user;
		user.SetObjectUuid(objectId);
		user.SetId(login);
		user.SetName(QString::fromUtf8(login));
		user.SetMail(Mail(login));
		user.SetPasswordHash(Hash(login, password));
		if (!productId.isEmpty()){
			user.SetLocalPermissions(productId, {QByteArrayLiteral("/Read")});
		}
		if (!externalSystemId.isEmpty()){
			imtauth::IUserInfo::SystemInfo systemInfo;
			systemInfo.systemId = externalSystemId;
			systemInfo.systemName = QString::fromUtf8(externalSystemId);
			user.AddToSystem(systemInfo);
		}

		users->InsertNewObject("User", QString(), QString(), &user, objectId);

		return objectId;
	}

	static QString Mail(const QByteArray& login)
	{
		return QString::fromUtf8(login) + QStringLiteral("@test.local");
	}

	QByteArray Hash(const QByteArray& login, const QString& password)
	{
		return hashCalculator->GenerateHash(login + password.toUtf8());
	}

	bool HasPassword(const QByteArray& login, const QString& password)
	{
		return static_cast<imtauth::ICredentialController&>(credentials.GetImpl()).CheckCredential(login, password.toUtf8());
	}

	QByteArray StoredHash(const QByteArray& objectId)
	{
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!users->GetObjectData(objectId, dataPtr)){
			return QByteArray();
		}

		const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());

		return (userInfoPtr != nullptr) ? userInfoPtr->GetPasswordHash() : QByteArray();
	}

	const imtauth::IUserInfo* StoredUser(const QByteArray& objectId, imtbase::IObjectCollection::DataPtr& dataPtr)
	{
		if (!users->GetObjectData(objectId, dataPtr)){
			return nullptr;
		}

		return dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
	}

	QByteArray passwordSender;
	QByteArray passwordTenant;
	QByteArrayList passwordBoundary;
	imtgql::IGqlContext::PrincipalKind passwordPrincipal = imtgql::IGqlContext::PK_USER;

	ChangeResult ChangePassword(
				const QByteArray& login,
				const QString& oldPassword,
				const QString& newPassword,
				const QString& verificationCode = QString(),
				const imtauth::IUserInfo* requestUserPtr = nullptr,
				const QByteArray& verifiedUserId = QByteArray(),
				const QString& mfaCode = QString())
	{
		imtgql::CGqlParamObject input;
		input.InsertParam("login", QVariant(login));
		if (!mfaCode.isEmpty()){
			input.InsertParam("mfaCode", QVariant(mfaCode));
		}
		if (!oldPassword.isEmpty()){
			input.InsertParam("oldPassword", QVariant(oldPassword));
		}
		input.InsertParam("newPassword", QVariant(newPassword));
		if (!verificationCode.isEmpty()){
			input.InsertParam("verificationCode", QVariant(verificationCode));
		}

		imtgql::CGqlRequest request;
		SetupRequest(request, "ChangePassword", input, requestUserPtr, verifiedUserId);

		QString errorMessage;
		const sdl::V1_0::imtauth::CChangePasswordGqlRequest changeRequest(request, false);
		const sdl::V1_0::imtauth::CChangePasswordPayload payload = controller->OnChangePassword(changeRequest, request, errorMessage);

		ChangeResult retVal;
		retVal.success = payload.success.has_value() && *payload.success;
		retVal.message = payload.message.has_value() ? *payload.message : QString();
		if (payload.violatedRules.has_value()){
			retVal.violatedRules = payload.violatedRules->ToList();
		}

		return retVal;
	}

	sdl::V1_0::imtauth::CSendEmailCodePayload SendEmailCode(const QByteArray& loginOrEmail)
	{
		imtgql::CGqlParamObject input;
		input.InsertParam("login", QVariant(loginOrEmail));

		imtgql::CGqlRequest request;
		SetupRequest(request, "SendEmailCode", input);

		QString errorMessage;
		const sdl::V1_0::imtauth::CSendEmailCodeGqlRequest sendRequest(request, false);

		return controller->OnSendEmailCode(sendRequest, request, errorMessage);
	}

	bool CheckEmailCode(const QByteArray& loginOrEmail, const QString& code)
	{
		imtgql::CGqlParamObject input;
		input.InsertParam("login", QVariant(loginOrEmail));
		input.InsertParam("code", QVariant(code));

		imtgql::CGqlRequest request;
		SetupRequest(request, "CheckEmailCode", input);

		QString errorMessage;
		const sdl::V1_0::imtauth::CCheckEmailCodeGqlRequest checkRequest(request, false);
		const sdl::V1_0::imtauth::CCheckEmailCodePayload payload = controller->OnCheckEmailCode(checkRequest, request, errorMessage);

		return payload.correctCode.has_value() && *payload.correctCode;
	}

	QByteArray GetUserObjectId(const QByteArray& login, const imtauth::IUserInfo* requestUserPtr = nullptr, const QByteArray& requestUserId = QByteArray())
	{
		imtgql::CGqlParamObject input;
		input.InsertParam("login", QVariant(login));

		imtgql::CGqlRequest request;
		SetupRequest(request, "GetUserObjectId", input, requestUserPtr, requestUserId);

		QString errorMessage;
		const sdl::V1_0::imtauth::CGetUserObjectIdGqlRequest objectIdRequest(request, false);
		const sdl::V1_0::imtauth::CUserObjectId payload = controller->OnGetUserObjectId(objectIdRequest, request, errorMessage);

		return payload.objectId.has_value() ? *payload.objectId : QByteArray();
	}

	sdl::V1_0::imtauth::CCheckEmailPayload CheckEmail(const QString& email)
	{
		imtgql::CGqlParamObject input;
		input.InsertParam("email", QVariant(email));

		imtgql::CGqlRequest request;
		SetupRequest(request, "CheckEmail", input);

		QString errorMessage;
		const sdl::V1_0::imtauth::CCheckEmailGqlRequest checkRequest(request, false);

		return controller->OnCheckEmail(checkRequest, request, errorMessage);
	}

	QString SentCode(const QByteArray& login)
	{
		return QString::fromUtf8(codeSender->m_codes.value(Mail(login)));
	}

	int SentCount()
	{
		return codeSender->m_sentCount;
	}

	QByteArray AddSession(const QByteArray& userObjectId)
	{
		const QByteArray sessionId = NewId();

		imtauth::CSessionInfo session;
		session.SetUserId(userObjectId);
		session.SetToken(sessionId);

		sessions->InsertNewObject("Session", QString(), QString(), &session, sessionId);

		return sessionId;
	}

	bool HasSession(const QByteArray& sessionId)
	{
		return sessions->GetElementIds().contains(sessionId);
	}

	sdl::V1_0::imtauth::CRegisterUserPayload Register(const QByteArray& login, const QString& mail, const QString& password, QString& errorMessage)
	{
		imtgql::CGqlParamObject userData;
		userData.InsertParam("username", QVariant(login));
		userData.InsertParam("name", QVariant(QString::fromUtf8(login)));
		userData.InsertParam("email", QVariant(mail));
		userData.InsertParam("password", QVariant(password));

		imtgql::CGqlParamObject input;
		input.InsertParam("userData", userData);
		input.InsertParam("productId", QVariant(QByteArrayLiteral("Puma")));

		imtgql::CGqlRequest request;
		SetupRequest(request, "RegisterUser", input);

		const sdl::V1_0::imtauth::CRegisterUserGqlRequest registerRequest(request, false);

		return controller->OnRegisterUser(registerRequest, request, errorMessage);
	}

	sdl::V1_0::imtauth::CConfirmRegistrationPayload ConfirmRegistration(const QByteArray& registrationId, const QString& code, bool isOnWorker = false)
	{
		imtgql::CGqlParamObject input;
		input.InsertParam("registrationId", QVariant(registrationId));
		input.InsertParam("code", QVariant(code));

		imtgql::CGqlRequest request;
		SetupRequest(request, "ConfirmRegistration", input);

		QString errorMessage;
		const sdl::V1_0::imtauth::CConfirmRegistrationGqlRequest confirmRequest(request, false);

		return isOnWorker
					? worker->OnConfirmRegistration(confirmRequest, request, errorMessage)
					: controller->OnConfirmRegistration(confirmRequest, request, errorMessage);
	}

	int CountUsers(const QByteArray& login)
	{
		int retVal = 0;
		for (const QByteArray& objectId : users->GetElementIds()){
			imtbase::IObjectCollection::DataPtr dataPtr;
			const imtauth::IUserInfo* userInfoPtr = StoredUser(objectId, dataPtr);
			if (userInfoPtr != nullptr && userInfoPtr->GetId() == login){
				++retVal;
			}
		}

		return retVal;
	}

	void WireController(icomp::TSimSharedComponentPtr<CTestUserControllerComp>& target)
	{
		if (isPasswordHasherSet){
			target->SetRef("PasswordHasher", passwordHasher);
		}

		if (isPendingStoreShared){
			target->SetRef("PendingConfirmationStore", pendingStore);
		}

		target->SetRef("UserVerificationController", verification);
		target->SetRef("UserCollection", users);
		target->SetRef("HashCalculator", hashCalculator);
		target->SetRef("CredentialController", credentials);
		target->SetFactory("UserFactory", &userFactory);
		target->SetRef("UserVerificationCodeSender", codeSender);
		target->SetRef("SessionCollection", sessions);
		target->SetRef("RegistrationCodeSender", registrationCodeSender);
		target->SetRef("RegistrationNoticeSender", noticeSender);
		target->SetRef("SecurityAuditLog", audit);

		if (isSetupTokenSet){
			target->SetRef("SetupToken", setupToken);
		}

		if (isLockoutAndPolicySet){
			target->SetRef("AccountLockoutController", lockout);
			target->SetRef("PasswordPolicy", policy);
			target->SetRef("MfaManager", mfa);
		}

		target->InitComponent();
	}

	static QString WrongCode(const QString& code)
	{
		return code == QStringLiteral("000000") ? QStringLiteral("111111") : QStringLiteral("000000");
	}

	icomp::TSimSharedComponentPtr<CTestUserCollectionComp> users;
	icomp::TSimSharedComponentPtr<CHashCalculatorComp> hashCalculator;
	icomp::TSimSharedComponentPtr<imtcrypt::CPasswordHasherComp> passwordHasher;
	icomp::TSimSharedComponentPtr<CCountingPasswordHasherComp> countingPasswordHasher;
	icomp::TSimSharedComponentPtr<CTestCodeSenderComp> codeSender;
	icomp::TSimSharedComponentPtr<imtauth::CCredentialControllerComp> credentials;
	icomp::TSimSharedComponentPtr<CTestUserCollectionComp> verifications;
	icomp::TSimSharedComponentPtr<imtauth::CUserVerificationControllerComp> verification;
	icomp::TSimComponentsFactory<imtauth::CUserInfoComp> userFactory;
	icomp::TSimSharedComponentPtr<CTestUserCollectionComp> sessions;
	icomp::TSimSharedComponentPtr<CTestCodeSenderComp> registrationCodeSender;
	icomp::TSimSharedComponentPtr<CTestCodeSenderComp> noticeSender;
	icomp::TSimSharedComponentPtr<CTestUserControllerComp> controller;
	icomp::TSimSharedComponentPtr<CTestUserControllerComp> worker;
	icomp::TSimSharedComponentPtr<imtauth::CPendingConfirmationStoreComp> pendingStore;
	icomp::TSimSharedComponentPtr<CRecordingAuditLogComp> audit;
	icomp::TSimSharedComponentPtr<imtauth::CAccountLockoutControllerComp> lockout;
	icomp::TSimSharedComponentPtr<imtauth::CPasswordPolicyControllerComp> policy;
	icomp::TSimSharedComponentPtr<CTestMfaManagerComp> mfa;
	QTemporaryDir setupDirectory;
	icomp::TSimSharedComponentPtr<imtauth::CSetupTokenComp> setupToken;

	bool isPendingStoreShared = false;
	bool isPasswordHasherSet = false;
	bool isSetupTokenSet = false;
	bool isLockoutAndPolicySet = false;

	QByteArray StoredSetupToken()
	{
		return static_cast<const imtauth::ISetupTokenController&>(setupToken.GetImpl()).ReadSetupToken();
	}

	sdl::V1_0::imtauth::ExistsStatus CheckSuperuserExists(bool* setupTokenRequiredPtr = nullptr)
	{
		imtgql::CGqlParamObject input;
		imtgql::CGqlRequest request;
		SetupRequest(request, "CheckSuperuserExists", input);
		QString errorMessage;
		const sdl::V1_0::imtauth::CCheckSuperuserExistsGqlRequest checkRequest(request, false);
		const sdl::V1_0::imtauth::CCheckSuperuserPayload payload = controller->OnCheckSuperuserExists(checkRequest, request, errorMessage);

		if (setupTokenRequiredPtr != nullptr){
			*setupTokenRequiredPtr = payload.setupTokenRequired.has_value() && *payload.setupTokenRequired;
		}

		return payload.status.has_value() ? *payload.status : sdl::V1_0::imtauth::ExistsStatus::UNKNOWN;
	}

	bool CreateSuperuser(const QString& mail, const QString& password, const QByteArray& setupTokenValue = QByteArray())
	{
		imtgql::CGqlParamObject input;
		input.InsertParam("name", QVariant(QStringLiteral("Administrator")));
		input.InsertParam("mail", QVariant(mail));
		input.InsertParam("password", QVariant(password));
		if (!setupTokenValue.isEmpty()){
			input.InsertParam("setupToken", QVariant(QString::fromUtf8(setupTokenValue)));
		}
		imtgql::CGqlRequest request;
		SetupRequest(request, "CreateSuperuser", input);
		QString errorMessage;
		const sdl::V1_0::imtauth::CCreateSuperuserGqlRequest createRequest(request, false);
		const sdl::V1_0::imtauth::CCreateSuperuserPayload payload = controller->OnCreateSuperuser(createRequest, request, errorMessage);

		return payload.success.has_value() && *payload.success;
	}

private:
	void SetupRequest(
				imtgql::CGqlRequest& request,
				const QByteArray& commandId,
				const imtgql::CGqlParamObject& input,
				const imtauth::IUserInfo* requestUserPtr = nullptr,
				const QByteArray& requestUserId = QByteArray())
	{
		request.SetCommandId(commandId);
		request.AddParam("input", input);

		if (requestUserPtr != nullptr){
			imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
			contextPtr->SetProductId("Puma");
			contextPtr->SetUserInfo(requestUserPtr);
			contextPtr->SetUserId(requestUserId);
			if (commandId == "ChangePassword" && !passwordSender.isEmpty()){
				contextPtr->SetServerProductId(passwordSender);
				contextPtr->SetTenantId(passwordTenant);
				contextPtr->SetPrincipalKind(passwordPrincipal);
				contextPtr->SetPermissionBoundary(passwordBoundary);
			}
			request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));
		}
	}
};


/**
	A desktop client of the fixture's server: RemoteSuperuserController with the login window's view of the setup.
*/
class CRemoteSetupClient
{
public:
	/**
		\param readsLocalToken	The client runs on the machine of the server and reads the token from its file.
	*/
	CRemoteSetupClient(CFixture& fixture, bool readsLocalToken)
	{
		network->handlerPtr = &*fixture.controller;
		network->InitComponent();
		applicationInfo->InitComponent();

		remote->SetRef("ApiClient", network);
		remote->SetRef("ApplicationInfo", applicationInfo);
		remote->SetStringAttr("SuperuserMail", QStringLiteral("admin@test.local"));
		if (readsLocalToken){
			remote->SetRef("SetupToken", fixture.setupToken);
		}
		remote->InitComponent();
	}

	const imtauth::ISuperuserSetupController& Setup()
	{
		return remote.GetImpl();
	}

	const imtauth::ISuperuserController& Controller()
	{
		return remote.GetImpl();
	}

	icomp::TSimSharedComponentPtr<CLoopbackGqlClientComp> network;
	icomp::TSimSharedComponentPtr<CTestApplicationInfoComp> applicationInfo;
	icomp::TSimSharedComponentPtr<imtauthgql::CRemoteSuperuserControllerComp> remote;
};


} // anonymous namespace


// Salted password hashes

void CUserControllerTest::testCredential_LegacyHashIsRenewedAtSignIn()
{
	CFixture fixture(true);
	const QByteArray objectId = fixture.AddUser("alice", "Old_Pass_1");
	const QByteArray legacyHash = fixture.Hash("alice", "Old_Pass_1");
	QCOMPARE(fixture.StoredHash(objectId), legacyHash);

	// A wrong password changes nothing
	QVERIFY(!fixture.HasPassword("alice", "Wrong_Pass_1"));
	QCOMPARE(fixture.StoredHash(objectId), legacyHash);

	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));
	const QByteArray renewedHash = fixture.StoredHash(objectId);
	QVERIFY(renewedHash.startsWith("$pbkdf2-sha256$i=100000$"));

	// The same password in a new format is no password change
	imtbase::IObjectCollection::DataPtr dataPtr;
	const imtauth::IUserInfo* userInfoPtr = fixture.StoredUser(objectId, dataPtr);
	QVERIFY(userInfoPtr != nullptr);
	QVERIFY(userInfoPtr->GetPasswordHistory().isEmpty());
	QVERIFY(!userInfoPtr->GetPasswordChangedAt().isValid());

	// The renewed hash is used from now on and kept
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));
	QCOMPARE(fixture.StoredHash(objectId), renewedHash);
	QVERIFY(!fixture.HasPassword("alice", "Wrong_Pass_1"));
	QCOMPARE(fixture.users->m_replacedHashCount, 1);
}


void CUserControllerTest::testCredential_LegacyHashIsKeptWithoutStore()
{
	CFixture fixture(true, false);
	const QByteArray objectId = fixture.AddUser("alice", "Old_Pass_1");
	const QByteArray legacyHash = fixture.Hash("alice", "Old_Pass_1");

	// Without a store that also replaces it in the retained revisions the old hash is kept, and still works
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));
	QCOMPARE(fixture.StoredHash(objectId), legacyHash);
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));
	QCOMPARE(fixture.users->m_replacedHashCount, 0);
}


void CUserControllerTest::testCredential_UnknownOrEmptyIsRefused()
{
	CFixture fixture(true);
	fixture.AddUser("alice", "Old_Pass_1");

	QVERIFY(!fixture.HasPassword("nobody", "Old_Pass_1"));
	QVERIFY(!fixture.HasPassword("alice", QString()));
	QVERIFY(!fixture.HasPassword(QByteArray(), "Old_Pass_1"));

	// The hash itself is not a password
	QVERIFY(!fixture.HasPassword("alice", QString::fromUtf8(fixture.Hash("alice", "Old_Pass_1"))));
}


void CUserControllerTest::testChangePassword_StoresSaltedHash()
{
	CFixture fixture(true);
	const QByteArray objectId = fixture.AddUser("alice", "Old_Pass_1");

	const ChangeResult result = fixture.ChangePassword("alice", "Old_Pass_1", "New_Pass_2");
	QVERIFY2(result.success, qPrintable(result.message));

	const QByteArray storedHash = fixture.StoredHash(objectId);
	QVERIFY(storedHash.startsWith("$pbkdf2-sha256$"));
	QVERIFY(storedHash != fixture.Hash("alice", "New_Pass_2"));
	QVERIFY(fixture.HasPassword("alice", "New_Pass_2"));
	QVERIFY(!fixture.HasPassword("alice", "Old_Pass_1"));
}


// Change with the old password

void CUserControllerTest::testChangeWithOldPassword_Succeeds()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");

	const ChangeResult result = fixture.ChangePassword("alice", "Old_Pass_1", "New_Pass_2");
	QVERIFY2(result.success, qPrintable(result.message));
	QVERIFY(fixture.HasPassword("alice", "New_Pass_2"));
	QVERIFY(!fixture.HasPassword("alice", "Old_Pass_1"));
	QCOMPARE(fixture.SentCount(), 0);
}


void CUserControllerTest::testChangeWithWrongOldPassword_IsRefused()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");

	const ChangeResult result = fixture.ChangePassword("alice", "Wrong_Pass", "New_Pass_2");
	QVERIFY(!result.success);
	QCOMPARE(result.violatedRules, QStringList({"InvalidCredentials"}));
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));
}


void CUserControllerTest::testWrongOldPasswords_LockTheAccount()
{
	CFixture fixture(false, true, false, false, true);
	fixture.AddUser("alice", "Old_Pass_1");

	// By the e-mail too: the attempts count for the account, however it is named
	QCOMPARE(fixture.ChangePassword("alice", "Wrong_Pass_1", "New_Pass_2").violatedRules, QStringList("InvalidCredentials"));
	QCOMPARE(fixture.ChangePassword(CFixture::Mail("alice").toUtf8(), "Wrong_Pass_2", "New_Pass_2").violatedRules, QStringList("InvalidCredentials"));
	QCOMPARE(fixture.ChangePassword("alice", "Wrong_Pass_3", "New_Pass_2").violatedRules, QStringList("InvalidCredentials"));
	QCOMPARE(fixture.audit->EventsOf(imtauth::SecurityAuditEvents::s_passwordVerification).size(), 3);

	// Locked for the sign-in as well, and the right password is not told from a wrong one
	const imtauth::IAccountLockoutController& lockout = static_cast<const imtauth::IAccountLockoutController&>(fixture.lockout.GetImpl());
	QVERIFY(lockout.IsAccountLocked("alice"));
	QCOMPARE(fixture.ChangePassword("alice", "Old_Pass_1", "New_Pass_2").violatedRules, QStringList("AccountLocked"));
	QCOMPARE(fixture.ChangePassword("alice", "Wrong_Pass_1", "New_Pass_2").violatedRules, QStringList("AccountLocked"));
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));
}


void CUserControllerTest::testWrongOldPasswords_LockAnUnknownAccountAlike()
{
	CFixture fixture(false, true, false, false, true);

	for (int i = 0; i < 3; ++i){
		QCOMPARE(fixture.ChangePassword("nobody", "Any_Pass_1", "New_Pass_2").violatedRules, QStringList("InvalidCredentials"));
	}

	QCOMPARE(fixture.ChangePassword("nobody", "Any_Pass_1", "New_Pass_2").violatedRules, QStringList("AccountLocked"));
}


void CUserControllerTest::testWrongOldPassword_OfAnotherSignedInUserDoesNotCount()
{
	CFixture fixture(false, true, false, false, true);
	const QByteArray malloryId = fixture.AddUser("mallory", "Old_Pass_2");
	fixture.AddUser("alice", "Old_Pass_1");

	imtauth::CUserInfo mallory;
	mallory.SetId("mallory");

	// Refused before the password is checked: nothing is learned, so nobody can lock another account this way
	for (int i = 0; i < 5; ++i){
		QVERIFY(!fixture.ChangePassword("alice", "Wrong_Pass_1", "New_Pass_2", QString(), &mallory, malloryId).success);
	}

	QVERIFY(fixture.ChangePassword("alice", "Old_Pass_1", "New_Pass_2").success);
}


void CUserControllerTest::testLockedAccount_IsRecoveredAndResetAnyway()
{
	CFixture fixture(false, true, false, false, true);
	fixture.AddUser("alice", "Old_Pass_1");
	for (int i = 0; i < 3; ++i){
		fixture.ChangePassword("alice", "Wrong_Pass_1", "New_Pass_2");
	}

	fixture.SendEmailCode("alice");
	const ChangeResult recovered = fixture.ChangePassword("alice", QString(), "Recovered_1", fixture.SentCode("alice"));
	QVERIFY2(recovered.success, qPrintable(recovered.message));

	CAdminUserInfo admin;
	admin.SetId("su");
	const ChangeResult reset = fixture.ChangePassword("alice", QString(), "Reset_Pass_1", QString(), &admin);
	QVERIFY2(reset.success, qPrintable(reset.message));
}


void CUserControllerTest::testAdminReset_IsTemporaryForAnotherUserOnly()
{
	CFixture fixture(false, true, false, false, true);
	const QByteArray aliceId = fixture.AddUser("alice", "Old_Pass_1");
	const QByteArray suId = fixture.AddUser("su", "Su_Pass_1");
	CAdminUserInfo admin;
	admin.SetId("su");

	imtbase::IObjectCollection::DataPtr dataPtr;
	QVERIFY(fixture.ChangePassword("alice", QString(), "Reset_Pass_1", QString(), &admin).success);
	QVERIFY(fixture.StoredUser(aliceId, dataPtr)->MustChangePassword());

	// The user may not keep the password of the administrator
	QCOMPARE(fixture.ChangePassword("alice", "Reset_Pass_1", "Reset_Pass_1").violatedRules, QStringList("PasswordReused"));
	QVERIFY(fixture.ChangePassword("alice", "Reset_Pass_1", "Own_Pass_1").success);
	QVERIFY(!fixture.StoredUser(aliceId, dataPtr)->MustChangePassword());

	QVERIFY(fixture.ChangePassword("su", QString(), "Su_Pass_2", QString(), &admin).success);
	QVERIFY(!fixture.StoredUser(suId, dataPtr)->MustChangePassword());
}


void CUserControllerTest::testExpiredTemporaryPassword_IsRefusedButRecovered()
{
	CFixture fixture(false, true, false, false, true);

	const QByteArray objectId = NewId();
	imtauth::CIdentifiableUserInfo user;
	user.SetObjectUuid(objectId);
	user.SetId("alice");
	user.SetMail(CFixture::Mail("alice"));
	user.SetPasswordHash(fixture.Hash("alice", "Temp_Pass_1"));
	user.SetPasswordChangedAt(QDateTime::currentDateTimeUtc().addDays(-8));
	user.SetMustChangePassword(true);
	fixture.users->InsertNewObject("User", QString(), QString(), &user, objectId);

	QCOMPARE(fixture.ChangePassword("alice", "Temp_Pass_1", "Own_Pass_1").violatedRules, QStringList("TemporaryPasswordExpired"));
	QVERIFY(fixture.HasPassword("alice", "Temp_Pass_1"));

	fixture.SendEmailCode("alice");
	const ChangeResult recovered = fixture.ChangePassword("alice", QString(), "Own_Pass_1", fixture.SentCode("alice"));
	QVERIFY2(recovered.success, qPrintable(recovered.message));
}


void CUserControllerTest::testSecondFactor_IsNeededWithTheOldPassword()
{
	CFixture fixture(false, true, false, false, true);
	const QByteArray aliceId = fixture.AddUser("alice", "Old_Pass_1");
	fixture.mfa->m_enrolledUserIds << aliceId;

	// Told only to whoever knows the password
	QCOMPARE(fixture.ChangePassword("alice", "Wrong_Pass_1", "New_Pass_2").violatedRules, QStringList("InvalidCredentials"));
	QCOMPARE(fixture.ChangePassword("alice", "Old_Pass_1", "New_Pass_2").violatedRules, QStringList("SecondFactorRequired"));

	// A refused new password uses up no code
	QVERIFY(!fixture.ChangePassword("alice", "Old_Pass_1", "short", QString(), nullptr, QByteArray(), "123456").success);
	QCOMPARE(fixture.mfa->m_verifyCount, 0);

	// A context of the user without a session token, e.g. of a personal access token, proves no second factor
	imtauth::CUserInfo alice;
	alice.SetId("alice");
	QCOMPARE(fixture.ChangePassword("alice", "Old_Pass_1", "New_Pass_2", QString(), &alice, aliceId).violatedRules, QStringList("SecondFactorRequired"));
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));

	QVERIFY(fixture.ChangePassword("alice", "Old_Pass_1", "New_Pass_2", QString(), nullptr, QByteArray(), "123456").success);
	QVERIFY(fixture.HasPassword("alice", "New_Pass_2"));
}


void CUserControllerTest::testSecondFactor_WrongCodesLockTheAccount()
{
	CFixture fixture(false, true, false, false, true);
	fixture.mfa->m_enrolledUserIds << fixture.AddUser("alice", "Old_Pass_1");

	for (int i = 0; i < 3; ++i){
		QCOMPARE(fixture.ChangePassword("alice", "Old_Pass_1", "New_Pass_2", QString(), nullptr, QByteArray(), "000000").violatedRules, QStringList("SecondFactorInvalid"));
	}

	QCOMPARE(fixture.audit->EventsOf(imtauth::SecurityAuditEvents::s_secondFactorVerification).size(), 3);
	QCOMPARE(fixture.ChangePassword("alice", "Old_Pass_1", "New_Pass_2", QString(), nullptr, QByteArray(), "123456").violatedRules, QStringList("AccountLocked"));
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));
}


void CUserControllerTest::testSecondFactor_NotNeededForAdminAndRecovery()
{
	CFixture fixture(false, true, false, false, true);
	fixture.mfa->m_enrolledUserIds << fixture.AddUser("alice", "Old_Pass_1");
	fixture.AddUser("bob", "Old_Pass_1");

	QVERIFY(fixture.ChangePassword("bob", "Old_Pass_1", "New_Pass_2").success);

	CAdminUserInfo admin;
	admin.SetId("su");
	QVERIFY(fixture.ChangePassword("alice", QString(), "Reset_Pass_1", QString(), &admin).success);

	fixture.SendEmailCode("alice");
	QVERIFY(fixture.ChangePassword("alice", QString(), "Recovered_1", fixture.SentCode("alice")).success);
	QCOMPARE(fixture.mfa->m_verifyCount, 0);
}


void CUserControllerTest::testSecondFactor_UnreadableIsRefused()
{
	CFixture fixture(false, true, false, false, true);
	fixture.AddUser("alice", "Old_Pass_1");
	fixture.mfa->m_isReadFailing = true;

	QCOMPARE(fixture.ChangePassword("alice", "Old_Pass_1", "New_Pass_2").violatedRules, QStringList("SecondFactorUnavailable"));
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));
}


void CUserControllerTest::testChangeToEmptyPassword_IsRefused()
{
	CFixture fixture(true);
	fixture.AddUser("alice", "Old_Pass_1");

	// Without a password policy an empty password must still be refused: it could never sign in
	const ChangeResult result = fixture.ChangePassword("alice", "Old_Pass_1", QString());
	QVERIFY(!result.success);
	QCOMPARE(result.violatedRules, QStringList({"InvalidRequest"}));
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));
}


void CUserControllerTest::testChangeWithoutOldPasswordAndCode_IsRefused()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");

	// A pending verification alone proves nothing
	QVERIFY(fixture.SendEmailCode("alice").success.has_value());

	const ChangeResult result = fixture.ChangePassword("alice", QString(), "Hijacked_1");
	QVERIFY(!result.success);
	QCOMPARE(result.violatedRules, QStringList({"InvalidCredentials"}));
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));
}


void CUserControllerTest::testSignedInUserWithoutOldPassword_CannotChangeAnotherPassword()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");
	fixture.AddUser("mallory", "Mallory_1");

	imtauth::CUserInfo mallory;
	mallory.SetId("mallory");

	const ChangeResult result = fixture.ChangePassword("alice", QString(), "Hijacked_1", QString(), &mallory);
	QVERIFY(!result.success);
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));
}


void CUserControllerTest::testAdmin_ChangesAnotherPasswordWithoutOldPassword()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");

	CAdminUserInfo admin;
	admin.SetId("su");

	const ChangeResult result = fixture.ChangePassword("alice", QString(), "Reset_Pass_1", QString(), &admin);
	QVERIFY2(result.success, qPrintable(result.message));
	QVERIFY(fixture.HasPassword("alice", "Reset_Pass_1"));
}


void CUserControllerTest::testForwardedResetRequiresDelegation()
{
	const QByteArray reset = imtauth::s_resetUserPasswordPermission;
	const QByteArray edit = QByteArrayLiteral("/Administration/Users/Edit/Change");

	for (int scenario = 0; scenario < 7; ++scenario){
		CFixture fixture;
		fixture.AddUser("alice", "Old_Pass_1", QByteArray(), scenario == 6 ? QByteArray("OtherProduct") : QByteArray());
		fixture.passwordSender = "ProLife";
		fixture.passwordTenant = scenario == 4 ? QByteArray("tenant") : QByteArray();
		fixture.passwordPrincipal = scenario == 5 ? imtgql::IGqlContext::PK_SERVICE : imtgql::IGqlContext::PK_USER;
		fixture.passwordBoundary = scenario == 1 || scenario == 2 ? QByteArrayList{edit} : QByteArrayList{reset};

		imtauth::CUserInfo boundedActor;
		boundedActor.SetId("su");
		boundedActor.SetLocalPermissions("Puma", scenario == 1 || scenario == 3 ? QByteArrayList{edit} : QByteArrayList{reset});

		const ChangeResult result = fixture.ChangePassword("alice", QString(), "Reset_Pass_1", QString(), &boundedActor);
		const bool allowed = scenario == 0 || scenario == 6;
		QCOMPARE(result.success, allowed);
		QCOMPARE(fixture.HasPassword("alice", "Reset_Pass_1"), allowed);
		QCOMPARE(fixture.HasPassword("alice", "Old_Pass_1"), !allowed);
	}
}


void CUserControllerTest::testSignedInUserChangesOnlyOwnPassword()
{
	CFixture fixture;
	const QByteArray aliceId = fixture.AddUser("alice", "Old_Pass_1");
	fixture.AddUser("bob", "Old_Pass_2");
	imtauth::CUserInfo actor;
	actor.SetId("alice");
	const ChangeResult rejected = fixture.ChangePassword("bob", "Old_Pass_2", "New_Pass_2", QString(), &actor, aliceId);
	QVERIFY(!rejected.success);
	QVERIFY(fixture.HasPassword("bob", "Old_Pass_2"));
	const ChangeResult changed = fixture.ChangePassword("alice", "Old_Pass_1", "New_Pass_1", QString(), &actor, aliceId);
	QVERIFY2(changed.success, qPrintable(changed.message));
	QVERIFY(fixture.HasPassword("alice", "New_Pass_1"));
}


// Recovery by the e-mailed code

void CUserControllerTest::testRecoveryWithoutSentCode_IsRefused()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");

	const ChangeResult result = fixture.ChangePassword("alice", QString(), "Hijacked_1", "123456");
	QVERIFY(!result.success);
	QCOMPARE(result.violatedRules, QStringList({"InvalidCredentials"}));
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));
}


void CUserControllerTest::testRecoveryWithWrongCode_IsRefused()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");

	QVERIFY(*fixture.SendEmailCode("alice").success);
	const QString code = fixture.SentCode("alice");
	QVERIFY(!code.isEmpty());

	QVERIFY(!fixture.ChangePassword("alice", QString(), "Hijacked_1", CFixture::WrongCode(code)).success);
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));
}


void CUserControllerTest::testRecoveryWithRightCode_SucceedsOnce()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");

	QVERIFY(*fixture.SendEmailCode("alice").success);
	const QString code = fixture.SentCode("alice");

	const ChangeResult result = fixture.ChangePassword("alice", QString(), "Recovered_1", code);
	QVERIFY2(result.success, qPrintable(result.message));
	QVERIFY(fixture.HasPassword("alice", "Recovered_1"));

	// The code is used up
	QVERIFY(!fixture.ChangePassword("alice", QString(), "Hijacked_1", code).success);
	QVERIFY(fixture.HasPassword("alice", "Recovered_1"));
	QVERIFY(!fixture.CheckEmailCode("alice", code));
}


void CUserControllerTest::testRecoveryByEmail_HashesWithTheLogin()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");
	const QByteArray mail = CFixture::Mail("alice").toUtf8();

	QVERIFY(*fixture.SendEmailCode(mail).success);
	const QString code = fixture.SentCode("alice");
	QVERIFY(fixture.CheckEmailCode(mail, code));

	const ChangeResult result = fixture.ChangePassword(mail, QString(), "Recovered_1", code);
	QVERIFY2(result.success, qPrintable(result.message));
	QVERIFY(fixture.HasPassword("alice", "Recovered_1"));
}


void CUserControllerTest::testRecoveryAfterTooManyWrongCodes_IsRefused()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");

	QVERIFY(*fixture.SendEmailCode("alice").success);
	const QString code = fixture.SentCode("alice");
	for (int i = 0; i < 3; ++i){
		QVERIFY(!fixture.CheckEmailCode("alice", CFixture::WrongCode(code)));
	}
	for (int i = 0; i < 2; ++i){
		QVERIFY(!fixture.ChangePassword("alice", QString(), "Hijacked_1", CFixture::WrongCode(code)).success);
	}

	QVERIFY(!fixture.ChangePassword("alice", QString(), "Recovered_1", code).success);
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));

	// A new code starts over
	QVERIFY(*fixture.SendEmailCode("alice").success);
	const QString newCode = fixture.SentCode("alice");
	QVERIFY(fixture.ChangePassword("alice", QString(), "Recovered_1", newCode).success);
	QVERIFY(fixture.HasPassword("alice", "Recovered_1"));
}


void CUserControllerTest::testRecoveryCodeOfAnotherUser_IsRefused()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");
	fixture.AddUser("mallory", "Mallory_1");

	QVERIFY(*fixture.SendEmailCode("mallory").success);
	const QString malloryCode = fixture.SentCode("mallory");

	QVERIFY(!fixture.ChangePassword("alice", QString(), "Hijacked_1", malloryCode).success);
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));
	QVERIFY(fixture.ChangePassword("mallory", QString(), "Recovered_1", malloryCode).success);
}


void CUserControllerTest::testRecoveryCode_GeneratedDuringAConsumptionStays()
{
	CFixture fixture;
	const QByteArray userId = NewId();
	imtauth::CIdentifiableUserVerificationInfo oldCode;
	QVERIFY(fixture.verification->GenerateVerificationData(userId, &oldCode));

	// A new code is generated after an old-code request read the stored code: without one lock the generation completes
	// inside that request, which then removes the new code
	imtauth::CIdentifiableUserVerificationInfo newCode;
	std::atomic<bool> isGenerated{false};
	std::thread generation;
	fixture.verifications->m_afterLoadHook = [&fixture, &userId, &newCode, &isGenerated, &generation](){
		generation = std::thread([&fixture, &userId, &newCode, &isGenerated](){
			isGenerated = fixture.verification->GenerateVerificationData(userId, &newCode);
		});
		QThread::msleep(200);
	};
	QVERIFY(fixture.verification->ConsumeVerification(userId, oldCode.GetVerificationCode()));
	generation.join();

	QVERIFY(isGenerated.load());
	QVERIFY2(fixture.verification->VerifyUser(userId, newCode.GetVerificationCode()), "The newly sent code was removed");
}


void CUserControllerTest::testCheckEmailCode_DoesNotUseTheCode()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");

	QVERIFY(*fixture.SendEmailCode("alice").success);
	const QString code = fixture.SentCode("alice");
	QVERIFY(fixture.CheckEmailCode("alice", code));
	QVERIFY(fixture.CheckEmailCode("alice", code));

	QVERIFY(fixture.ChangePassword("alice", QString(), "Recovered_1", code).success);
}


// Answers to anonymous requests

void CUserControllerTest::testUnknownAccount_AnswersLikeAWrongPassword()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");

	const ChangeResult unknown = fixture.ChangePassword("nobody", "Any_Pass_1", "New_Pass_2");
	ChangeResult wrong = fixture.ChangePassword("alice", "Any_Pass_1", "New_Pass_2");
	QVERIFY(!unknown.success);
	QCOMPARE(unknown.violatedRules, wrong.violatedRules);
	QCOMPARE(unknown.message, wrong.message.replace("alice", "nobody"));
}


// The time of the answer does not tell the account either: an unknown login or e-mail costs a verification too
void CUserControllerTest::testUnknownAccount_CostsAVerificationLikeAWrongPassword()
{
	CFixture fixture(true);
	fixture.AddUser("alice", "Old_Pass_1");

	fixture.countingPasswordHasher->m_verificationCount = 0;
	QVERIFY(!fixture.ChangePassword("alice", "Any_Pass_1", "New_Pass_2").success);
	const int knownCount = fixture.countingPasswordHasher->m_verificationCount;
	QVERIFY(knownCount > 0);

	fixture.countingPasswordHasher->m_verificationCount = 0;
	QVERIFY(!fixture.ChangePassword("nobody", "Any_Pass_1", "New_Pass_2").success);
	QCOMPARE(fixture.countingPasswordHasher->m_verificationCount, knownCount);

	fixture.countingPasswordHasher->m_verificationCount = 0;
	QVERIFY(!fixture.ChangePassword(CFixture::Mail("nobody").toUtf8(), "Any_Pass_1", "New_Pass_2").success);
	QCOMPARE(fixture.countingPasswordHasher->m_verificationCount, knownCount);
}


// The answers tell nothing about the account that is not proven: neither that it exists nor its login or kind
void CUserControllerTest::testEmailOfAnAccount_AnswersLikeAnUnknownEmail()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");
	const QByteArray knownMail = CFixture::Mail("alice").toUtf8();
	const QByteArray unknownMail = CFixture::Mail("nobody").toUtf8();

	ChangeResult known = fixture.ChangePassword(knownMail, "Any_Pass_1", "New_Pass_2");
	const ChangeResult unknown = fixture.ChangePassword(unknownMail, "Any_Pass_1", "New_Pass_2");
	QVERIFY(!known.success);
	QVERIFY2(!known.message.contains("'alice'"), qPrintable(known.message));
	QCOMPARE(known.violatedRules, unknown.violatedRules);
	QCOMPARE(known.message.replace(QString::fromUtf8(knownMail), QString::fromUtf8(unknownMail)), unknown.message);
}


void CUserControllerTest::testExternalAccount_AnswersLikeAWrongPasswordUntilProven()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");
	fixture.AddUser("ext", "Ext_Pass_1", "Google");

	ChangeResult wrong = fixture.ChangePassword("alice", "Any_Pass_1", "New_Pass_2");
	const ChangeResult external = fixture.ChangePassword("ext", "Any_Pass_1", "New_Pass_2");
	QVERIFY(!external.success);
	QCOMPARE(external.violatedRules, wrong.violatedRules);
	QCOMPARE(wrong.message.replace("alice", "ext"), external.message);

	// Who proves the account learns why the password cannot be changed
	const ChangeResult proven = fixture.ChangePassword("ext", "Ext_Pass_1", "New_Pass_2");
	QVERIFY(!proven.success);
	QCOMPARE(proven.violatedRules, QStringList({QStringLiteral("ExternalUser")}));
}


void CUserControllerTest::testSendEmailCode_UnknownAccountAnswersLikeAKnownOne()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");

	const sdl::V1_0::imtauth::CSendEmailCodePayload known = fixture.SendEmailCode("alice");
	const sdl::V1_0::imtauth::CSendEmailCodePayload unknown = fixture.SendEmailCode("nobody");
	const sdl::V1_0::imtauth::CSendEmailCodePayload unknownMail = fixture.SendEmailCode("nobody@test.local");

	QCOMPARE(fixture.SentCount(), 1);
	for (const sdl::V1_0::imtauth::CSendEmailCodePayload* payloadPtr : {&known, &unknown, &unknownMail}){
		QVERIFY(payloadPtr->success.has_value() && *payloadPtr->success);
		QVERIFY(!payloadPtr->message.has_value() || payloadPtr->message->isEmpty());
	}
	QVERIFY(!fixture.CheckEmailCode("nobody", "000000"));
}


void CUserControllerTest::testSendEmailCode_FailedSendingAnswersLikeAnUnknownAccount()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");
	fixture.codeSender->m_isFailing = true;

	const sdl::V1_0::imtauth::CSendEmailCodePayload failed = fixture.SendEmailCode("alice");
	const sdl::V1_0::imtauth::CSendEmailCodePayload unknown = fixture.SendEmailCode("nobody");
	for (const sdl::V1_0::imtauth::CSendEmailCodePayload* payloadPtr : {&failed, &unknown}){
		QVERIFY(payloadPtr->success.has_value() && *payloadPtr->success);
		QVERIFY(!payloadPtr->message.has_value() || payloadPtr->message->isEmpty());
	}
}


void CUserControllerTest::testCheckEmail_NamesNoAccount()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");

	const sdl::V1_0::imtauth::CCheckEmailPayload known = fixture.CheckEmail(CFixture::Mail("alice"));
	const sdl::V1_0::imtauth::CCheckEmailPayload unknown = fixture.CheckEmail("nobody@test.local");

	for (const sdl::V1_0::imtauth::CCheckEmailPayload* payloadPtr : {&known, &unknown}){
		QVERIFY(payloadPtr->success.has_value() && *payloadPtr->success);
		QVERIFY(!payloadPtr->login.has_value() || payloadPtr->login->isEmpty());
		QVERIFY(!payloadPtr->userName.has_value() || payloadPtr->userName->isEmpty());
	}
	QCOMPARE(fixture.SentCount(), 0);
}


// Account ids

void CUserControllerTest::testGetUserObjectId_OwnAccount()
{
	CFixture fixture;
	const QByteArray aliceId = fixture.AddUser("alice", "Old_Pass_1");

	imtauth::CUserInfo alice;
	alice.SetId("alice");

	QCOMPARE(fixture.GetUserObjectId("alice", &alice, aliceId), aliceId);
}


void CUserControllerTest::testGetUserObjectId_UserViewerGetsAnotherAccount()
{
	CFixture fixture;
	const QByteArray aliceId = fixture.AddUser("alice", "Old_Pass_1");
	const QByteArray managerId = fixture.AddUser("manager", "Manager_1");

	// The permission UserItem requires, held by an account that is no superuser
	imtauth::CUserInfo manager;
	manager.SetId("manager");
	manager.SetLocalPermissions("Puma", {"/Administration/Users/View"});

	QCOMPARE(fixture.GetUserObjectId("alice", &manager, managerId), aliceId);
}


void CUserControllerTest::testGetUserObjectId_OtherUserGetsNothing()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");
	const QByteArray malloryId = fixture.AddUser("mallory", "Mallory_1");

	imtauth::CUserInfo mallory;
	mallory.SetId("mallory");
	mallory.SetLocalPermissions("Puma", {"/Administration/Users/ViewPage"});

	QVERIFY(fixture.GetUserObjectId("alice", &mallory, malloryId).isEmpty());
}


void CUserControllerTest::testGetUserObjectId_AnonymousGetsNothing()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");

	QVERIFY(fixture.GetUserObjectId("alice").isEmpty());
	QVERIFY(fixture.GetUserObjectId("nobody").isEmpty());
}


// Limits of the codes of an account

void CUserControllerTest::testVerification_CodesPerWindowAreLimited()
{
	CFixture fixture;
	const QByteArray userId = NewId();

	for (int i = 0; i < 5; ++i){
		QVERIFY(fixture.verification->GenerateVerificationData(userId));
	}
	QVERIFY(!fixture.verification->GenerateVerificationData(userId));

	// The limit is per account
	QVERIFY(fixture.verification->GenerateVerificationData(NewId()));
}


// Every worker has its own handler tree, so the controllers of the trees pass their calls to the controller of the server

void CUserControllerTest::testVerification_ForwardingControllersShareTheLimits()
{
	CFixture fixture;
	const QByteArray userId = NewId();

	icomp::TSimSharedComponentPtr<imtauth::CUserVerificationControllerComp> workerA;
	icomp::TSimSharedComponentPtr<imtauth::CUserVerificationControllerComp> workerB;
	for (icomp::TSimSharedComponentPtr<imtauth::CUserVerificationControllerComp>* workerPtr : {&workerA, &workerB}){
		(*workerPtr)->SetRef("UserVerificationCollection", fixture.verifications);
		(*workerPtr)->SetIntAttr("CodeValidityPeriod", 180);
		(*workerPtr)->SetRef("SharedController", fixture.verification);
		(*workerPtr)->InitComponent();
	}

	QVERIFY(workerA->GenerateVerificationData(userId));
	QVERIFY(workerB->GenerateVerificationData(userId));
	QVERIFY(workerA->GenerateVerificationData(userId));
	QVERIFY(workerB->GenerateVerificationData(userId));
	QVERIFY(workerA->GenerateVerificationData(userId));

	QVERIFY2(!workerB->GenerateVerificationData(userId), "The limit is counted per worker");
	QVERIFY(!fixture.verification->GenerateVerificationData(userId));
}


void CUserControllerTest::testVerification_ForwardingControllersShareTheWrongCodes()
{
	CFixture fixture;
	const QByteArray userId = NewId();

	icomp::TSimSharedComponentPtr<imtauth::CUserVerificationControllerComp> workerA;
	icomp::TSimSharedComponentPtr<imtauth::CUserVerificationControllerComp> workerB;
	for (icomp::TSimSharedComponentPtr<imtauth::CUserVerificationControllerComp>* workerPtr : {&workerA, &workerB}){
		(*workerPtr)->SetRef("UserVerificationCollection", fixture.verifications);
		(*workerPtr)->SetIntAttr("CodeValidityPeriod", 180);
		(*workerPtr)->SetRef("SharedController", fixture.verification);
		(*workerPtr)->InitComponent();
	}

	imtauth::CIdentifiableUserVerificationInfo verification;
	QVERIFY(workerA->GenerateVerificationData(userId, &verification));
	const QByteArray code = verification.GetVerificationCode();
	const QByteArray wrongCode = CFixture::WrongCode(code).toUtf8();

	QVERIFY(!workerA->VerifyUser(userId, wrongCode));
	QVERIFY(!workerB->VerifyUser(userId, wrongCode));
	QVERIFY(!workerA->VerifyUser(userId, wrongCode));
	QVERIFY(!workerB->VerifyUser(userId, wrongCode));
	QVERIFY(!workerA->VerifyUser(userId, wrongCode));

	// The wrong codes of both workers add up: the code is spent, so even the right one is refused
	QVERIFY2(!workerB->VerifyUser(userId, code), "The wrong codes are counted per worker");
	QVERIFY(!workerA->ConsumeVerification(userId, code));
}


void CUserControllerTest::testRecovery_WrongCodesAreNotResetByANewCode()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");

	// Every code is removed after 5 wrong ones, the 10 wrong ones of the window stay counted
	for (int round = 0; round < 2; ++round){
		QVERIFY(*fixture.SendEmailCode("alice").success);
		const QString code = fixture.SentCode("alice");
		for (int i = 0; i < 5; ++i){
			QVERIFY(!fixture.ChangePassword("alice", QString(), "Hijacked_1", CFixture::WrongCode(code)).success);
		}
	}
	QCOMPARE(fixture.SentCount(), 2);

	// The answer stays the same, no code is sent
	QVERIFY(*fixture.SendEmailCode("alice").success);
	QCOMPARE(fixture.SentCount(), 2);
	QVERIFY(fixture.HasPassword("alice", "Old_Pass_1"));
}


// Sessions after a password change

void CUserControllerTest::testPasswordReset_RemovesTheSessionsOfTheUser()
{
	CFixture fixture;
	const QByteArray aliceId = fixture.AddUser("alice", "Old_Pass_1");
	const QByteArray bobId = fixture.AddUser("bob", "Bob_Pass_1");
	const QByteArray aliceSession1 = fixture.AddSession(aliceId);
	const QByteArray aliceSession2 = fixture.AddSession(aliceId);
	const QByteArray bobSession = fixture.AddSession(bobId);

	CAdminUserInfo admin;
	admin.SetId("su");
	QVERIFY(fixture.ChangePassword("alice", QString(), "Reset_Pass_1", QString(), &admin).success);

	QVERIFY(!fixture.HasSession(aliceSession1));
	QVERIFY(!fixture.HasSession(aliceSession2));
	QVERIFY(fixture.HasSession(bobSession));
}


void CUserControllerTest::testRecovery_RemovesTheSessionsOfTheUser()
{
	CFixture fixture;
	const QByteArray aliceId = fixture.AddUser("alice", "Old_Pass_1");
	const QByteArray aliceSession = fixture.AddSession(aliceId);

	QVERIFY(*fixture.SendEmailCode("alice").success);
	QVERIFY(fixture.ChangePassword("alice", QString(), "Recovered_1", fixture.SentCode("alice")).success);

	QVERIFY(!fixture.HasSession(aliceSession));
}


void CUserControllerTest::testFailedPasswordChange_KeepsTheSessions()
{
	CFixture fixture;
	const QByteArray aliceId = fixture.AddUser("alice", "Old_Pass_1");
	const QByteArray aliceSession = fixture.AddSession(aliceId);

	QVERIFY(!fixture.ChangePassword("alice", "Wrong_Pass_1", "New_Pass_2").success);

	QVERIFY(fixture.HasSession(aliceSession));
}


// Self-registration with a confirmed e-mail

void CUserControllerTest::testRegistration_CreatesTheUserOnlyWithTheCode()
{
	CFixture fixture;
	const QString mail = CFixture::Mail("carol");

	QString errorMessage;
	const sdl::V1_0::imtauth::CRegisterUserPayload payload = fixture.Register("carol", mail, "Carol_Pass_1", errorMessage);
	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QVERIFY(payload.registrationId.has_value() && !payload.registrationId->isEmpty());
	QCOMPARE(fixture.CountUsers("carol"), 0);

	const QString code = QString::fromUtf8(fixture.registrationCodeSender->m_codes.value(mail));
	QVERIFY(!code.isEmpty());
	QCOMPARE(fixture.noticeSender->m_sentCount, 0);

	QVERIFY(!*fixture.ConfirmRegistration(*payload.registrationId, CFixture::WrongCode(code)).success);
	QCOMPARE(fixture.CountUsers("carol"), 0);

	const sdl::V1_0::imtauth::CConfirmRegistrationPayload confirmed = fixture.ConfirmRegistration(*payload.registrationId, code);
	QVERIFY(*confirmed.success);
	QCOMPARE(fixture.CountUsers("carol"), 1);
	QVERIFY(fixture.HasPassword("carol", "Carol_Pass_1"));

	// The code works once
	QVERIFY(!*fixture.ConfirmRegistration(*payload.registrationId, code).success);
	QCOMPARE(fixture.CountUsers("carol"), 1);
}


void CUserControllerTest::testRegistration_EmailInUseAnswersLikeAFreeOne()
{
	CFixture fixture;
	fixture.AddUser("alice", "Old_Pass_1");
	const QString takenMail = CFixture::Mail("alice");

	QString takenError;
	const sdl::V1_0::imtauth::CRegisterUserPayload taken = fixture.Register("mallory", takenMail, "Mallory_Pass_1", takenError);
	QString freeError;
	const sdl::V1_0::imtauth::CRegisterUserPayload freePayload = fixture.Register("dave", CFixture::Mail("dave"), "Dave_Pass_1", freeError);

	QCOMPARE(takenError, freeError);
	QCOMPARE(taken.id.has_value(), freePayload.id.has_value());
	QVERIFY(taken.registrationId.has_value() && !taken.registrationId->isEmpty());
	QVERIFY(!taken.message.has_value());

	// The owner of the e-mail is told, the registering one gets no code
	QVERIFY(!fixture.registrationCodeSender->m_codes.contains(takenMail));
	QCOMPARE(fixture.noticeSender->m_sentCount, 1);

	for (const QByteArray& code : {QByteArrayLiteral("000000"), QByteArrayLiteral("111111")}){
		QVERIFY(!*fixture.ConfirmRegistration(*taken.registrationId, QString::fromUtf8(code)).success);
	}
	QCOMPARE(fixture.CountUsers("mallory"), 0);
}


void CUserControllerTest::testRegistration_AnotherWorkerConfirmsWithASharedStore()
{
	CFixture fixture(false, true, true);
	fixture.AddWorker();
	const QString mail = CFixture::Mail("erin");

	QString errorMessage;
	const sdl::V1_0::imtauth::CRegisterUserPayload payload = fixture.Register("erin", mail, "Erin_Pass_1", errorMessage);
	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QVERIFY(payload.registrationId.has_value() && !payload.registrationId->isEmpty());

	const QString code = QString::fromUtf8(fixture.registrationCodeSender->m_codes.value(mail));
	QVERIFY(!code.isEmpty());

	// The request that confirms the registration is served by another worker than the one that took it
	QVERIFY(!*fixture.ConfirmRegistration(*payload.registrationId, CFixture::WrongCode(code), true).success);
	QCOMPARE(fixture.CountUsers("erin"), 0);

	QVERIFY(*fixture.ConfirmRegistration(*payload.registrationId, code, true).success);
	QCOMPARE(fixture.CountUsers("erin"), 1);

	// The registration is used up for every worker
	QVERIFY(!*fixture.ConfirmRegistration(*payload.registrationId, code).success);
	QVERIFY(!*fixture.ConfirmRegistration(*payload.registrationId, code, true).success);
	QCOMPARE(fixture.CountUsers("erin"), 1);
}


void CUserControllerTest::testRegistration_WorkersWithoutASharedStoreKeepTheirOwn()
{
	CFixture fixture;
	fixture.AddWorker();
	const QString mail = CFixture::Mail("frank");

	QString errorMessage;
	const sdl::V1_0::imtauth::CRegisterUserPayload payload = fixture.Register("frank", mail, "Frank_Pass_1", errorMessage);
	QVERIFY(payload.registrationId.has_value());

	const QString code = QString::fromUtf8(fixture.registrationCodeSender->m_codes.value(mail));

	// Without the shared store the registration is known to the worker that took it only
	QVERIFY(!*fixture.ConfirmRegistration(*payload.registrationId, code, true).success);
	QCOMPARE(fixture.CountUsers("frank"), 0);

	QVERIFY(*fixture.ConfirmRegistration(*payload.registrationId, code).success);
	QCOMPARE(fixture.CountUsers("frank"), 1);
}


void CUserControllerTest::testRegistration_UnknownRegistrationIsRefused()
{
	CFixture fixture;

	QVERIFY(!*fixture.ConfirmRegistration(NewId(), "123456").success);
	QVERIFY(!*fixture.ConfirmRegistration(QByteArray(), "123456").success);
}


void CUserControllerTest::testRemoveUsers_RemovesTheInvitationsTheySent()
{
	CRemovalFixture fixture;
	const QByteArray firstUserId = NewId();
	const QByteArray secondUserId = NewId();
	fixture.AddInvitation(firstUserId);
	fixture.AddInvitation(secondUserId);
	const QByteArray othersInvitationId = fixture.AddInvitation(NewId());

	// An invitation is accepted without a look at its inviter, so a removed user's invitations go with the user
	QString errorMessage;
	QVERIFY(fixture.RemoveUsers({firstUserId, secondUserId}, errorMessage));
	QCOMPARE(fixture.invitations->GetElementIds(), QByteArrayList({othersInvitationId}));
}


void CUserControllerTest::testRemoveUsers_ReadsRelatedInvitationsInOneFilteredPass()
{
	CRemovalFixture fixture;
	const QByteArray firstUserId = NewId();
	const QByteArray secondUserId = NewId();
	const QByteArray otherUserId = NewId();
	fixture.AddInvitation(otherUserId, firstUserId);
	fixture.AddInvitation(otherUserId, NewId(), secondUserId);
	fixture.AddInvitation(otherUserId, secondUserId, firstUserId);
	const QByteArray unrelatedId = fixture.AddInvitation(otherUserId);

	fixture.controller->OnAfterRemoveElements({firstUserId, secondUserId}, imtgql::CGqlRequest());

	QCOMPARE(fixture.invitations->GetElementIds(), QByteArrayList({unrelatedId}));
	QCOMPARE(fixture.invitations->m_iteratorCreations, 1);
	const auto& filter = fixture.invitations->m_iteratorFilter;
	QCOMPARE(filter.logicalOperation, imtbase::IComplexCollectionFilter::LO_OR);
	QCOMPARE(filter.fieldFilters.size(), 6);

	QSet<QByteArray> actualFilters;
	for (const auto& field : filter.fieldFilters){
		QCOMPARE(field.filterOperation, imtbase::IComplexCollectionFilter::FO_EQUAL);
		actualFilters.insert(field.fieldId + '=' + field.filterValue.toString().toUtf8());
	}
	for (const QByteArray& userId : {firstUserId, secondUserId}){
		QVERIFY(actualFilters.contains("UserId=" + userId));
		QVERIFY(actualFilters.contains("InvitedByUserId=" + userId));
		QVERIFY(actualFilters.contains("RevokedByUserId=" + userId));
	}
}



void CUserControllerTest::testRemoveUsers_UsesPointReadsWhenIteratorsAreUnsupported()
{
	CRemovalFixture fixture;
	const QByteArray userId = NewId();
	const QByteArray otherUserId = NewId();
	fixture.users->m_isIteratorUnsupported = true;
	fixture.invitations->m_isIteratorUnsupported = true;
	fixture.AddInvitation(userId);
	fixture.AddInvitation(otherUserId, userId);
	fixture.AddInvitation(otherUserId, NewId(), userId);
	const QByteArray unrelatedId = fixture.AddInvitation(otherUserId);

	QString errorMessage;
	QVERIFY(fixture.RemoveUsers({userId}, errorMessage));
	fixture.controller->OnAfterRemoveElements({userId}, imtgql::CGqlRequest());

	QCOMPARE(fixture.invitations->GetElementIds(), QByteArrayList{unrelatedId});
}


void CUserControllerTest::testRemoveUsers_FailedIteratorDoesNotRemoveInvitations()
{
	CRemovalFixture fixture;
	const QByteArray userId = NewId();
	const QByteArray invitationId = fixture.AddInvitation(NewId(), userId);
	fixture.invitations->m_isIteratorReadFailing = true;

	fixture.controller->OnAfterRemoveElements({userId}, imtgql::CGqlRequest());

	QCOMPARE(fixture.invitations->m_iteratorCreations, 1);
	QCOMPARE(fixture.invitations->GetElementIds(), QByteArrayList{invitationId});
}


void CUserControllerTest::testRemoveUsers_FailedReadRemovesNoInvitation()
{
	CRemovalFixture fixture;
	const QByteArray firstUserId = NewId();
	const QByteArray secondUserId = NewId();
	const QByteArray firstInvitationId = fixture.AddInvitation(firstUserId);
	const QByteArray secondInvitationId = fixture.AddInvitation(secondUserId);

	// The second user's invitations cannot be read: the removal is refused, and the first user keeps the invitations too
	fixture.invitations->m_loadFailingIds.insert(secondInvitationId);
	QString errorMessage;
	QVERIFY(!fixture.RemoveUsers({firstUserId, secondUserId}, errorMessage));
	QVERIFY(!errorMessage.isEmpty());
	fixture.invitations->m_loadFailingIds.clear();

	QByteArrayList invitationIds = fixture.invitations->GetElementIds();
	std::sort(invitationIds.begin(), invitationIds.end());
	QByteArrayList expectedIds = {firstInvitationId, secondInvitationId};
	std::sort(expectedIds.begin(), expectedIds.end());
	QCOMPARE(invitationIds, expectedIds);
}


void CUserControllerTest::testRemoveUsers_FailedInvitationRemovalIsRefused()
{
	CRemovalFixture fixture;
	const QByteArray userId = NewId();
	fixture.AddInvitation(userId);

	fixture.invitations->m_isRemovalFailing = true;
	QString errorMessage;
	QVERIFY(!fixture.RemoveUsers({userId}, errorMessage));
	QVERIFY(!errorMessage.isEmpty());

	fixture.invitations->m_isRemovalFailing = false;
	QVERIFY(fixture.RemoveUsers({userId}, errorMessage));
	QVERIFY(fixture.invitations->GetElementIds().isEmpty());
}


void CUserControllerTest::testRemoveUsers_RefusedWhenTheirOrganizationsCannotBeRead()
{
	CRemovalFixture fixture;
	const QByteArray userId = NewId();
	const QByteArray invitationId = fixture.AddInvitation(userId);
	fixture.tenants->m_creatorId = userId;

	// An organization that cannot be read may be owned by the user and would be left with a removed owner
	QString errorMessage;
	fixture.tenants->m_isSelectionFailing = true;
	QVERIFY(!fixture.RemoveUsers({userId}, errorMessage));
	QVERIFY(!errorMessage.isEmpty());
	fixture.tenants->m_isSelectionFailing = false;

	fixture.tenants->m_isLoadFailing = true;
	errorMessage.clear();
	QVERIFY(!fixture.RemoveUsers({userId}, errorMessage));
	QVERIFY(!errorMessage.isEmpty());
	QCOMPARE(fixture.invitations->GetElementIds(), QByteArrayList({invitationId}));
	fixture.tenants->m_isLoadFailing = false;

	// The creator who does not own the organization is removed
	QVERIFY2(fixture.RemoveUsers({userId}, errorMessage), qPrintable(errorMessage));
}


void CUserControllerTest::testSetup_MissingSuperuserIsReportedOnce()
{
	CFixture fixture;
	namespace Events = imtauth::SecurityAuditEvents;

	// Every client asks at its start; the missing superuser is one event, a warning
	QCOMPARE(fixture.CheckSuperuserExists(), sdl::V1_0::imtauth::ExistsStatus::NOT_EXISTS);
	QCOMPARE(fixture.CheckSuperuserExists(), sdl::V1_0::imtauth::ExistsStatus::NOT_EXISTS);
	const QList<imtauth::ISecurityAuditLog::Event> required = fixture.audit->EventsOf(Events::s_setupRequired);
	QCOMPARE(required.size(), 1);
	QCOMPARE(required[0].subjectId, imtauth::s_superuserLogin);
	QCOMPARE(imtauth::GetSecurityEventSeverity(required[0]), imtauth::ISecurityAuditLog::S_WARNING);

	QVERIFY(fixture.CreateSuperuser(QStringLiteral("admin@test.local"), QStringLiteral("Super_Pass_1")));
	QCOMPARE(fixture.CheckSuperuserExists(), sdl::V1_0::imtauth::ExistsStatus::EXISTS);
	QCOMPARE(fixture.audit->EventsOf(Events::s_setupRequired).size(), 1);
}


void CUserControllerTest::testSetup_RefusedSuperuserCreationIsReported()
{
	CFixture fixture;
	namespace Events = imtauth::SecurityAuditEvents;

	// Refused input: a failure that names the reason, never the password or the e-mail
	QVERIFY(!fixture.CreateSuperuser(QStringLiteral("admin@test.local"), QString()));
	QList<imtauth::ISecurityAuditLog::Event> refused = fixture.audit->EventsOf(Events::s_superuserSetup);
	QCOMPARE(refused.size(), 1);
	QCOMPARE(refused[0].outcome, imtauth::ISecurityAuditLog::O_FAILURE);
	QVERIFY(refused[0].actorId.isEmpty());
	QVERIFY(!refused[0].details.contains(QStringLiteral("admin@test.local")));

	// The superuser itself is a created user, as before
	QVERIFY(fixture.CreateSuperuser(QStringLiteral("admin@test.local"), QStringLiteral("Super_Pass_1")));
	QCOMPARE(fixture.audit->EventsOf(Events::s_userCreated).size(), 1);
	QCOMPARE(fixture.audit->EventsOf(Events::s_superuserSetup).size(), 1);

	// A second attempt on a server that is set up is refused and recorded
	QVERIFY(!fixture.CreateSuperuser(QStringLiteral("other@test.local"), QStringLiteral("Other_Pass_1")));
	refused = fixture.audit->EventsOf(Events::s_superuserSetup);
	QCOMPARE(refused.size(), 2);
	QCOMPARE(refused[1].details, QStringLiteral("Superuser already exists"));
	QCOMPARE(fixture.CountUsers(imtauth::s_superuserLogin), 1);
}


void CUserControllerTest::testSetup_SetupTokenIsRequired()
{
	CFixture fixture(false, true, false, true);
	namespace Events = imtauth::SecurityAuditEvents;

	// The client is told to ask for the token, and the token is issued
	bool isSetupTokenRequired = false;
	QCOMPARE(fixture.CheckSuperuserExists(&isSetupTokenRequired), sdl::V1_0::imtauth::ExistsStatus::NOT_EXISTS);
	QVERIFY(isSetupTokenRequired);
	const QByteArray token = fixture.StoredSetupToken();
	QVERIFY(!token.isEmpty());

	// Without the token or with a wrong one there is no superuser
	QVERIFY(!fixture.CreateSuperuser(QStringLiteral("admin@test.local"), QStringLiteral("Super_Pass_1")));
	QVERIFY(!fixture.CreateSuperuser(QStringLiteral("admin@test.local"), QStringLiteral("Super_Pass_1"), imtauth::CSetupTokenComp::CreateToken()));
	QCOMPARE(fixture.CountUsers(imtauth::s_superuserLogin), 0);

	const QList<imtauth::ISecurityAuditLog::Event> refused = fixture.audit->EventsOf(Events::s_superuserSetup);
	QCOMPARE(refused.size(), 2);
	QCOMPARE(refused[0].details, QStringLiteral("Missing setup token"));
	QCOMPARE(refused[1].details, QStringLiteral("Wrong setup token"));
	for (const imtauth::ISecurityAuditLog::Event& event : refused){
		QVERIFY(!event.details.contains(QString::fromUtf8(token)));
	}

	// A wrong token does not change the right one
	QCOMPARE(fixture.StoredSetupToken(), token);

	// With the token: the superuser, and the token is used up
	QVERIFY(fixture.CreateSuperuser(QStringLiteral("admin@test.local"), QStringLiteral("Super_Pass_1"), token));
	QCOMPARE(fixture.CountUsers(imtauth::s_superuserLogin), 1);
	QVERIFY(fixture.StoredSetupToken().isEmpty());
	QVERIFY(!QFile::exists(fixture.setupDirectory.filePath("setup-token.txt")));

	QCOMPARE(fixture.CheckSuperuserExists(&isSetupTokenRequired), sdl::V1_0::imtauth::ExistsStatus::EXISTS);
	QVERIFY(!isSetupTokenRequired);
}


void CUserControllerTest::testSetup_WithoutSetupTokenStaysOpen()
{
	// Not configured: as before, no token is asked for
	CFixture fixture;
	bool isSetupTokenRequired = true;
	QCOMPARE(fixture.CheckSuperuserExists(&isSetupTokenRequired), sdl::V1_0::imtauth::ExistsStatus::NOT_EXISTS);
	QVERIFY(!isSetupTokenRequired);
	QVERIFY(fixture.CreateSuperuser(QStringLiteral("admin@test.local"), QStringLiteral("Super_Pass_1")));
}


void CUserControllerTest::testSetup_CancelStatusDuringCreation()
{
	// Model the nested event loop used by the synchronous HTTP client.
	class CDelayedSetup: public imtauth::ISuperuserSetupController
	{
	public:
		SetupStatus GetSetupStatus(QString&) const override
		{
			QEventLoop loop;
			QTimer::singleShot(0, &loop, [this](){ started.release(); });
			QTimer::singleShot(5000, &loop, &QEventLoop::quit);
			loop.exec();

			return SetupStatus::InputRequired;
		}

		bool CreateSuperuser(const QByteArray&, const QByteArray&, QString&) const override
		{
			return false;
		}

		mutable QSemaphore started;
	};

	icomp::TSimSharedComponentPtr<imtauthgql::CClientRequestRemoteSuperuserProviderComp> provider;
	CDelayedSetup setup;
	imtauthgui::CSetupStatusThread worker;
	worker.Check(provider.GetImpl(), &setup, nullptr);
	const bool started = setup.started.tryAcquire(1, 2000);
	const bool accepted = worker.BeginCreation();
	const bool stopped = worker.wait(1000);
	worker.wait();
	QVERIFY(started);
	QVERIFY(accepted);
	QVERIFY(stopped);
	QVERIFY(!worker.BeginCreation());

	// Without a reconnect, discard the cancelled reply without requesting another check.
	QVERIFY(!worker.EndCreation());
	imtauthgui::CSetupStatusThread::Status status;
	QString message;
	imtauth::IPasswordPolicy::StrengthRules rules;
	const bool applied = worker.TakeResult(status, message, rules);
	const bool restarted = worker.isRunning();
	worker.Cancel();
	worker.wait();
	QVERIFY(!applied);
	QVERIFY(!restarted);
}


void CUserControllerTest::testSetup_ReconnectDuringCreation()
{
	class CSetup: public imtauth::ISuperuserSetupController
	{
	public:
		SetupStatus GetSetupStatus(QString&) const override
		{
			++checks;

			return exists ? SetupStatus::ExistingUser : SetupStatus::InputRequired;
		}

		bool CreateSuperuser(const QByteArray&, const QByteArray&, QString&) const override
		{
			// The server committed the account but the client lost the response.
			exists = true;

			return false;
		}

		mutable bool exists = false;
		mutable int checks = 0;
	};

	icomp::TSimSharedComponentPtr<imtauthgql::CClientRequestRemoteSuperuserProviderComp> provider;
	CSetup setup;
	imtauthgui::CSetupStatusThread worker;
	auto check = [&](){ worker.Check(provider.GetImpl(), &setup, nullptr); };
	using Status = imtauthgui::CSetupStatusThread::Status;
	Status status;
	QString message;
	imtauth::IPasswordPolicy::StrengthRules rules;

	// Leave the old reply queued when creation starts.
	check();
	worker.wait();
	QVERIFY(worker.BeginCreation());
	worker.Cancel();
	check();
	check();
	QVERIFY(!setup.CreateSuperuser({}, {}, message));
	QVERIFY(worker.EndCreation());
	check();
	QVERIFY(!worker.TakeResult(status, message, rules));
	worker.wait();
	QVERIFY(worker.TakeResult(status, message, rules));
	QCOMPARE(status, Status::ExistingUser);
	QCOMPARE(setup.checks, 2);

	// With no old reply pending, the new check can start immediately after creation.
	QVERIFY(worker.BeginCreation());
	check();
	worker.wait();
	QCOMPARE(setup.checks, 2);
	QVERIFY(worker.EndCreation());
	check();
	worker.wait();
	QVERIFY(worker.TakeResult(status, message, rules));
	QCOMPARE(status, Status::ExistingUser);
	QCOMPARE(setup.checks, 3);

	// A second disconnect invalidates the deferred request.
	QVERIFY(worker.BeginCreation());
	check();
	worker.Cancel();
	QVERIFY(!worker.EndCreation());
}


void CUserControllerTest::testSetup_IssueFailureAndRetry()
{
	CFixture fixture(false, true, false, true);
	CRemoteSetupClient client(fixture, false);
	QVERIFY(fixture.setupDirectory.isValid());
	const QString path = fixture.setupDirectory.filePath("setup-token.txt");
	QVERIFY(QFile::remove(path) || !QFile::exists(path));
	QVERIFY(QDir().mkdir(path));

	bool required = true;
	QCOMPARE(fixture.CheckSuperuserExists(&required), sdl::V1_0::imtauth::ExistsStatus::UNKNOWN);
	QVERIFY(!required);

	QString message;
	using Status = imtauth::ISuperuserSetupController::SetupStatus;
	QCOMPARE(client.Setup().GetSetupStatus(message), Status::Error);
	QVERIFY(message.contains(QStringLiteral("setup token")));

	QVERIFY(QDir().rmdir(path));
	QCOMPARE(client.Setup().GetSetupStatus(message), Status::InputRequired);
	QVERIFY(message.isEmpty());
}


void CUserControllerTest::testSetup_TransportFailureAndRetry()
{
	CFixture fixture;
	CRemoteSetupClient client(fixture, false);
	client.network->handlerPtr = nullptr;

	QString message;
	using Status = imtauth::ISuperuserSetupController::SetupStatus;
	QCOMPARE(client.Setup().GetSetupStatus(message), Status::Error);

	client.network->handlerPtr = &*fixture.controller;
	QCOMPARE(client.Setup().GetSetupStatus(message), Status::NoTokenRequired);
	QVERIFY(message.isEmpty());
}


void CUserControllerTest::testSetup_RemoteClientAsksForSetupToken()
{
	// The server is on another machine: the user enters the token from the file of the server
	CFixture fixture(false, true, false, true);
	CRemoteSetupClient client(fixture, false);

	QVERIFY(client.Setup().IsSetupTokenInputRequired());
	const QByteArray token = fixture.StoredSetupToken();
	QVERIFY(!token.isEmpty());

	// Without the token or with a wrong one: refused, and the user is told why
	QString errorMessage;
	QVERIFY(!client.Setup().CreateSuperuser("Super_Pass_1", QByteArray(), errorMessage));
	QVERIFY(errorMessage.contains(QStringLiteral("setup token")));
	QVERIFY(!client.Setup().CreateSuperuser("Super_Pass_1", imtauth::CSetupTokenComp::CreateToken(), errorMessage));
	QVERIFY(errorMessage.contains(QStringLiteral("setup token")));
	QVERIFY(!client.Controller().SetSuperuserPassword("Super_Pass_1"));
	QCOMPARE(fixture.CountUsers(imtauth::s_superuserLogin), 0);

	// The token as copied from the file, with its line break
	QVERIFY(client.Setup().CreateSuperuser("Super_Pass_1", token + "\n", errorMessage));
	QVERIFY(errorMessage.isEmpty());
	QCOMPARE(fixture.CountUsers(imtauth::s_superuserLogin), 1);
	QVERIFY(fixture.StoredSetupToken().isEmpty());

	// Once the superuser exists nothing is asked for
	QVERIFY(!client.Setup().IsSetupTokenInputRequired());
}


void CUserControllerTest::testSetup_RemoteClientOnServerMachineReadsSetupToken()
{
	// The server is on the same machine: the token is read from its file, the user enters nothing
	CFixture fixture(false, true, false, true);
	CRemoteSetupClient client(fixture, true);

	QString message;
	QCOMPARE(client.Setup().GetSetupStatus(message), imtauth::ISuperuserSetupController::SetupStatus::LocalToken);
	QVERIFY(!fixture.StoredSetupToken().isEmpty());

	QVERIFY(client.Controller().SetSuperuserPassword("Super_Pass_1"));
	QCOMPARE(fixture.CountUsers(imtauth::s_superuserLogin), 1);
	QVERIFY(fixture.StoredSetupToken().isEmpty());
}


void CUserControllerTest::testSetup_RemoteClientWithoutSetupToken()
{
	// The server requires no token: the login window shows no field, as before
	CFixture fixture;
	CRemoteSetupClient client(fixture, false);

	QVERIFY(!client.Setup().IsSetupTokenInputRequired());

	QString errorMessage;
	QVERIFY(client.Setup().CreateSuperuser("Super_Pass_1", QByteArray(), errorMessage));
	QCOMPARE(fixture.CountUsers(imtauth::s_superuserLogin), 1);
}


I_ADD_TEST(CUserControllerTest);


