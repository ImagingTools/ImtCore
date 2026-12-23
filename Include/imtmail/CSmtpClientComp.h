// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QAtomicInt>
#include <QtCore/QThreadPool>
#include <QtNetwork/QSslSocket>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iprm/ISelectionParam.h>
#include <iprm/ITextParam.h>

// ACF-Solutions includes
#include <imeas/INumericValue.h>

// ImtCore includes
#include <imtmail/ISmtpClient.h>


namespace imtmail
{


/**
	SMTP client. The connection is encrypted as the encryption (EncryptionParam, else Encryption) gives it:
	- "ssl": implicit TLS from the start of the connection (usually port 465);
	- "startTls": the conversation starts unencrypted and is encrypted by STARTTLS before the login (usually port 587).
	  A server without STARTTLS is refused, the message is never sent unencrypted then;
	- "none": no encryption, only for a relay without a login (e.g. port 25 of the local network). The user and the
	  password are never sent over it: with a user the message is refused.
	The IDs "Tls" and "StartTls" of the options of ImtHttpServerVoce/SmtpServerParams mean "ssl" and "startTls".
	With any other ID the message is refused.
	SendEmail() puts the message into a queue and returns at once. The messages are sent one after another on a
	thread of the component. A message that could not be sent is tried again, up to the number of attempts of the
	component. The result is logged.
*/
class CSmtpClientComp: public ilog::CLoggerComponentBase, virtual public ISmtpClient
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSmtpClientComp);
		I_REGISTER_INTERFACE(ISmtpClient);
		I_ASSIGN(m_hostNameAttrPtr, "Host", "The property holds connection's host name.", false, "smtp.gmail.com");
		I_ASSIGN(m_hostParamCompPtr, "HostParam", "The property holds connection's host name parameter", false, "");
		I_ASSIGN(m_portAttrPtr, "Port", "The property holds connection's port number", false, 465);
		I_ASSIGN(m_portParamCompPtr, "PortParam", "The property holds connection's port number parameter", false, "");
		I_ASSIGN(m_timeoutAttrPtr, "Timeout", "Timeout of one step of the conversation with the server (in msecs)", true, 5000);
		I_ASSIGN(m_userAttrPtr, "User", "User", false, "");
		I_ASSIGN(m_userParamCompPtr, "UserParam", "User parameter", false, "");
		I_ASSIGN(m_passwordAttrPtr, "Password", "Password", false, "");
		I_ASSIGN(m_passwordParamCompPtr, "PasswordParam", "Password parameter", false, "");
		I_ASSIGN(m_senderParamCompPtr, "SenderParam", "Sender of a message that has none; if empty, the user is the sender", false, "");
		I_ASSIGN(m_maxAttemptsAttrPtr, "MaxAttempts", "Number of attempts to send a message", true, 3);
		I_ASSIGN(m_verifyServerCertificateAttrPtr, "VerifyServerCertificate", "Check the certificate and the host name of the server; off only for a test server with a self-signed certificate", false, true);
		I_ASSIGN(m_encryptionAttrPtr, "Encryption", "Encryption of the connection: ssl (implicit TLS), startTls or none", false, "ssl");
		I_ASSIGN(m_encryptionParamCompPtr, "EncryptionParam", "Selection of the encryption, the IDs of its options as of Encryption; without a selection Encryption is used", false, "");
	I_END_COMPONENT;

	enum Encryption
	{
		/// Unknown ID of the encryption: nothing is sent
		E_UNKNOWN,
		E_NONE,
		E_SSL,
		E_START_TLS
	};

	CSmtpClientComp();

	/**
		Encryption of the ID: "none", "ssl" (also "Tls") or "startTls" (also "StartTls").
	*/
	static Encryption GetEncryptionFromId(const QByteArray& encryptionId);

protected:
	QString GetUser() const;
	QString GetSender(const ISmtpMessage& message) const;
	/**
		ID of the encryption: of the selected option of EncryptionParam, else Encryption.
	*/
	QByteArray GetEncryptionId() const;
	QByteArray BuildMimeMessage(const ISmtpMessage& message, const QString& sender) const;
	QByteArray ToBase64Lines(const QByteArray& data) const;
	/**
		Encode the name of a mailbox such as 'Name <address>' for a header (RFC 2047) if it is not ASCII
	*/
	QByteArray EncodeMailbox(const QString& mailbox) const;
	QString ExtractAddress(const QString& address) const;
	void DeliverMessage(Encryption encryption, const QString& from, const QString& to, const QByteArray& data) const;
	bool RunSession(
				Encryption encryption,
				const QString& from,
				const QString& to,
				const QByteArray& data,
				QString& error) const;
	/**
		Connect to the server and read its greeting. With STARTTLS the connection is encrypted and the server greeted
		again; the reply to the greeting of the encrypted connection is read.
	*/
	bool OpenSession(Encryption encryption, QSslSocket& socket, QString& error) const;
	bool Exchange(
				QSslSocket& socket,
				const QByteArray& command,
				char expectedReplyClass,
				QString& error) const;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentDestroyed() override;

	// reimplemented (imtmail::ISmtpClient)
	virtual QString GetHost() const override;
	virtual int GetPort() const override;
	virtual bool SendEmail(const ISmtpMessage& message) const override;

private:
	I_ATTR(QByteArray, m_userAttrPtr);
	I_REF(iprm::ITextParam, m_userParamCompPtr);
	I_ATTR(QByteArray, m_passwordAttrPtr);
	I_REF(iprm::ITextParam, m_passwordParamCompPtr);
	I_ATTR(QString, m_hostNameAttrPtr);
	I_REF(iprm::ITextParam, m_hostParamCompPtr);
	I_ATTR(int, m_portAttrPtr);
	I_REF(imeas::INumericValue, m_portParamCompPtr);
	I_ATTR(int, m_timeoutAttrPtr);
	I_REF(iprm::ITextParam, m_senderParamCompPtr);
	I_ATTR(int, m_maxAttemptsAttrPtr);
	I_ATTR(bool, m_verifyServerCertificateAttrPtr);
	I_ATTR(QByteArray, m_encryptionAttrPtr);
	I_REF(iprm::ISelectionParam, m_encryptionParamCompPtr);

private:
	QAtomicInt m_isStopped;
	mutable QThreadPool m_threadPool;
};


} // namespace imtmail

