// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CSmtpClientTest.h"


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QMutex>
#include <QtCore/QMutexLocker>
#include <QtNetwork/QSslCertificate>
#include <QtNetwork/QSslKey>
#include <QtNetwork/QSslSocket>
#include <QtNetwork/QTcpServer>

// OpenSSL includes
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <ilog/IMessageConsumer.h>
#include <iprm/COptionsManager.h>
#include <iprm/CSelectionParam.h>
#include <istd/IInformationProvider.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtmail/CSmtpClientComp.h>
#include <imtmail/CSmtpMessage.h>


namespace
{


/// The certificate of the server: made in initTestCase(), the TLS backend of Qt needs the application
QSslCertificate& GetCertificate()
{
	static QSslCertificate s_certificate;

	return s_certificate;
}


QSslKey& GetKey()
{
	static QSslKey s_key;

	return s_key;
}


/**
	A self-signed certificate for localhost and its key, made at run time: no key is kept in the repository.
	The client of the test does not verify the server.
*/
bool CreateCertificate(QSslCertificate& certificate, QSslKey& key)
{
	EVP_PKEY* keyPtr = EVP_RSA_gen(2048);
	if (keyPtr == nullptr){
		return false;
	}

	X509* certificatePtr = X509_new();
	X509_set_version(certificatePtr, 2);
	ASN1_INTEGER_set(X509_get_serialNumber(certificatePtr), 1);
	X509_gmtime_adj(X509_getm_notBefore(certificatePtr), -3600);
	X509_gmtime_adj(X509_getm_notAfter(certificatePtr), 24 * 3600);
	X509_set_pubkey(certificatePtr, keyPtr);

	X509_NAME* namePtr = X509_get_subject_name(certificatePtr);
	X509_NAME_add_entry_by_txt(namePtr, "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char*>("localhost"), -1, -1, 0);
	X509_set_issuer_name(certificatePtr, namePtr);

	bool retVal = (X509_sign(certificatePtr, keyPtr, EVP_sha256()) > 0);
	if (retVal){
		BIO* certificateBioPtr = BIO_new(BIO_s_mem());
		BIO* keyBioPtr = BIO_new(BIO_s_mem());
		retVal = (PEM_write_bio_X509(certificateBioPtr, certificatePtr) > 0);
		retVal = retVal && (PEM_write_bio_PrivateKey(keyBioPtr, keyPtr, nullptr, nullptr, 0, nullptr, nullptr) > 0);
		if (retVal){
			char* dataPtr = nullptr;
			long size = BIO_get_mem_data(certificateBioPtr, &dataPtr);
			certificate = QSslCertificate(QByteArray(dataPtr, int(size)), QSsl::Pem);

			size = BIO_get_mem_data(keyBioPtr, &dataPtr);
			key = QSslKey(QByteArray(dataPtr, int(size)), QSsl::Rsa, QSsl::Pem, QSsl::PrivateKey);
		}

		BIO_free(certificateBioPtr);
		BIO_free(keyBioPtr);
	}

	X509_free(certificatePtr);
	EVP_PKEY_free(keyPtr);

	return retVal && !certificate.isNull() && !key.isNull();
}


/**
	SMTP server of the test. It accepts any login, counts the messages and keeps every command with the state of the
	encryption when it was received.
*/
class CTestSmtpServer: public QTcpServer
{
public:
	enum Mode
	{
		/// Implicit TLS from the start of the connection
		M_TLS,
		/// Unencrypted at the start, STARTTLS if offered
		M_PLAIN
	};

	struct Command
	{
		QByteArray line;
		bool isEncrypted = false;
	};

	explicit CTestSmtpServer(Mode mode)
		:m_mode(mode)
	{
		listen(QHostAddress::LocalHost, 0);
	}

	bool isStartTlsOffered = true;
	bool isDataInjectedAfterStartTls = false;

	int messagesCount = 0;
	int connectionsCount = 0;
	QList<Command> commands;

	int CountCommands(const QByteArray& verb) const
	{
		int retVal = 0;
		for (const Command& command : commands){
			if (command.line.startsWith(verb)){
				++retVal;
			}
		}

		return retVal;
	}

	bool AreEncrypted(const QByteArray& verb) const
	{
		bool retVal = false;
		for (const Command& command : commands){
			if (command.line.startsWith(verb)){
				if (!command.isEncrypted){
					return false;
				}

				retVal = true;
			}
		}

		return retVal;
	}

protected:
	struct Session
	{
		bool isData = false;
		int authLinesCount = 0;
	};

	// reimplemented (QTcpServer)
	virtual void incomingConnection(qintptr socketDescriptor) override
	{
		QSslSocket* socketPtr = new QSslSocket(this);
		if (!socketPtr->setSocketDescriptor(socketDescriptor)){
			delete socketPtr;

			return;
		}

		++connectionsCount;

		socketPtr->setLocalCertificate(GetCertificate());
		socketPtr->setPrivateKey(GetKey());
		socketPtr->setPeerVerifyMode(QSslSocket::VerifyNone);

		std::shared_ptr<Session> sessionPtr = std::make_shared<Session>();
		connect(socketPtr, &QSslSocket::readyRead, socketPtr, [this, socketPtr, sessionPtr](){
			OnReadyRead(*socketPtr, *sessionPtr);
		});
		connect(socketPtr, &QSslSocket::disconnected, socketPtr, &QObject::deleteLater);

		if (m_mode == M_TLS){
			connect(socketPtr, &QSslSocket::encrypted, socketPtr, [socketPtr](){
				socketPtr->write("220 localhost test ready\r\n");
			});

			socketPtr->startServerEncryption();
		}
		else{
			socketPtr->write("220 localhost test ready\r\n");
		}
	}

private:
	void OnReadyRead(QSslSocket& socket, Session& session)
	{
		while (socket.canReadLine()){
			QByteArray line = socket.readLine();
			if (line.endsWith("\r\n")){
				line.chop(2);
			}

			if (session.isData){
				if (line == "."){
					session.isData = false;
					++messagesCount;
					socket.write("250 OK queued\r\n");
				}

				continue;
			}

			if (session.authLinesCount > 0){
				commands.append({QByteArrayLiteral("(login)"), socket.isEncrypted()});

				--session.authLinesCount;
				socket.write((session.authLinesCount > 0) ? "334 UGFzc3dvcmQ6\r\n" : "235 Authentication succeeded\r\n");

				continue;
			}

			commands.append({line, socket.isEncrypted()});

			const QByteArray verb = line.split(' ').first().toUpper();
			if (verb == "EHLO"){
				const bool isStartTls = isStartTlsOffered && (m_mode == M_PLAIN) && !socket.isEncrypted();
				socket.write(isStartTls ? "250-localhost\r\n250-STARTTLS\r\n250 AUTH LOGIN\r\n" : "250-localhost\r\n250 AUTH LOGIN\r\n");
			}
			else if (verb == "STARTTLS"){
				if (!isStartTlsOffered || socket.isEncrypted()){
					socket.write("502 Command not implemented\r\n");
				}
				else{
					socket.write(isDataInjectedAfterStartTls ? "220 Go ahead\r\n250 Injected\r\n" : "220 Go ahead\r\n");
					socket.startServerEncryption();
				}
			}
			else if (verb == "AUTH"){
				session.authLinesCount = 2;
				socket.write("334 VXNlcm5hbWU6\r\n");
			}
			else if ((verb == "MAIL") || (verb == "RCPT")){
				socket.write("250 OK\r\n");
			}
			else if (verb == "DATA"){
				session.isData = true;
				socket.write("354 End data with <CR><LF>.<CR><LF>\r\n");
			}
			else if (verb == "QUIT"){
				socket.write("221 Bye\r\n");
				socket.disconnectFromHost();
			}
			else{
				socket.write("502 Command not implemented\r\n");
			}
		}
	}

	Mode m_mode;
};


/// Log of the client: its messages are written on its thread
class CTestLogComp:
			public icomp::CComponentBase,
			virtual public ilog::IMessageConsumer
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestLogComp);
		I_REGISTER_INTERFACE(ilog::IMessageConsumer);
	I_END_COMPONENT;

