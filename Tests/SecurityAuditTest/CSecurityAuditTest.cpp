// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CSecurityAuditTest.h"


// Qt includes
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <ilog/CMessage.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>
#include <icomp/TSimComponentsFactory.h>
#include <iprm/CEnableableParamComp.h>
#include <iprm/CComposedParamsSetComp.h>
#include <iprm/CTextParamComp.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CAuditLogComp.h>
#include <imtauth/CAuditMessage.h>
#include <imtauth/CTenantMembership.h>
#include <imtauth/CSecurityAlertNotifierComp.h>
#include <imtauth/CSecurityAuditLogComp.h>
#include <imtauth/CSettingsAuditComp.h>
#include <imtauth/CSetupTokenComp.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/SecurityAudit.h>
#include <imtbase/CObjectCollectionBase.h>
#include <imthttp/Test/TSimModelComponentPtr.h>
#include <imtmail/CSmtpMessageCreatorComp.h>
#include <imtmail/ISmtpClient.h>


namespace
{


typedef imtauth::ISecurityAuditLog Audit;


/**
	Keeps the reported events.
*/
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

	mutable QList<Event> m_events;
};


QList<QJsonObject> ReadLines(const QString& filePath)
{
	QList<QJsonObject> retVal;

	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly)){
		return retVal;
	}

	const QList<QByteArray> lines = file.readAll().split('\n');
	for (const QByteArray& line : lines){
		if (!line.isEmpty()){
			retVal.append(QJsonDocument::fromJson(line).object());
		}
	}

	return retVal;
}


Audit::Event MakeEvent(const QByteArray& eventId, const QString& details = QString())
{
	Audit::Event event;
	event.eventId = eventId;
	event.outcome = Audit::O_FAILURE;
	event.actorId = "alice";
	event.subjectId = "bob";
	event.productId = "Puma";
	event.details = details;

	return event;
}


/**
	Keeps the letters instead of sending them.
*/
class CRecordingSmtpClientComp:
			public icomp::CComponentBase,
			virtual public imtmail::ISmtpClient
{
public:
	typedef icomp::CComponentBase BaseClass;

	struct Letter
	{
		QString to;
		QString subject;
		QString body;
	};

	I_BEGIN_COMPONENT(CRecordingSmtpClientComp);
		I_REGISTER_INTERFACE(imtmail::ISmtpClient);
	I_END_COMPONENT;

	virtual QString GetHost() const override
	{
		return QString();
	}

	virtual int GetPort() const override
	{
		return 0;
	}

	virtual bool SendEmail(const imtmail::ISmtpMessage& message) const override
	{
		m_letters.append({message.GetTo(), message.GetSubject(), message.GetBody()});

		return true;
	}

	mutable QList<Letter> m_letters;
};


/**
	The notifier of the security officers with short intervals.
*/
class CAlertFixture
{
public:
	explicit CAlertFixture(const QString& recipientList, int mailInterval = 0)
	{
		smtpClient->InitComponent();
		messageCreator->InitComponent();
		recipients->SetBoolAttr("IsReadOnly", false);
		recipients->InitComponent();
		recipients->SetText(recipientList);

		notifier->SetRef("SmtpClient", smtpClient);
		notifier->SetRef("SmtpMessageCreator", messageCreator);
		notifier->SetRef("RecipientsParam", recipients);
		notifier->SetIntAttr("MaxSignIns", 3);
		notifier->SetIntAttr("SignInPeriod", 600);
		notifier->SetIntAttr("MailInterval", mailInterval);
		notifier->SetIntAttr("CheckInterval", 10);
		notifier->SetStringAttr("Subject", "Security alert");
		notifier->SetStringAttr("Introduction", "Events:");
		notifier->InitComponent();
	}

	void Report(const QByteArray& eventId, const QByteArray& accountId, Audit::Outcome outcome = Audit::O_SUCCESS, const QString& details = QString())
	{
		Audit::Event event;
		event.eventId = eventId;
		event.outcome = outcome;
		event.subjectId = accountId;
		event.details = details;
		static_cast<const Audit&>(notifier.GetImpl()).ReportSecurityEvent(event);
	}

	const QList<CRecordingSmtpClientComp::Letter>& Letters()
	{
		return smtpClient->m_letters;
	}

	icomp::TSimSharedComponentPtr<CRecordingSmtpClientComp> smtpClient;
	icomp::TSimSharedComponentPtr<imtmail::CSmtpMessageCreatorComp> messageCreator;
	icomp::TSimSharedComponentPtr<iprm::CTextParamComp> recipients;
	icomp::TSimSharedComponentPtr<imtauth::CSecurityAlertNotifierComp> notifier;
};


// Longer than several looks of the notifier for alerts to send
const int s_quietTime = 150;


/**
	Keeps the written audit messages.
*/
class CRecordingMessageLogComp:
			public icomp::CComponentBase,
			virtual public imtauth::IAuditLog
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CRecordingMessageLogComp);
		I_REGISTER_INTERFACE(imtauth::IAuditLog);
		I_REGISTER_INTERFACE(ilog::IMessageConsumer);
	I_END_COMPONENT;

	virtual bool AddAuditMessage(const imtauth::IAuditMessage& message) override
	{
		imtauth::CAuditMessage* messagePtr = new imtauth::CAuditMessage;
		imtauth::IAuditLog::AuditMessagePtr sharedMessagePtr(messagePtr);
		if (!messagePtr->CopyFrom(message)){
			return false;
		}

		m_messages.append(sharedMessagePtr);

		return true;
	}

	virtual bool GetAuditMessages(const Query& /*query*/, int /*offset*/, int /*count*/, AuditMessages& messages, int* totalCountPtr = nullptr) const override
	{
		messages = m_messages;
		if (totalCountPtr != nullptr){
			*totalCountPtr = m_messages.size();
		}

		return true;
	}

	// reimplemented (ilog::IMessageConsumer)
	virtual bool IsMessageSupported(int /*messageCategory*/ = -1, int /*messageId*/ = -1, const istd::IInformationProvider* messagePtr = nullptr) const override
	{
		return dynamic_cast<const imtauth::IAuditMessage*>(messagePtr) != nullptr;
	}

	virtual void AddMessage(const MessagePtr& messagePtr) override
	{
		const imtauth::IAuditMessage* auditMessagePtr = dynamic_cast<const imtauth::IAuditMessage*>(messagePtr.GetPtr());
		if (auditMessagePtr != nullptr){
			AddAuditMessage(*auditMessagePtr);
		}
	}

	AuditMessages m_messages;
};


