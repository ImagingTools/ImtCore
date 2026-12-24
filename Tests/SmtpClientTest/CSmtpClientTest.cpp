// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CSmtpClientTest.h"


// STL includes
#include <memory>

// OpenSSL includes
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

// Qt includes
#include <QtNetwork/QSslCertificate>
#include <QtNetwork/QSslConfiguration>
#include <QtNetwork/QSslKey>
#include <QtNetwork/QSslSocket>
#include <QtNetwork/QTcpServer>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <iprm/CSelectionConstraintsComp.h>
#include <iprm/CTextParamComp.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CThreadSafeSelectionParamComp.h>
#include <imtmail/CSmtpClientComp.h>
#include <imtmail/CSmtpMessage.h>


namespace
{


constexpr const char* s_host		= "127.0.0.1";
constexpr const char* s_user		= "user@example.com";
constexpr const char* s_password	= "test-password";
constexpr const char* s_recipient	= "recipient@example.com";


struct Identity
{
	QSslCertificate certificate;
	QSslKey key;
};


Identity CreateIdentity()
{
	std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(EVP_RSA_gen(2048), &EVP_PKEY_free);
	std::unique_ptr<X509, decltype(&X509_free)> certificate(X509_new(), &X509_free);
	std::unique_ptr<BIO, decltype(&BIO_free)> certificateBio(BIO_new(BIO_s_mem()), &BIO_free);
	std::unique_ptr<BIO, decltype(&BIO_free)> keyBio(BIO_new(BIO_s_mem()), &BIO_free);
	if (!key || !certificate || !certificateBio || !keyBio){
		return Identity();
	}

	X509_set_version(certificate.get(), 2);
	ASN1_INTEGER_set(X509_get_serialNumber(certificate.get()), 1);
	X509_gmtime_adj(X509_getm_notBefore(certificate.get()), -60);
	X509_gmtime_adj(X509_getm_notAfter(certificate.get()), 3600);
	X509_set_pubkey(certificate.get(), key.get());

	X509_NAME* namePtr = X509_NAME_new();
	X509_NAME_add_entry_by_txt(namePtr, "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char*>(s_host), -1, -1, 0);
	X509_set_subject_name(certificate.get(), namePtr);
	X509_set_issuer_name(certificate.get(), namePtr);
	X509_NAME_free(namePtr);

	// Schannel requires the self-signed certificate passed to setCaCertificates() to be a CA.
	std::unique_ptr<X509_EXTENSION, decltype(&X509_EXTENSION_free)> constraints(
				X509V3_EXT_nconf_nid(nullptr, nullptr, NID_basic_constraints, "critical,CA:TRUE"), &X509_EXTENSION_free);
	if (!constraints || !X509_add_ext(certificate.get(), constraints.get(), -1)){
		return Identity();
	}

	if (X509_sign(certificate.get(), key.get(), EVP_sha256()) <= 0 ||
				PEM_write_bio_X509(certificateBio.get(), certificate.get()) <= 0 ||
				PEM_write_bio_PrivateKey(keyBio.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr) <= 0){
		return Identity();
	}

	char* dataPtr = nullptr;
	long length = BIO_get_mem_data(certificateBio.get(), &dataPtr);

	Identity retVal;
	retVal.certificate = QSslCertificate(QByteArray(dataPtr, int(length)), QSsl::Pem);
	length = BIO_get_mem_data(keyBio.get(), &dataPtr);
	retVal.key = QSslKey(QByteArray(dataPtr, int(length)), QSsl::Rsa, QSsl::Pem);

	return retVal;
}


class CTestServer: public QTcpServer
{
public:
	enum Mode
	{
		M_IMPLICIT_TLS,
		M_START_TLS,
		M_START_TLS_REFUSED,
		M_START_TLS_WITH_INJECTED_REPLY
	};

	CTestServer(Mode mode, const Identity& identity)
		:m_mode(mode),
		m_identity(identity)
	{
		listen(QHostAddress(QString::fromLatin1(s_host)));
	}

	bool IsStartTlsServer() const
	{
		return m_mode != M_IMPLICIT_TLS;
	}

	QByteArrayList plainLines;
	QByteArrayList encryptedLines;
	int closedConnections = 0;

protected:
	// reimplemented (QTcpServer)
	virtual void incomingConnection(qintptr socketDescriptor) override
	{
		QSslSocket* socketPtr = new QSslSocket(this);
		socketPtr->setSocketDescriptor(socketDescriptor);
		socketPtr->setLocalCertificate(m_identity.certificate);
		socketPtr->setPrivateKey(m_identity.key);

		connect(socketPtr, &QSslSocket::readyRead, this, [this, socketPtr](){
			while (socketPtr->canReadLine()){
				ProcessLine(*socketPtr, socketPtr->readLine().trimmed());
			}
		});
		connect(socketPtr, &QSslSocket::disconnected, this, [this](){
			++closedConnections;
		});

		if (m_mode == M_IMPLICIT_TLS){
			connect(socketPtr, &QSslSocket::encrypted, this, [socketPtr](){
				socketPtr->write("220 test\r\n");
			});
			socketPtr->startServerEncryption();
		}
		else{
			socketPtr->write("220 test\r\n");
		}
	}

private:
	void ProcessLine(QSslSocket& socket, const QByteArray& line)
	{
		(socket.isEncrypted() ? encryptedLines : plainLines).append(line);

		if (m_isDataExpected){
			if (line == "."){
				m_isDataExpected = false;
				socket.write("250 accepted\r\n");
			}
		}
		else if (line == "STARTTLS"){
			if (m_mode == M_START_TLS_REFUSED){
				socket.write("502 not implemented\r\n");
			}
			else{
				socket.write(m_mode == M_START_TLS_WITH_INJECTED_REPLY ? "220 ready\r\n250 injected\r\n" : "220 ready\r\n");
				socket.flush();
				socket.startServerEncryption();
			}
		}
		else if (line.startsWith("EHLO")){
			socket.write("250-test\r\n250 AUTH LOGIN\r\n");
		}
		else if (line == "AUTH LOGIN" || line == QByteArray(s_user).toBase64()){
			socket.write("334 next\r\n");
		}
		else if (line == QByteArray(s_password).toBase64()){
			socket.write("235 signed in\r\n");
		}
		else if (line == "DATA"){
			m_isDataExpected = true;
			socket.write("354 go on\r\n");
		}
		else{
			socket.write("250 ok\r\n");
		}
	}

	const Mode m_mode;
	const Identity m_identity;
	bool m_isDataExpected = false;
};


bool SendAndWait(
			const CTestServer& server,
			const QString& from = QString(),
			const QString& sender = QString(),
			const QString& user = QString::fromLatin1(s_user))
{
	icomp::TSimSharedComponentPtr<iprm::CSelectionConstraintsComp> encryptionOptionsPtr;
	encryptionOptionsPtr->InsertMultiAttr("OptionIds", QByteArray("Tls"));
	encryptionOptionsPtr->InsertMultiAttr("OptionIds", QByteArray("StartTls"));
	encryptionOptionsPtr->InsertMultiAttr("OptionNames", QStringLiteral("TLS"));
	encryptionOptionsPtr->InsertMultiAttr("OptionNames", QStringLiteral("STARTTLS"));
	encryptionOptionsPtr->InitComponent();

	icomp::TSimSharedComponentPtr<imtbase::CThreadSafeSelectionParamComp> encryptionPtr;
	encryptionPtr->SetRef("Constraints", encryptionOptionsPtr);
	encryptionPtr->SetIntAttr("DefaultIndex", server.IsStartTlsServer() ? 1 : 0);
	encryptionPtr->InitComponent();

	icomp::TSimSharedComponentPtr<iprm::CTextParamComp> senderPtr;
	senderPtr->SetStringAttr("DefaultText", sender);
	senderPtr->InitComponent();

	icomp::TSimComponentWrap<imtmail::CSmtpClientComp> client;
	client.SetStringAttr("Host", QString::fromLatin1(s_host));
	client.SetIntAttr("Port", server.serverPort());
	client.SetIdAttr("User", user.toUtf8());
	client.SetIdAttr("Password", s_password);
	client.SetIntAttr("MaxAttempts", 1);
	client.SetRef("EncryptionParam", encryptionPtr);
	client.SetRef("SenderParam", senderPtr);
	client.InitComponent();

	imtmail::CSmtpMessage message;
	message.SetFrom(from);
	message.SetTo(QString::fromLatin1(s_recipient));
	message.SetSubject(QStringLiteral("Subject"));
	message.SetBody(QStringLiteral("Body"));

	const imtmail::ISmtpClient& smtpClient = client;
	if (!smtpClient.SendEmail(message)){
		return false;
	}

	return QTest::qWaitFor([&server](){ return server.closedConnections == 1; }, 10000);
}


void TrustCertificate(const QSslCertificate& certificate)
{
	QSslConfiguration configuration = QSslConfiguration::defaultConfiguration();
	configuration.setCaCertificates({certificate});
	QSslConfiguration::setDefaultConfiguration(configuration);
}


} // namespace


// private slots

void CSmtpClientTest::cleanup()
{
	QSslConfiguration configuration = QSslConfiguration::defaultConfiguration();
	configuration.setCaCertificates({});
	QSslConfiguration::setDefaultConfiguration(configuration);
}


void CSmtpClientTest::testDelivery_data()
{
	QTest::addColumn<int>("mode");
	QTest::addColumn<QByteArrayList>("plainLines");

	QTest::newRow("implicit TLS") << int(CTestServer::M_IMPLICIT_TLS) << QByteArrayList();
	QTest::newRow("STARTTLS") << int(CTestServer::M_START_TLS) << QByteArrayList({"EHLO localhost", "STARTTLS"});
}


void CSmtpClientTest::testDelivery()
{
	QFETCH(int, mode);
	QFETCH(QByteArrayList, plainLines);

	const Identity identity = CreateIdentity();
	TrustCertificate(identity.certificate);
	CTestServer server(CTestServer::Mode(mode), identity);

	QVERIFY(SendAndWait(server));

	QCOMPARE(server.plainLines, plainLines);
	QCOMPARE(server.encryptedLines.value(0), QByteArray("EHLO localhost"));
	QVERIFY(server.encryptedLines.contains(QByteArray("Body").toBase64()));
}


void CSmtpClientTest::testStartTls_RefusedByServer()
{
	CTestServer server(CTestServer::M_START_TLS_REFUSED, Identity());

	QVERIFY(SendAndWait(server));

	QCOMPARE(server.plainLines, QByteArrayList({"EHLO localhost", "STARTTLS"}));
}


void CSmtpClientTest::testStartTls_DataBeforeEncryptionRefused()
{
	const Identity identity = CreateIdentity();
	TrustCertificate(identity.certificate);
	CTestServer server(CTestServer::M_START_TLS_WITH_INJECTED_REPLY, identity);

	QVERIFY(SendAndWait(server));

	QCOMPARE(server.encryptedLines, QByteArrayList());
}


void CSmtpClientTest::testUntrustedCertificateRefused_data()
{
	QTest::addColumn<int>("mode");

	QTest::newRow("implicit TLS") << int(CTestServer::M_IMPLICIT_TLS);
	QTest::newRow("STARTTLS") << int(CTestServer::M_START_TLS);
}


void CSmtpClientTest::testUntrustedCertificateRefused()
{
	QFETCH(int, mode);

	CTestServer server(CTestServer::Mode(mode), CreateIdentity());

	QVERIFY(SendAndWait(server));

	QCOMPARE(server.encryptedLines, QByteArrayList());
}


void CSmtpClientTest::testSender_data()
{
	QTest::addColumn<QString>("from");
	QTest::addColumn<QString>("sender");
	QTest::addColumn<QString>("user");
	QTest::addColumn<QByteArray>("command");

	QTest::newRow("message") << "from@example.com" << "sender@example.com" << s_user << QByteArray("MAIL FROM:<from@example.com>");
	QTest::newRow("setting") << "" << "Rosa <sender@example.com>" << s_user << QByteArray("MAIL FROM:<sender@example.com>");
	QTest::newRow("setting without sign-in") << "" << "sender@example.com" << "" << QByteArray("MAIL FROM:<sender@example.com>");
	QTest::newRow("username") << "" << "" << s_user << QByteArray("MAIL FROM:<user@example.com>");
}


void CSmtpClientTest::testSender()
{
	QFETCH(QString, from);
	QFETCH(QString, sender);
	QFETCH(QString, user);
	QFETCH(QByteArray, command);

	const Identity identity = CreateIdentity();
	TrustCertificate(identity.certificate);
	CTestServer server(CTestServer::M_IMPLICIT_TLS, identity);

	QVERIFY(SendAndWait(server, from, sender, user));

	QVERIFY(server.encryptedLines.contains(command));
	QCOMPARE(server.encryptedLines.contains("AUTH LOGIN"), !user.isEmpty());
}


void CSmtpClientTest::testSenderHeader_data()
{
	QTest::addColumn<QString>("name");
	QTest::addColumn<QByteArrayList>("lines");

	const QByteArray address = "<sender@example.com>";
	const QString umlauts = QString(21, QChar(0xFC));

	QTest::newRow("ASCII name") << "Rosa" << QByteArrayList({"From: Rosa " + address});
	QTest::newRow("quoted ASCII name") << R"("Example, Rosa")" << QByteArrayList({R"(From: "Example, Rosa" )" + address});
	QTest::newRow("umlaut") << QStringLiteral("M\u00FCller") << QByteArrayList({"From: =?UTF-8?B?TcO8bGxlcg==?=", address});
	QTest::newRow("quoted umlaut")
				<< QStringLiteral("\"M\u00FCller, \\\"Rosa\\\"\"")
				<< QByteArrayList({"From: =?UTF-8?B?" + QStringLiteral("M\u00FCller, \"Rosa\"").toUtf8().toBase64() + "?=", address});
	QTest::newRow("long name")
				<< QString("a" + umlauts)
				<< QByteArrayList({
							"From: =?UTF-8?B?" + QString("a" + umlauts.left(20)).toUtf8().toBase64() + "?=",
							"=?UTF-8?B?" + umlauts.left(1).toUtf8().toBase64() + "?=",
							address});
}


void CSmtpClientTest::testSenderHeader()
{
	QFETCH(QString, name);
	QFETCH(QByteArrayList, lines);

	const Identity identity = CreateIdentity();
	TrustCertificate(identity.certificate);
	CTestServer server(CTestServer::M_IMPLICIT_TLS, identity);

	QVERIFY(SendAndWait(server, QString(), name + " <sender@example.com>"));

	QVERIFY(server.encryptedLines.contains("MAIL FROM:<sender@example.com>"));

	const qsizetype headerIndex = server.encryptedLines.indexOf("DATA") + 1;
	QCOMPARE(server.encryptedLines.mid(headerIndex, lines.size()), lines);
	QVERIFY(server.encryptedLines.value(headerIndex + lines.size()).startsWith("To: "));
}


I_ADD_TEST(CSmtpClientTest);