	bool Contains(const QString& text) const
	{
		QMutexLocker locker(&m_mutex);

		for (const QString& message : m_messages){
			if (message.contains(text)){
				return true;
			}
		}

		return false;
	}

	/// The client has reported the result of the delivery
	bool IsDeliveryFinished() const
	{
		return Contains(QStringLiteral("is sent")) || Contains(QStringLiteral("Failed to send"));
	}

	QString GetText() const
	{
		QMutexLocker locker(&m_mutex);

		return m_messages.join('\n');
	}

	// reimplemented (ilog::IMessageConsumer)
	virtual bool IsMessageSupported(int /*messageCategory*/, int /*messageId*/, const istd::IInformationProvider* /*messagePtr*/) const override
	{
		return true;
	}

	virtual void AddMessage(const MessagePtr& messagePtr) override
	{
		if (messagePtr.IsValid()){
			QMutexLocker locker(&m_mutex);

			m_messages.append(messagePtr->GetInformationDescription());
		}
	}

private:
	mutable QMutex m_mutex;
	QStringList m_messages;
};


/// Selection of the encryption, e.g. of the settings
class CTestSelectionComp:
			public icomp::CComponentBase,
			public iprm::CSelectionParam
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestSelectionComp);
		I_REGISTER_INTERFACE(iprm::ISelectionParam);
	I_END_COMPONENT;

	CTestSelectionComp()
	{
		m_options.InsertOption(QStringLiteral("None"), "none");
		m_options.InsertOption(QStringLiteral("SSL/TLS"), "ssl");
		m_options.InsertOption(QStringLiteral("STARTTLS"), "startTls");

		SetSelectionConstraints(&m_options);
	}

	/// The options of ImtHttpServerVoce/SmtpServerParams instead
	void UseSmtpServerParamsOptions()
	{
		m_options.ResetOptions();
		m_options.InsertOption(QStringLiteral("TLS from the start (port 465)"), "Tls");
		m_options.InsertOption(QStringLiteral("STARTTLS (port 587 or 25)"), "StartTls");
	}