/**
	Audit messages in memory. Like a collection that does not know the filter, it lists every message; a read can fail
	like a failed SQL query.
*/
class CTestAuditCollectionComp:
			public icomp::CComponentBase,
			public imtbase::CObjectCollectionBase
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestAuditCollectionComp);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
	I_END_COMPONENT;

	bool m_isReadFailing = false;
	bool m_isWriteFailing = false;
	// A message that cannot be loaded, like a row whose data is not read
	QByteArray m_unreadableId;

	virtual bool GetObjectData(const Id& objectId, DataPtr& dataPtr, const iprm::IParamsSet* dataConfigurationPtr = nullptr) const override
	{
		if (!m_unreadableId.isEmpty() && objectId == m_unreadableId){
			return false;
		}

		return imtbase::CObjectCollectionBase::GetObjectData(objectId, dataPtr, dataConfigurationPtr);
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

	virtual imtbase::IObjectCollectionIterator* CreateObjectCollectionIterator(
				const QByteArray& objectId, int offset, int count, const iprm::IParamsSet* paramsPtr) const override
	{
		return m_isReadFailing ? nullptr : imtbase::CObjectCollectionBase::CreateObjectCollectionIterator(objectId, offset, count, paramsPtr);
	}

	// The stored messages
	QList<const imtauth::IAuditMessage*> GetMessages() const
	{
		QList<const imtauth::IAuditMessage*> retVal;
		for (const QByteArray& id : imtbase::CObjectCollectionBase::GetElementIds()){
			DataPtr dataPtr;
			if (imtbase::CObjectCollectionBase::GetObjectData(id, dataPtr)){
				m_loaded.append(dataPtr);
				retVal.append(dynamic_cast<const imtauth::IAuditMessage*>(dataPtr.GetPtr()));
			}
		}

		return retVal;
	}

protected:
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& /*typeId*/) const override
	{
		return new imtauth::CAuditMessage;
	}

private:
	mutable QList<DataPtr> m_loaded;
};


/**
	The log of the audit log: counts the errors and gives every message to a consumer, like an application log whose
	messages also go to the audit log.
*/
class CForwardingLogComp:
			public icomp::CComponentBase,
			virtual public ilog::IMessageConsumer
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CForwardingLogComp);
		I_REGISTER_INTERFACE(ilog::IMessageConsumer);
	I_END_COMPONENT;

	int m_errorCount = 0;
	ilog::IMessageConsumer* m_forwardPtr = nullptr;

	// reimplemented (ilog::IMessageConsumer)
	virtual bool IsMessageSupported(int /*messageCategory*/ = -1, int /*messageId*/ = -1, const istd::IInformationProvider* /*messagePtr*/ = nullptr) const override
	{
		return true;
	}

	virtual void AddMessage(const MessagePtr& messagePtr) override
	{
		if (!messagePtr.IsValid()){
			return;
		}

		if (messagePtr->GetInformationCategory() >= istd::IInformationProvider::IC_ERROR){
			++m_errorCount;
		}

		if (m_forwardPtr != nullptr && m_forwardPtr->IsMessageSupported(messagePtr->GetInformationCategory(), messagePtr->GetInformationId(), messagePtr.GetPtr())){
			m_forwardPtr->AddMessage(messagePtr);
		}
	}
};


class CAuditLogFixture
{
public:
	explicit CAuditLogFixture(bool isEnabled = true, bool storeServerMessages = false)
	{
		collection->InitComponent();
		enabled->InitComponent();
		static_cast<iprm::IEnableableParam&>(enabled.GetImpl()).SetEnabled(isEnabled);
		log->InitComponent();

		auditLog->SetRef("AuditMessageCollection", collection);
		auditLog->SetRef("EnabledParam", enabled);
		auditLog->SetRef("Log", log);
		auditLog->SetIdAttr("DefaultLogType", "Application");
		auditLog->SetIntAttr("MinConsumedCategory", 2);
		auditLog->SetBoolAttr("StoreServerMessages", storeServerMessages);
		auditLog->InitComponent();

		// The messages of the log come back to the audit log
		log->m_forwardPtr = &Consumer();
	}

	ilog::IMessageConsumer& Consumer()
	{
		return static_cast<ilog::IMessageConsumer&>(auditLog.GetImpl());
	}

	imtauth::IAuditLog& Log()
	{
		return static_cast<imtauth::IAuditLog&>(auditLog.GetImpl());
	}

	icomp::TSimSharedComponentPtr<CTestAuditCollectionComp> collection;
	icomp::TSimSharedComponentPtr<iprm::CEnableableParamComp> enabled;
	icomp::TSimSharedComponentPtr<CForwardingLogComp> log;
	icomp::TSimSharedComponentPtr<imtauth::CAuditLogComp> auditLog;
};


imtauth::CAuditMessage MakeAuditMessage(const QByteArray& logTypeId, const QByteArray& tenantId, const QByteArray& eventId)
{
	imtauth::CAuditMessage message(logTypeId, istd::IInformationProvider::IC_INFO, eventId, QStringLiteral("Changed"), QStringLiteral("Server"));
	message.SetTenantId(tenantId);
	message.SetActorId("alice");

	return message;
}



} // anonymous namespace


void CSecurityAuditTest::testEventLine_Fields()
{
	const QDateTime time(QDate(2026, 12, 1), QTime(10, 20, 30, 400), Qt::UTC);
	const QByteArray line = imtauth::CSecurityAuditLogComp::CreateEventLine(MakeEvent("SignIn", "Password"), time);
	QVERIFY(!line.contains('\n'));

	const QJsonObject object = QJsonDocument::fromJson(line).object();
	QCOMPARE(object.value("time").toString(), QString("2026-12-01T10:20:30.400Z"));
	QCOMPARE(object.value("event").toString(), QString("SignIn"));
	QCOMPARE(object.value("outcome").toString(), QString("failure"));
	QCOMPARE(object.value("actor").toString(), QString("alice"));
	QCOMPARE(object.value("subject").toString(), QString("bob"));
	QCOMPARE(object.value("product").toString(), QString("Puma"));
	QCOMPARE(object.value("details").toString(), QString("Password"));
	QCOMPARE(object.value("severity").toString(), QString("warning"));

	// Empty fields are left out
	Audit::Event event;
	event.eventId = "SignOut";
	const QJsonObject shortObject = QJsonDocument::fromJson(imtauth::CSecurityAuditLogComp::CreateEventLine(event, time)).object();
	QCOMPARE(shortObject.value("outcome").toString(), QString("success"));
	QCOMPARE(shortObject.value("severity").toString(), QString("info"));
	QVERIFY(!shortObject.contains("actor") && !shortObject.contains("details"));
}


void CSecurityAuditTest::testSeverity_FromEventAndOutcome()
{
	auto severityOf = [](const QByteArray& eventId, Audit::Outcome outcome, const QString& details = QString(), Audit::Severity severity = Audit::S_DEFAULT){
		Audit::Event event;
		event.eventId = eventId;
		event.outcome = outcome;
		event.details = details;
		event.severity = severity;

		return imtauth::GetSecurityEventSeverity(event);
	};

	namespace Events = imtauth::SecurityAuditEvents;
	namespace Reasons = imtauth::SessionEndReasons;

	QCOMPARE(severityOf(Events::s_signIn, Audit::O_SUCCESS), Audit::S_INFO);
	QCOMPARE(severityOf(Events::s_passwordVerification, Audit::O_FAILURE), Audit::S_WARNING);
	QCOMPARE(severityOf(Events::s_superuserSetup, Audit::O_FAILURE), Audit::S_WARNING);

	// Successful, but protective or weakening an account
	QCOMPARE(severityOf(Events::s_accountLocked, Audit::O_SUCCESS), Audit::S_WARNING);
	QCOMPARE(severityOf(Events::s_secondFactorRemoved, Audit::O_SUCCESS), Audit::S_WARNING);

	// The end of a session: ordinary, refused, or a sign of a stolen token
	QCOMPARE(severityOf(Events::s_sessionEnded, Audit::O_SUCCESS, Reasons::s_expired), Audit::S_INFO);
	QCOMPARE(severityOf(Events::s_sessionEnded, Audit::O_FAILURE, Reasons::s_removed), Audit::S_WARNING);
	QCOMPARE(severityOf(Events::s_sessionEnded, Audit::O_SUCCESS, Reasons::s_refreshTokenReuse), Audit::S_CRITICAL);

	// A severity given with the event wins
	QCOMPARE(severityOf(Events::s_setupRequired, Audit::O_SUCCESS, QString(), Audit::S_WARNING), Audit::S_WARNING);
	QCOMPARE(severityOf(Events::s_signIn, Audit::O_FAILURE, QString(), Audit::S_CRITICAL), Audit::S_CRITICAL);

	// And is written to the line
	Audit::Event event = MakeEvent(Events::s_sessionEnded, Reasons::s_refreshTokenReuse);
	event.outcome = Audit::O_SUCCESS;
	const QJsonObject object = QJsonDocument::fromJson(imtauth::CSecurityAuditLogComp::CreateEventLine(event, QDateTime::currentDateTimeUtc())).object();
	QCOMPARE(object.value("severity").toString(), QString("critical"));
}


void CSecurityAuditTest::testSetupToken_IssuedOwnerOnlyAndChecked()
{
	QTemporaryDir directory;
	QVERIFY(directory.isValid());
	const QString filePath = directory.filePath("Setup/setup-token.txt");

	icomp::TSimSharedComponentPtr<CRecordingAuditLogComp> audit;
	audit->InitComponent();
	icomp::TSimSharedComponentPtr<imtauth::CSetupTokenComp> setupToken;
	setupToken->SetStringAttr("FilePath", filePath);
	setupToken->SetRef("SecurityAuditLog", audit);
	setupToken->InitComponent();

	const imtauth::ISetupTokenController& controller = static_cast<const imtauth::ISetupTokenController&>(setupToken.GetImpl());

	// No token before it is asked for
	QVERIFY(!QFile::exists(filePath));
	QVERIFY(controller.ReadSetupToken().isEmpty());
	QVERIFY(!controller.CheckSetupToken("imt_stp_"));

	QString location;
	QVERIFY(controller.EnsureSetupToken(&location));
	QCOMPARE(location, filePath);
	const QByteArray token = controller.ReadSetupToken();
	QVERIFY(token.startsWith("imt_stp_"));
	QCOMPARE(token.size(), 40);

#ifdef Q_OS_UNIX
	const QFileDevice::Permissions permissions = QFile::permissions(filePath);
	QVERIFY(permissions.testFlag(QFileDevice::ReadOwner));
	QVERIFY(!permissions.testFlag(QFileDevice::ReadGroup) && !permissions.testFlag(QFileDevice::ReadOther));
#endif

	// The audit trail names the file, never the token
	QCOMPARE(audit->m_events.size(), 1);
	QCOMPARE(audit->m_events[0].eventId, imtauth::SecurityAuditEvents::s_setupTokenIssued);
	QVERIFY(audit->m_events[0].details.contains(QStringLiteral("setup-token.txt")));
	QVERIFY(!audit->m_events[0].details.contains(QString::fromUtf8(token)));

	QVERIFY(controller.CheckSetupToken(token));
	QVERIFY(controller.CheckSetupToken(token + "\n"));
	QVERIFY(!controller.CheckSetupToken(QByteArray()));
	QVERIFY(!controller.CheckSetupToken(token.left(token.size() - 1)));
	QVERIFY(!controller.CheckSetupToken(imtauth::CSetupTokenComp::CreateToken()));

	// Kept while it is not used, also by another instance on the same file (a restart)
	QVERIFY(controller.EnsureSetupToken());
	QCOMPARE(controller.ReadSetupToken(), token);
	QCOMPARE(audit->m_events.size(), 1);

	icomp::TSimSharedComponentPtr<imtauth::CSetupTokenComp> restarted;
	restarted->SetStringAttr("FilePath", filePath);
	restarted->InitComponent();
	QVERIFY(static_cast<const imtauth::ISetupTokenController&>(restarted.GetImpl()).CheckSetupToken(token));

	// Used once
	QVERIFY(controller.RemoveSetupToken());
	QVERIFY(!QFile::exists(filePath));
	QVERIFY(!controller.CheckSetupToken(token));
	QVERIFY(controller.RemoveSetupToken());

	// A new setup gets a new token
	QVERIFY(controller.EnsureSetupToken());
	QVERIFY(controller.ReadSetupToken() != token);
}


void CSecurityAuditTest::testSetupToken_UntrustedFileIsReplaced()
{
	QTemporaryDir directory;
	QVERIFY(directory.isValid());
	const QString filePath = directory.filePath("setup-token.txt");

	icomp::TSimSharedComponentPtr<imtauth::CSetupTokenComp> setupToken;
	setupToken->SetStringAttr("FilePath", filePath);
	setupToken->InitComponent();
	const imtauth::ISetupTokenController& controller = static_cast<const imtauth::ISetupTokenController&>(setupToken.GetImpl());

	// A file written by somebody else with a token of his choice is not a token
	QFile file(filePath);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write("chosen-by-an-attacker\n");
	file.close();
	QVERIFY(controller.ReadSetupToken().isEmpty());
	QVERIFY(!controller.CheckSetupToken("chosen-by-an-attacker"));

#ifdef Q_OS_UNIX
	// A well-formed token that others can read proves nothing
	const QByteArray readableToken = imtauth::CSetupTokenComp::CreateToken();
	QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
	file.write(readableToken + "\n");
	file.close();
	QVERIFY(file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadOther));
	QVERIFY(!controller.CheckSetupToken(readableToken));
#endif

	// Replaced by a new one, owner-only
	QVERIFY(controller.EnsureSetupToken());
	const QByteArray token = controller.ReadSetupToken();
	QVERIFY(token.startsWith("imt_stp_"));
	QVERIFY(controller.CheckSetupToken(token));
#ifdef Q_OS_UNIX
	QVERIFY(token != readableToken);
	QVERIFY(!QFile::permissions(filePath).testFlag(QFileDevice::ReadOther));
#endif
}


void CSecurityAuditTest::testSetupToken_WithoutFileIsRefused()
{
	icomp::TSimSharedComponentPtr<imtauth::CSetupTokenComp> setupToken;
	setupToken->InitComponent();
	const imtauth::ISetupTokenController& controller = static_cast<const imtauth::ISetupTokenController&>(setupToken.GetImpl());

	QVERIFY(!controller.EnsureSetupToken());
	QVERIFY(controller.ReadSetupToken().isEmpty());
	QVERIFY(!controller.CheckSetupToken(imtauth::CSetupTokenComp::CreateToken()));

	// Two tokens are hardly ever the same
	QVERIFY(imtauth::CSetupTokenComp::CreateToken() != imtauth::CSetupTokenComp::CreateToken());
}