private:
	iprm::COptionsManager m_options;
};


typedef icomp::TSimSharedComponentPtr<imtmail::CSmtpClientComp> ClientPtr;
typedef icomp::TSimSharedComponentPtr<CTestLogComp> LogPtr;
typedef icomp::TSimSharedComponentPtr<CTestSelectionComp> SelectionPtr;


ClientPtr CreateClient(const CTestSmtpServer& server, LogPtr& logPtr, const QByteArray& encryption, const QByteArray& user, SelectionPtr* encryptionParamPtr = nullptr)
{
	ClientPtr retVal;
	retVal->SetStringAttr("Host", QStringLiteral("127.0.0.1"));
	retVal->SetIntAttr("Port", server.serverPort());
	retVal->SetIntAttr("Timeout", 3000);
	retVal->SetIntAttr("MaxAttempts", 1);
	retVal->SetBoolAttr("VerifyServerCertificate", false);
	if (!encryption.isEmpty()){
		retVal->SetIdAttr("Encryption", encryption);
	}

	if (!user.isEmpty()){
		retVal->SetIdAttr("User", user);
		retVal->SetIdAttr("Password", "secret");
	}

	if (encryptionParamPtr != nullptr){
		retVal->SetRef("EncryptionParam", *encryptionParamPtr);
	}

	retVal->SetRef("Log", logPtr);
	retVal->InitComponent();

	return retVal;
}


bool Send(ClientPtr& clientPtr)
{
	const imtmail::ISmtpClient& client = *clientPtr;

	imtmail::CSmtpMessage message;
	message.SetFrom(QStringLiteral("server@test.local"));
	message.SetTo(QStringLiteral("user@test.local"));
	message.SetSubject(QStringLiteral("Code"));
	message.SetBody(QStringLiteral("123456"));

	return client.SendEmail(message);
}


} // namespace


void CSmtpClientTest::initTestCase()
{
	QVERIFY2(QSslSocket::supportsSsl(), "No TLS backend");
	QVERIFY(CreateCertificate(GetCertificate(), GetKey()));

	qInfo() << "TLS backend:" << QSslSocket::activeBackend();
}


void CSmtpClientTest::testEncryptionIds()
{
	QCOMPARE(imtmail::CSmtpClientComp::GetEncryptionFromId("ssl"), imtmail::CSmtpClientComp::E_SSL);
	QCOMPARE(imtmail::CSmtpClientComp::GetEncryptionFromId("startTls"), imtmail::CSmtpClientComp::E_START_TLS);
	QCOMPARE(imtmail::CSmtpClientComp::GetEncryptionFromId("none"), imtmail::CSmtpClientComp::E_NONE);

	// The options of ImtHttpServerVoce/SmtpServerParams
	QCOMPARE(imtmail::CSmtpClientComp::GetEncryptionFromId("Tls"), imtmail::CSmtpClientComp::E_SSL);
	QCOMPARE(imtmail::CSmtpClientComp::GetEncryptionFromId("StartTls"), imtmail::CSmtpClientComp::E_START_TLS);

	QCOMPARE(imtmail::CSmtpClientComp::GetEncryptionFromId("SSL"), imtmail::CSmtpClientComp::E_UNKNOWN);
	QCOMPARE(imtmail::CSmtpClientComp::GetEncryptionFromId(""), imtmail::CSmtpClientComp::E_UNKNOWN);
}