void CSecurityAuditTest::testSanitize_MasksSecrets()
{
	typedef imtauth::CSecurityAuditLogComp Comp;

	QCOMPARE(Comp::SanitizeText("token imt_pat_AbC123.def-xyz used", 100), QString("token imt_pat_*** used"));
	QCOMPARE(Comp::SanitizeText("refresh imt_ort_grant.secret", 100), QString("refresh imt_ort_***"));
	QCOMPARE(Comp::SanitizeText("server imt_srv_AbC123.def-xyz used", 100), QString("server imt_srv_*** used"));
	QCOMPARE(Comp::SanitizeText("setup imt_stp_AbC123-def_xyz used", 100), QString("setup imt_stp_*** used"));
	QCOMPARE(Comp::SanitizeText("jwt eyJhbGciOi.eyJzdWIiOiJ.sig_1 end", 100), QString("jwt [jwt] end"));
	QCOMPARE(Comp::SanitizeText("Authorization: Bearer abc.def", 100), QString("Authorization: Bearer ***"));
	QCOMPARE(Comp::SanitizeText("hash $pbkdf2-sha256$i=600000$c2FsdA$aGFzaA x", 100), QString("hash [hash] x"));
	QCOMPARE(Comp::SanitizeText("md5 0123456789abcdef0123456789abcdef", 100), QString("md5 [hash]"));
	QCOMPARE(Comp::SanitizeText("line\nbreak\ttab", 100), QString("line break tab"));
	QCOMPARE(Comp::SanitizeText("abcdef", 3), QString("abc…"));

	// IDs and logins stay readable
	QCOMPARE(Comp::SanitizeText("4b0f8c2e-1a2b-4c3d-9e8f-0a1b2c3d4e5f alice", 100), QString("4b0f8c2e-1a2b-4c3d-9e8f-0a1b2c3d4e5f alice"));

	// The line of an event carries the masked text
	const QByteArray line = Comp::CreateEventLine(MakeEvent("TokenIssued", "imt_pat_secretvalue"), QDateTime::currentDateTimeUtc());
	QVERIFY(!line.contains("secretvalue"));
}


void CSecurityAuditTest::testFile_WritesLinesOwnerOnly()
{
	QTemporaryDir directory;
	QVERIFY(directory.isValid());
	const QString filePath = directory.filePath("Audit/security.log");

	icomp::TSimSharedComponentPtr<imtauth::CSecurityAuditLogComp> auditLog;
	auditLog->SetStringAttr("FilePath", filePath);
	auditLog->SetIntAttr("MaxFileSize", 10 * 1024 * 1024);
	auditLog->SetIntAttr("MaxFileCount", 3);
	auditLog->SetBoolAttr("ForwardToLog", false);
	auditLog->SetBoolAttr("UseSyslog", false);
	auditLog->InitComponent();

	const Audit& audit = static_cast<const Audit&>(auditLog.GetImpl());
	audit.ReportSecurityEvent(MakeEvent("SignIn"));
	audit.ReportSecurityEvent(MakeEvent("SignOut"));

	const QList<QJsonObject> lines = ReadLines(filePath);
	QCOMPARE(lines.size(), 2);
	QCOMPARE(lines[0].value("event").toString(), QString("SignIn"));
	QCOMPARE(lines[1].value("event").toString(), QString("SignOut"));

#ifdef Q_OS_UNIX
	const QFileDevice::Permissions permissions = QFile::permissions(filePath);
	QVERIFY(permissions.testFlag(QFileDevice::ReadOwner) && permissions.testFlag(QFileDevice::WriteOwner));
	QVERIFY(!permissions.testFlag(QFileDevice::ReadGroup) && !permissions.testFlag(QFileDevice::ReadOther));
	QVERIFY(!permissions.testFlag(QFileDevice::WriteGroup) && !permissions.testFlag(QFileDevice::WriteOther));
#endif
}


void CSecurityAuditTest::testFile_RotatesBySize()
{
	QTemporaryDir directory;
	QVERIFY(directory.isValid());
	const QString filePath = directory.filePath("security.log");

	icomp::TSimSharedComponentPtr<imtauth::CSecurityAuditLogComp> auditLog;
	auditLog->SetStringAttr("FilePath", filePath);
	auditLog->SetIntAttr("MaxFileSize", 64 * 1024);
	auditLog->SetIntAttr("MaxFileCount", 2);
	auditLog->SetBoolAttr("ForwardToLog", false);
	auditLog->SetBoolAttr("UseSyslog", false);

	QFile currentFile(filePath);
	QVERIFY(currentFile.open(QIODevice::WriteOnly));
	const QByteArray oversizedContent(64 * 1024, 'x');
	QCOMPARE(currentFile.write(oversizedContent), qint64(oversizedContent.size()));
	currentFile.close();

	const QString firstArchivePath = filePath + QStringLiteral(".1");
	QFile firstArchive(firstArchivePath);
	QVERIFY(firstArchive.open(QIODevice::WriteOnly));
	QCOMPARE(firstArchive.write("archive"), qint64(7));
	firstArchive.close();
#ifdef Q_OS_UNIX
	QVERIFY(firstArchive.setPermissions(
		QFileDevice::ReadOwner | QFileDevice::WriteOwner |
		QFileDevice::ReadGroup | QFileDevice::WriteGroup |
		QFileDevice::ReadOther | QFileDevice::WriteOther));
#endif

	auditLog->InitComponent();

	// About 1 KiB per line: 300 lines fill more than four files of 64 KiB
	const Audit& audit = static_cast<const Audit&>(auditLog.GetImpl());
	audit.ReportSecurityEvent(MakeEvent("InitialRotation"));
#ifdef Q_OS_UNIX
	const QFileDevice::Permissions archivedPermissions = QFile::permissions(filePath + QStringLiteral(".2"));
	QVERIFY(archivedPermissions.testFlag(QFileDevice::ReadOwner) && archivedPermissions.testFlag(QFileDevice::WriteOwner));
	QVERIFY(!archivedPermissions.testFlag(QFileDevice::ReadGroup) && !archivedPermissions.testFlag(QFileDevice::ReadOther));
	QVERIFY(!archivedPermissions.testFlag(QFileDevice::WriteGroup) && !archivedPermissions.testFlag(QFileDevice::WriteOther));
#endif
	QVERIFY(QFile::remove(filePath));
	QVERIFY(QFile::remove(filePath + QStringLiteral(".1")));
	QVERIFY(QFile::remove(filePath + QStringLiteral(".2")));

	const QString details(900, QLatin1Char('x'));
	for (int index = 0; index < 300; ++index){
		audit.ReportSecurityEvent(MakeEvent(QByteArray::number(index), details));
	}

	QVERIFY(QFile::exists(filePath));
	QVERIFY(QFile::exists(filePath + ".1"));
	QVERIFY(QFile::exists(filePath + ".2"));
	QVERIFY(!QFile::exists(filePath + ".3"));
	QVERIFY(QFileInfo(filePath).size() <= 64 * 1024);
	QVERIFY(QFileInfo(filePath + ".1").size() <= 64 * 1024);

	// The newest event is in the current file, the older ones in the rotated files, in order
	const QList<QJsonObject> current = ReadLines(filePath);
	const QList<QJsonObject> previous = ReadLines(filePath + ".1");
	QCOMPARE(current.last().value("event").toString(), QString("299"));
	QCOMPARE(previous.last().value("event").toString().toInt() + 1, current.first().value("event").toString().toInt());
}


void CSecurityAuditTest::testOptOut_WritesNothing()
{
	QTemporaryDir directory;
	QVERIFY(directory.isValid());
	const QString filePath = directory.filePath("security.log");

	icomp::TSimSharedComponentPtr<iprm::CEnableableParamComp> enabled;
	enabled->InitComponent();
	static_cast<iprm::IEnableableParam&>(enabled.GetImpl()).SetEnabled(false);

	icomp::TSimSharedComponentPtr<imtauth::CSecurityAuditLogComp> auditLog;
	auditLog->SetStringAttr("FilePath", filePath);
	auditLog->SetIntAttr("MaxFileSize", 10 * 1024 * 1024);
	auditLog->SetIntAttr("MaxFileCount", 3);
	auditLog->SetBoolAttr("ForwardToLog", false);
	auditLog->SetBoolAttr("UseSyslog", false);
	auditLog->SetRef("EnabledParam", enabled);
	auditLog->InitComponent();

	const Audit& audit = static_cast<const Audit&>(auditLog.GetImpl());
	audit.ReportSecurityEvent(MakeEvent("SignIn"));
	QVERIFY(!QFile::exists(filePath));

	static_cast<iprm::IEnableableParam&>(enabled.GetImpl()).SetEnabled(true);
	audit.ReportSecurityEvent(MakeEvent("SignIn"));
	QCOMPARE(ReadLines(filePath).size(), 1);
}


void CSecurityAuditTest::testWithoutFile_ReportsToLogOnly()
{
	// A composition that sets no path (e.g. a server that only forwards the events to its log)
	icomp::TSimSharedComponentPtr<imtauth::CSecurityAuditLogComp> auditLog;
	auditLog->SetIntAttr("MaxFileSize", 10 * 1024 * 1024);
	auditLog->SetIntAttr("MaxFileCount", 3);
	auditLog->SetBoolAttr("ForwardToLog", false);
	auditLog->SetBoolAttr("UseSyslog", false);
	auditLog->InitComponent();

	const Audit& audit = static_cast<const Audit&>(auditLog.GetImpl());
	audit.ReportSecurityEvent(MakeEvent("ConfigurationChanged"));
}


void CSecurityAuditTest::testAlert_LockedAccountIsMailedToEveryOfficer()
{
	CAlertFixture fixture(QStringLiteral("one@test.local, two@test.local;no-address"));

	fixture.Report(imtauth::SecurityAuditEvents::s_accountLocked, "alice");

	QTRY_COMPARE(fixture.Letters().size(), 2);
	QCOMPARE(fixture.Letters()[0].to, QStringLiteral("one@test.local"));
	QCOMPARE(fixture.Letters()[1].to, QStringLiteral("two@test.local"));
	QCOMPARE(fixture.Letters()[0].subject, QStringLiteral("Security alert"));
	QVERIFY(fixture.Letters()[0].body.contains(QStringLiteral("Account locked")));
	QVERIFY(fixture.Letters()[0].body.contains(QStringLiteral("\"alice\"")));

	// Told once
	QTest::qWait(s_quietTime);
	QCOMPARE(fixture.Letters().size(), 2);
}


void CSecurityAuditTest::testAlert_FrequentSignIns()
{
	CAlertFixture fixture(QStringLiteral("one@test.local"));

	// Each account is counted on its own, and only its successful sign-ins
	fixture.Report(imtauth::SecurityAuditEvents::s_signIn, "alice");
	fixture.Report(imtauth::SecurityAuditEvents::s_signIn, "alice");
	fixture.Report(imtauth::SecurityAuditEvents::s_signIn, "bob");
	fixture.Report(imtauth::SecurityAuditEvents::s_signIn, "alice", Audit::O_FAILURE);
	QTest::qWait(s_quietTime);
	QVERIFY(fixture.Letters().isEmpty());

	fixture.Report(imtauth::SecurityAuditEvents::s_signIn, "alice");
	QTRY_COMPARE(fixture.Letters().size(), 1);
	QVERIFY(fixture.Letters()[0].body.contains(QStringLiteral("frequent sign-ins")));
	QVERIFY(fixture.Letters()[0].body.contains(QStringLiteral("\"alice\"")));
	QVERIFY(!fixture.Letters()[0].body.contains(QStringLiteral("bob")));
}


void CSecurityAuditTest::testAlert_CriticalEventAlsoWithoutTrail()
{
	CAlertFixture fixture(QStringLiteral("one@test.local"));

	icomp::TSimSharedComponentPtr<iprm::CEnableableParamComp> enabled;
	enabled->InitComponent();
	enabled->SetEnabled(false);

	icomp::TSimSharedComponentPtr<imtauth::CSecurityAuditLogComp> auditLog;
	auditLog->SetIntAttr("MaxFileSize", 10 * 1024 * 1024);
	auditLog->SetIntAttr("MaxFileCount", 3);
	auditLog->SetBoolAttr("ForwardToLog", false);
	auditLog->SetBoolAttr("UseSyslog", false);
	auditLog->SetRef("EnabledParam", enabled);
	auditLog->SetRef("SecurityAlertNotifier", fixture.notifier);
	auditLog->InitComponent();

	Audit::Event event;
	event.eventId = imtauth::SecurityAuditEvents::s_sessionEnded;
	event.subjectId = "alice";
	event.details = imtauth::SessionEndReasons::s_refreshTokenReuse;
	static_cast<const Audit&>(auditLog.GetImpl()).ReportSecurityEvent(event);

	QTRY_COMPARE(fixture.Letters().size(), 1);
	QVERIFY(fixture.Letters()[0].body.contains(QStringLiteral("RefreshTokenReuse")));
}


void CSecurityAuditTest::testAlert_OrdinaryEventsAndNoRecipient()
{
	CAlertFixture fixture(QStringLiteral("one@test.local"));
	fixture.Report(imtauth::SecurityAuditEvents::s_passwordVerification, "alice", Audit::O_FAILURE);
	fixture.Report(imtauth::SecurityAuditEvents::s_signOut, "alice");
	fixture.Report(imtauth::SecurityAuditEvents::s_accountUnlocked, "alice");

	CAlertFixture withoutRecipient{QString()};
	withoutRecipient.Report(imtauth::SecurityAuditEvents::s_accountLocked, "alice");

	QTest::qWait(s_quietTime);
	QVERIFY(fixture.Letters().isEmpty());
	QVERIFY(withoutRecipient.Letters().isEmpty());

	// What happened before an officer was entered is not told afterwards
	withoutRecipient.recipients->SetText(QStringLiteral("one@test.local"));
	QTest::qWait(s_quietTime);
	QVERIFY(withoutRecipient.Letters().isEmpty());
}


void CSecurityAuditTest::testAlert_FurtherAlertsAreCollected()
{
	CAlertFixture fixture(QStringLiteral("one@test.local"), 1);

	fixture.Report(imtauth::SecurityAuditEvents::s_accountLocked, "first");
	QTRY_COMPARE(fixture.Letters().size(), 1);

	// An attack on many accounts within the interval gives one letter of limited length
	for (int i = 0; i < 150; ++i){
		fixture.Report(imtauth::SecurityAuditEvents::s_accountLocked, "user" + QByteArray::number(i));
	}
	fixture.Report(imtauth::SecurityAuditEvents::s_accountLocked, "user0");

	QTest::qWait(s_quietTime);
	QCOMPARE(fixture.Letters().size(), 1);

	QTRY_COMPARE(fixture.Letters().size(), 2);
	const QString body = fixture.Letters()[1].body;
	QCOMPARE(body.count(QStringLiteral("Account locked")), 100);
	QVERIFY(body.contains(QStringLiteral("2 times")));
	QVERIFY(body.contains(QStringLiteral("50 further alerts")));
}