void CSmtpClientTest::testSsl()
{
	CTestSmtpServer server(CTestSmtpServer::M_TLS);
	QVERIFY(server.isListening());

	LogPtr logPtr;
	logPtr->InitComponent();

	// Without Encryption: implicit TLS, as before
	ClientPtr clientPtr = CreateClient(server, logPtr, QByteArray(), "server@test.local");
	QVERIFY(Send(clientPtr));
	QTRY_VERIFY_WITH_TIMEOUT(logPtr->IsDeliveryFinished(), 15000);

	QVERIFY2(logPtr->Contains(QStringLiteral("is sent")), qPrintable(logPtr->GetText()));
	QCOMPARE(server.messagesCount, 1);
	QVERIFY(server.AreEncrypted("EHLO"));
	QVERIFY(server.AreEncrypted("(login)"));
	QVERIFY(server.AreEncrypted("MAIL"));
	QCOMPARE(server.CountCommands("STARTTLS"), 0);
}


void CSmtpClientTest::testStartTls()
{
	CTestSmtpServer server(CTestSmtpServer::M_PLAIN);

	LogPtr logPtr;
	logPtr->InitComponent();

	ClientPtr clientPtr = CreateClient(server, logPtr, "startTls", "server@test.local");
	QVERIFY(Send(clientPtr));
	QTRY_VERIFY_WITH_TIMEOUT(logPtr->IsDeliveryFinished(), 15000);

	QVERIFY2(logPtr->Contains(QStringLiteral("is sent")), qPrintable(logPtr->GetText()));
	QCOMPARE(server.messagesCount, 1);

	// Greeted again over the encrypted connection, the login and the message only over it
	QCOMPARE(server.CountCommands("EHLO"), 2);
	QVERIFY(!server.commands.first().isEncrypted);
	QCOMPARE(server.CountCommands("STARTTLS"), 1);
	QVERIFY(server.AreEncrypted("AUTH"));
	QVERIFY(server.AreEncrypted("(login)"));
	QVERIFY(server.AreEncrypted("MAIL"));
	QVERIFY(server.AreEncrypted("DATA"));
}


void CSmtpClientTest::testStartTlsNotOffered()
{
	CTestSmtpServer server(CTestSmtpServer::M_PLAIN);
	server.isStartTlsOffered = false;

	LogPtr logPtr;
	logPtr->InitComponent();

	ClientPtr clientPtr = CreateClient(server, logPtr, "startTls", "server@test.local");
	QVERIFY(Send(clientPtr));
	QTRY_VERIFY_WITH_TIMEOUT(logPtr->IsDeliveryFinished(), 15000);

	// Never sent unencrypted
	QVERIFY2(logPtr->Contains(QStringLiteral("does not encrypt the connection (STARTTLS)")), qPrintable(logPtr->GetText()));
	QCOMPARE(server.messagesCount, 0);
	QCOMPARE(server.CountCommands("AUTH"), 0);
	QCOMPARE(server.CountCommands("(login)"), 0);
	QCOMPARE(server.CountCommands("MAIL"), 0);
}


void CSmtpClientTest::testStartTlsInjection()
{
	CTestSmtpServer server(CTestSmtpServer::M_PLAIN);
	server.isDataInjectedAfterStartTls = true;

	LogPtr logPtr;
	logPtr->InitComponent();

	ClientPtr clientPtr = CreateClient(server, logPtr, "startTls", "server@test.local");
	QVERIFY(Send(clientPtr));
	QTRY_VERIFY_WITH_TIMEOUT(logPtr->IsDeliveryFinished(), 15000);

	QVERIFY2(logPtr->Contains(QStringLiteral("sent data before the encryption")), qPrintable(logPtr->GetText()));
	QCOMPARE(server.messagesCount, 0);
	QCOMPARE(server.CountCommands("(login)"), 0);
}


void CSmtpClientTest::testNoneWithoutUser()
{
	CTestSmtpServer server(CTestSmtpServer::M_PLAIN);

	LogPtr logPtr;
	logPtr->InitComponent();

	ClientPtr clientPtr = CreateClient(server, logPtr, "none", QByteArray());
	QVERIFY(Send(clientPtr));
	QTRY_VERIFY_WITH_TIMEOUT(logPtr->IsDeliveryFinished(), 15000);

	QVERIFY2(logPtr->Contains(QStringLiteral("is sent")), qPrintable(logPtr->GetText()));
	QCOMPARE(server.messagesCount, 1);
	QCOMPARE(server.CountCommands("STARTTLS"), 0);
	QCOMPARE(server.CountCommands("AUTH"), 0);
	QVERIFY(!server.AreEncrypted("MAIL"));
}


void CSmtpClientTest::testNoneWithUserIsRefused()
{
	CTestSmtpServer server(CTestSmtpServer::M_PLAIN);

	LogPtr logPtr;
	logPtr->InitComponent();

	ClientPtr clientPtr = CreateClient(server, logPtr, "none", "server@test.local");
	QVERIFY(!Send(clientPtr));
	QVERIFY2(logPtr->Contains(QStringLiteral("not sent over an unencrypted connection")), qPrintable(logPtr->GetText()));

	QTest::qWait(200);
	QCOMPARE(server.connectionsCount, 0);
}


void CSmtpClientTest::testUnknownEncryptionIsRefused()
{
	CTestSmtpServer server(CTestSmtpServer::M_TLS);

	LogPtr logPtr;
	logPtr->InitComponent();

	ClientPtr clientPtr = CreateClient(server, logPtr, "tls13", "server@test.local");
	QVERIFY(!Send(clientPtr));
	QVERIFY2(logPtr->Contains(QStringLiteral("the encryption 'tls13' is unknown")), qPrintable(logPtr->GetText()));

	QTest::qWait(200);
	QCOMPARE(server.connectionsCount, 0);
}


void CSmtpClientTest::testEncryptionParam()
{
	CTestSmtpServer server(CTestSmtpServer::M_PLAIN);

	LogPtr logPtr;
	logPtr->InitComponent();

	SelectionPtr selectionPtr;
	selectionPtr->InitComponent();
	QVERIFY(selectionPtr->SetSelectedOptionIndex(2));

	// The selection is before the attribute
	ClientPtr clientPtr = CreateClient(server, logPtr, "ssl", "server@test.local", &selectionPtr);
	QVERIFY(Send(clientPtr));
	QTRY_VERIFY_WITH_TIMEOUT(logPtr->IsDeliveryFinished(), 15000);

	QVERIFY2(logPtr->Contains(QStringLiteral("is sent")), qPrintable(logPtr->GetText()));
	QCOMPARE(server.CountCommands("STARTTLS"), 1);

	// Without a selection the attribute
	QVERIFY(selectionPtr->SetSelectedOptionIndex(iprm::ISelectionParam::NO_SELECTION));
	ClientPtr noneClientPtr = CreateClient(server, logPtr, "none", "server@test.local", &selectionPtr);
	QVERIFY(!Send(noneClientPtr));
}


void CSmtpClientTest::testSmtpServerParamsOptions()
{
	LogPtr logPtr;
	logPtr->InitComponent();

	SelectionPtr selectionPtr;
	selectionPtr->InitComponent();
	selectionPtr->UseSmtpServerParamsOptions();

	// The default of the composite
	QVERIFY(selectionPtr->SetSelectedOptionIndex(0));
	CTestSmtpServer tlsServer(CTestSmtpServer::M_TLS);
	ClientPtr tlsClientPtr = CreateClient(tlsServer, logPtr, QByteArray(), "server@test.local", &selectionPtr);
	QVERIFY2(Send(tlsClientPtr), qPrintable(logPtr->GetText()));
	QTRY_COMPARE_WITH_TIMEOUT(tlsServer.messagesCount, 1, 15000);
	QCOMPARE(tlsServer.CountCommands("STARTTLS"), 0);

	QVERIFY(selectionPtr->SetSelectedOptionIndex(1));
	CTestSmtpServer plainServer(CTestSmtpServer::M_PLAIN);
	ClientPtr startTlsClientPtr = CreateClient(plainServer, logPtr, QByteArray(), "server@test.local", &selectionPtr);
	QVERIFY2(Send(startTlsClientPtr), qPrintable(logPtr->GetText()));
	QTRY_COMPARE_WITH_TIMEOUT(plainServer.messagesCount, 1, 15000);
	QCOMPARE(plainServer.CountCommands("STARTTLS"), 1);
	QVERIFY(plainServer.AreEncrypted("MAIL"));
}


I_ADD_TEST(CSmtpClientTest);