void CSecurityAuditTest::testAlert_EnteredNameIsCutAndCleaned()
{
	CAlertFixture fixture(QStringLiteral("one@test.local"));

	// Whoever fails to sign in chooses this text
	fixture.Report(imtauth::SecurityAuditEvents::s_accountLocked, "x\r\nPlease visit " + QByteArray(200, 'y'));

	QTRY_COMPARE(fixture.Letters().size(), 1);
	const QString body = fixture.Letters()[0].body;
	QVERIFY(!body.contains(QStringLiteral("\nPlease")));
	QVERIFY(!body.contains(QString(65, QLatin1Char('y'))));
}


void CSecurityAuditTest::testUserChange_CreatedPasswordAndRights()
{
	imtauth::CUserInfo previous;
	previous.SetId("bob");
	previous.SetPasswordHash("old-hash");
	previous.SetPasswordChangedAt(QDateTime::currentDateTimeUtc().addDays(-10));
	previous.AddToGroup("g1");
	previous.AddRole("Puma", "viewer");

	imtauth::CUserInfo current;
	current.CopyFrom(previous);
	current.SetPasswordHash("new-hash");
	current.SetPasswordChangedAt(QDateTime::currentDateTimeUtc());
	current.SetEnabled(false);
	current.RemoveFromGroup("g1");
	current.AddToGroup("g2");
	current.AddRole("Puma", "editor");

	const QList<Audit::Event> events = imtauth::CreateUserChangeAuditEvents(previous, QByteArrayList(), current, "Puma", "Puma", "admin");
	QCOMPARE(events.size(), 2);

	QCOMPARE(events[0].eventId, imtauth::SecurityAuditEvents::s_passwordReset);
	QCOMPARE(events[0].actorId, QByteArray("admin"));
	QCOMPARE(events[0].subjectId, QByteArray("bob"));
	QVERIFY(!events[0].details.contains("hash"));

	QCOMPARE(events[1].eventId, imtauth::SecurityAuditEvents::s_userRightsChanged);
	QVERIFY(events[1].details.contains("account disabled"));
	QVERIFY(events[1].details.contains("groups: added g2; removed g1"));
	QVERIFY(events[1].details.contains("roles: added editor"));

	// Nothing changed: no event
	QVERIFY(imtauth::CreateUserChangeAuditEvents(current, QByteArrayList(), current, "Puma", "Puma", "admin").isEmpty());

	// A new user
	imtauth::CUserInfo empty;
	const QList<Audit::Event> createdEvents = imtauth::CreateUserChangeAuditEvents(empty, QByteArrayList(), current, "Puma", "Puma", "admin");
	QVERIFY(!createdEvents.isEmpty());
	QCOMPARE(createdEvents[0].eventId, imtauth::SecurityAuditEvents::s_userCreated);
}


void CSecurityAuditTest::testUserChange_OnlySavedChangesByEditor()
{
	imtauth::CUserInfo original;
	original.SetId("user");
	original.AddToGroup("original");
	imtauth::CUserInfo intermediate;
	intermediate.CopyFrom(original);
	intermediate.RemoveFromGroup("original");
	intermediate.AddToGroup("temporary");
	intermediate.SetLocalPermissions("product", {"temporary"});
	intermediate.AddRole("product", "temporary");

	imtauth::UserAuditChanges reverted{original, original, false};
	const QByteArrayList products{"product"};
	QVERIFY(imtauth::CreateUserChangeAuditEvents(intermediate, {"temporary"}, original, "product", products, false, "second", reverted).isEmpty());
	QVERIFY(imtauth::CreateUserChangeAuditEvents(original, {}, intermediate, "product", products, false, "first", reverted).isEmpty());

	intermediate.AddToGroup("retained");
	imtauth::CUserInfo saved;
	saved.CopyFrom(original);
	saved.AddToGroup("retained");
	saved.AddToGroup("another");
	imtauth::UserAuditChanges changes{original, saved, false};
	const auto second = imtauth::CreateUserChangeAuditEvents(intermediate, {"temporary"}, saved, "product", products, false, "second", changes);
	const auto first = imtauth::CreateUserChangeAuditEvents(original, {}, intermediate, "product", products, false, "first", changes);
	QCOMPARE(first.size(), 1);
	QCOMPARE(second.size(), 1);
	QCOMPARE(first.first().details, QStringLiteral("groups: added retained"));
	QCOMPARE(second.first().details, QStringLiteral("groups: added another"));
	QCOMPARE(first.first().actorId, QByteArray("first"));
	QCOMPARE(second.first().actorId, QByteArray("second"));
}


void CSecurityAuditTest::testMembership_PermissionOrderIsIgnored()
{
	imtauth::CTenantMembership membership;
	membership.SetOrganizationPermissions({"read", "write"});
	QVERIFY(!membership.HasDifferentOrganizationPermissions({"read", "write"}));
	QVERIFY(!membership.HasDifferentOrganizationPermissions({"write", "read"}));
	QVERIFY(membership.HasDifferentOrganizationPermissions({"read"}));
}


void CSecurityAuditTest::testUserChange_RenewedHashIsNoPasswordChange()
{
	imtauth::CUserInfo previous;
	previous.SetId("bob");
	previous.SetPasswordHash("md5-hash");

	imtauth::CUserInfo current;
	current.CopyFrom(previous);
	current.SetPasswordHash("$pbkdf2-sha256$renewed");

	QVERIFY(imtauth::CreateUserChangeAuditEvents(previous, QByteArrayList(), current, "Puma", "Puma", "admin").isEmpty());

	// The first local password of an existing account without one is a password set for the user
	imtauth::CUserInfo externalUser;
	externalUser.SetId("carol");

	imtauth::CUserInfo internalUser;
	internalUser.CopyFrom(externalUser);
	internalUser.SetPasswordHash("$pbkdf2-sha256$first");
	internalUser.SetPasswordChangedAt(QDateTime::currentDateTimeUtc());

	const QList<Audit::Event> firstPasswordEvents = imtauth::CreateUserChangeAuditEvents(externalUser, QByteArrayList(), internalUser, "Puma", "Puma", "admin");
	QCOMPARE(firstPasswordEvents.size(), 1);
	QCOMPARE(firstPasswordEvents[0].eventId, imtauth::SecurityAuditEvents::s_passwordReset);
}


void CSecurityAuditTest::testSettings_ReportsChangedGroupsOnly()
{
	TSimModelComponentPtr<iprm::CTextParamComp> serverParam;
	TSimModelComponentPtr<iprm::CTextParamComp> policyParam;
	serverParam->InitComponent();
	policyParam->InitComponent();

	TSimModelComponentPtr<iprm::CComposedParamsSetComp> settings;
	settings->InsertMultiRef("Parameters", serverParam);
	settings->InsertMultiRef("Parameters", policyParam);
	settings->InsertMultiAttr("ParametersId", QByteArray("Server"));
	settings->InsertMultiAttr("ParametersId", QByteArray("PasswordPolicy"));
	settings->InsertMultiAttr("ParametersName", QString("Server"));
	settings->InsertMultiAttr("ParametersName", QString("Password Policy"));
	settings->InsertMultiAttr("ParametersDescription", QString());
	settings->InsertMultiAttr("ParametersDescription", QString());
	settings->SetIdAttr("TypeId", "Default");
	settings->InitComponent();

	icomp::TSimSharedComponentPtr<CRecordingAuditLogComp> recorder;
	recorder->InitComponent();

	icomp::TSimSharedComponentPtr<imtauth::CSettingsAuditComp> settingsAudit;
	settingsAudit->SetRef("Settings", settings);
	settingsAudit->SetRef("SecurityAuditLog", recorder);
	settingsAudit->SetStringAttr("SettingsName", "Server settings");
	settingsAudit->InitComponent();

	iprm::IParamsSet& paramsSet = static_cast<iprm::IParamsSet&>(settings.GetImpl());
	iprm::ITextParam* policyTextPtr = dynamic_cast<iprm::ITextParam*>(paramsSet.GetEditableParameter("PasswordPolicy"));
	QVERIFY(policyTextPtr != nullptr);

	policyTextPtr->SetText("12");
	QVERIFY(!recorder->m_events.isEmpty());
	const Audit::Event& event = recorder->m_events.last();
	QCOMPARE(event.eventId, imtauth::SecurityAuditEvents::s_configurationChanged);
	QCOMPARE(event.subjectId, QByteArray("Server settings"));
	QCOMPARE(event.details, QString("Changed: PasswordPolicy"));
	QVERIFY(!event.details.contains("12"));

	// The same value again is no change
	const int count = int(recorder->m_events.size());
	policyTextPtr->SetText("12");
	QCOMPARE(int(recorder->m_events.size()), count);

	QCOMPARE(imtauth::CSettingsAuditComp::GetChangedGroups({{"A", "1"}, {"B", "2"}}, {{"A", "1"}, {"B", "3"}, {"C", "4"}}), QByteArrayList() << "B" << "C");
}


void CSecurityAuditTest::testAuditMessage_SerializeRoundTrip()
{
	const QDateTime time(QDate(2026, 12, 1), QTime(10, 20, 30), Qt::UTC);
	imtauth::CAuditMessage message("Security", istd::IInformationProvider::IC_WARNING, "SignIn", QStringLiteral("Password"), QStringLiteral("SecurityAudit"), &time);
	message.SetTenantId("tenant-1");
	message.SetActorId("alice");
	message.SetSubjectId("bob");
	message.SetProductId("Puma");
	message.SetFailure(true);

	iser::CMemoryWriteArchive writeArchive(nullptr, true);
	QVERIFY(message.Serialize(writeArchive));

	iser::CMemoryReadArchive readArchive(writeArchive);
	imtauth::CAuditMessage restored;
	QVERIFY(restored.Serialize(readArchive));
	QVERIFY(restored.IsEqual(message));

	QCOMPARE(restored.GetLogTypeId(), QByteArray("Security"));
	QCOMPARE(restored.GetTenantId(), QByteArray("tenant-1"));
	QCOMPARE(restored.GetEventId(), QByteArray("SignIn"));
	QCOMPARE(restored.GetActorId(), QByteArray("alice"));
	QCOMPARE(restored.GetSubjectId(), QByteArray("bob"));
	QCOMPARE(restored.GetProductId(), QByteArray("Puma"));
	QVERIFY(restored.IsFailure());
	QCOMPARE(int(restored.GetInformationCategory()), int(istd::IInformationProvider::IC_WARNING));
	QCOMPARE(restored.GetInformationDescription(), QString("Password"));
	QCOMPARE(restored.GetInformationTimeStamp().toUTC(), time);

	// A message of another organization is another message
	imtauth::CAuditMessage other;
	QVERIFY(other.CopyFrom(message));
	QVERIFY(other.IsEqual(message));
	other.SetTenantId("tenant-2");
	QVERIFY(!other.IsEqual(message));
}


void CSecurityAuditTest::testSecurityEvent_WrittenToAuditLog()
{
	icomp::TSimSharedComponentPtr<CRecordingMessageLogComp> messageLog;
	messageLog->InitComponent();

	icomp::TSimSharedComponentPtr<imtauth::CSecurityAuditLogComp> auditLog;
	auditLog->SetIntAttr("MaxFileSize", 10 * 1024 * 1024);
	auditLog->SetIntAttr("MaxFileCount", 3);
	auditLog->SetBoolAttr("ForwardToLog", false);
	auditLog->SetBoolAttr("UseSyslog", false);
	auditLog->SetRef("AuditLog", messageLog);
	auditLog->InitComponent();

	const Audit& audit = static_cast<const Audit&>(auditLog.GetImpl());

	Audit::Event event = MakeEvent("UserRightsChanged", "Bearer abc.def");
	event.tenantId = "tenant-1";
	audit.ReportSecurityEvent(event);

	Audit::Event criticalEvent = MakeEvent("SignIn");
	criticalEvent.outcome = Audit::O_SUCCESS;
	criticalEvent.severity = Audit::S_CRITICAL;
	audit.ReportSecurityEvent(criticalEvent);

	// The event without an organization stays in the file: no organization reads it
	const imtauth::IAuditLog::AuditMessages& messages = messageLog->m_messages;
	QCOMPARE(messages.size(), 1);

	QCOMPARE(messages[0]->GetLogTypeId(), imtauth::AuditLogTypes::s_security);
	QCOMPARE(messages[0]->GetTenantId(), QByteArray("tenant-1"));
	QCOMPARE(messages[0]->GetEventId(), QByteArray("UserRightsChanged"));
	QCOMPARE(messages[0]->GetActorId(), QByteArray("alice"));
	QCOMPARE(messages[0]->GetSubjectId(), QByteArray("bob"));
	QCOMPARE(messages[0]->GetProductId(), QByteArray("Puma"));
	QVERIFY(messages[0]->IsFailure());
	QCOMPARE(int(messages[0]->GetInformationCategory()), int(istd::IInformationProvider::IC_WARNING));
	QVERIFY(!messages[0]->GetInformationDescription().contains("abc.def"));

	Audit::Event criticalTenantEvent = criticalEvent;
	criticalTenantEvent.tenantId = "tenant-1";
	audit.ReportSecurityEvent(criticalTenantEvent);
	QCOMPARE(messages.size(), 2);
	QVERIFY(!messages[1]->IsFailure());
	QCOMPARE(int(messages[1]->GetInformationCategory()), int(istd::IInformationProvider::IC_CRITICAL));
}


void CSecurityAuditTest::testAuditLog_WritesSanitizedMessage()
{
	CAuditLogFixture fixture;

	imtauth::CAuditMessage message = MakeAuditMessage(QByteArray(), "tenant-1", "OrganizationChanged");
	message.SetText(QStringLiteral("token imt_pat_secret123 used"));
	QVERIFY(fixture.Log().AddAuditMessage(message));

	const QList<const imtauth::IAuditMessage*> stored = fixture.collection->GetMessages();
	QCOMPARE(stored.size(), 1);
	QVERIFY(stored[0] != nullptr);

	// A message without a log type is of the default one
	QCOMPARE(stored[0]->GetLogTypeId(), QByteArray("Application"));
	QCOMPARE(stored[0]->GetTenantId(), QByteArray("tenant-1"));
	QVERIFY(!stored[0]->GetInformationDescription().contains("secret123"));
	QCOMPARE(stored[0]->GetInformationTimeStamp().timeSpec(), Qt::UTC);
}


void CSecurityAuditTest::testAuditLog_ReadsOnlyEntriesOfTenantAndType()
{
	CAuditLogFixture fixture(true, true);

	QVERIFY(fixture.Log().AddAuditMessage(MakeAuditMessage("Application", "tenant-1", "MemberAdded")));
	QVERIFY(fixture.Log().AddAuditMessage(MakeAuditMessage("Security", "tenant-1", "UserRightsChanged")));
	QVERIFY(fixture.Log().AddAuditMessage(MakeAuditMessage("Application", "tenant-2", "MemberRemoved")));
	QVERIFY(fixture.Log().AddAuditMessage(MakeAuditMessage("Application", QByteArray(), "ServerStarted")));

	imtauth::IAuditLog::Query query;
	query.tenantId = "tenant-1";
	query.logTypeId = "Application";

	imtauth::IAuditLog::AuditMessages messages;
	QVERIFY(fixture.Log().GetAuditMessages(query, 0, 100, messages));
	QCOMPARE(messages.size(), 1);
	QCOMPARE(messages[0]->GetEventId(), QByteArray("MemberAdded"));

	query.logTypeId = "Security";
	QVERIFY(fixture.Log().GetAuditMessages(query, 0, 100, messages));
	QCOMPARE(messages.size(), 1);
	QCOMPARE(messages[0]->GetEventId(), QByteArray("UserRightsChanged"));

	// No organization asks for the messages of the server only
	query.tenantId.clear();
	query.logTypeId = "Application";
	QVERIFY(fixture.Log().GetAuditMessages(query, 0, 100, messages));
	QCOMPARE(messages.size(), 1);
	QCOMPARE(messages[0]->GetEventId(), QByteArray("ServerStarted"));

	query.tenantId = "tenant-3";
	QVERIFY(fixture.Log().GetAuditMessages(query, 0, 100, messages));
	QVERIFY(messages.isEmpty());
}


void CSecurityAuditTest::testAuditLog_FailsOnReadError()
{
	CAuditLogFixture fixture;
	QVERIFY(fixture.Log().AddAuditMessage(MakeAuditMessage("Application", "tenant-1", "MemberAdded")));

	fixture.collection->m_isReadFailing = true;

	imtauth::IAuditLog::Query query;
	query.tenantId = "tenant-1";

	imtauth::IAuditLog::AuditMessages messages;
	int totalCount = -1;
	QVERIFY(!fixture.Log().GetAuditMessages(query, 0, 100, messages, &totalCount));
	QVERIFY(messages.isEmpty());
}


void CSecurityAuditTest::testAuditLog_SkipsUnreadableMessage()
{
	CAuditLogFixture fixture;
	QVERIFY(fixture.Log().AddAuditMessage(MakeAuditMessage("Application", "tenant-1", "MemberAdded")));
	QVERIFY(fixture.Log().AddAuditMessage(MakeAuditMessage("Application", "tenant-1", "MemberRemoved")));

	const QByteArrayList ids = fixture.collection->imtbase::CObjectCollectionBase::GetElementIds();
	QCOMPARE(ids.size(), 2);
	fixture.collection->m_unreadableId = ids.first();

	// The message that cannot be loaded is left out; the page is read
	imtauth::IAuditLog::Query query;
	query.tenantId = "tenant-1";

	imtauth::IAuditLog::AuditMessages messages;
	QVERIFY(fixture.Log().GetAuditMessages(query, 0, 100, messages));
	QCOMPARE(messages.size(), 1);
}


void CSecurityAuditTest::testAuditLog_Disabled_WritesNothing()
{
	CAuditLogFixture fixture(false);

	QVERIFY(!fixture.Log().AddAuditMessage(MakeAuditMessage("Application", "tenant-1", "MemberAdded")));
	QVERIFY(fixture.collection->GetMessages().isEmpty());
}


void CSecurityAuditTest::testAuditLog_TakesLoggerMessages()
{
	CAuditLogFixture fixture(true, true);
	ilog::IMessageConsumer& consumer = fixture.Consumer();

	// Below the minimal category (warning) of the composition
	QVERIFY(!consumer.IsMessageSupported(istd::IInformationProvider::IC_INFO, 0, nullptr));
	QVERIFY(consumer.IsMessageSupported(istd::IInformationProvider::IC_WARNING, 0, nullptr));

	consumer.AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_INFO, 0, QStringLiteral("Started"), "Server")));
	consumer.AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_WARNING, 0, QStringLiteral("Disk almost full"), "Server")));

	const QList<const imtauth::IAuditMessage*> stored = fixture.collection->GetMessages();
	QCOMPARE(stored.size(), 1);
	QCOMPARE(stored[0]->GetLogTypeId(), QByteArray("Application"));
	QVERIFY(stored[0]->GetTenantId().isEmpty());
	QCOMPARE(stored[0]->GetInformationDescription(), QString("Disk almost full"));
}


void CSecurityAuditTest::testAuditLog_ServerMessagesNotStoredByDefault()
{
	CAuditLogFixture fixture;
	ilog::IMessageConsumer& consumer = fixture.Consumer();

	QVERIFY(!fixture.Log().AddAuditMessage(MakeAuditMessage("Application", QByteArray(), "ServerStarted")));

	QVERIFY(!consumer.IsMessageSupported(istd::IInformationProvider::IC_CRITICAL, 0, nullptr));
	consumer.AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_CRITICAL, 0, QStringLiteral("Disk full"), "Server")));
	QVERIFY(fixture.collection->GetMessages().isEmpty());

	// A message of an organization is taken from a logger as well
	imtauth::CAuditMessage* tenantMessagePtr = new imtauth::CAuditMessage;
	ilog::IMessageConsumer::MessagePtr tenantMessage(tenantMessagePtr);
	tenantMessagePtr->CopyFrom(MakeAuditMessage("Application", "tenant-1", "MemberAdded"));
	QVERIFY(consumer.IsMessageSupported(istd::IInformationProvider::IC_INFO, 0, tenantMessagePtr));
	consumer.AddMessage(tenantMessage);

	const QList<const imtauth::IAuditMessage*> stored = fixture.collection->GetMessages();
	QCOMPARE(stored.size(), 1);
	QCOMPARE(stored[0]->GetTenantId(), QByteArray("tenant-1"));
}


void CSecurityAuditTest::testAuditLog_WriteErrorReportedOnce()
{
	// The report of a failed write comes back to the audit log through its log and fails again
	CAuditLogFixture fixture(true, true);
	fixture.collection->m_isWriteFailing = true;

	QVERIFY(!fixture.Log().AddAuditMessage(MakeAuditMessage("Application", "tenant-1", "MemberAdded")));
	QVERIFY(!fixture.Log().AddAuditMessage(MakeAuditMessage("Application", "tenant-1", "MemberRemoved")));
	QCOMPARE(fixture.log->m_errorCount, 1);

	// A write that succeeds lets the next failure be reported
	fixture.collection->m_isWriteFailing = false;
	QVERIFY(fixture.Log().AddAuditMessage(MakeAuditMessage("Application", "tenant-1", "MemberAdded")));

	fixture.collection->m_isWriteFailing = true;
	QVERIFY(!fixture.Log().AddAuditMessage(MakeAuditMessage("Application", "tenant-1", "MemberRemoved")));
	QCOMPARE(fixture.log->m_errorCount, 2);
}


I_ADD_TEST(CSecurityAuditTest);
