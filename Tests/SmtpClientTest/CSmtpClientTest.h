// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of the encryption of imtmail::CSmtpClientComp against an SMTP server of the test: implicit TLS, STARTTLS and
	no encryption. The certificate of the server is made at every start, no key is kept in the repository.
*/
class CSmtpClientTest: public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();

	void testEncryptionIds();
	void testSsl();
	void testStartTls();
	void testStartTlsNotOffered();
	void testStartTlsInjection();
	void testNoneWithoutUser();
	void testNoneWithUserIsRefused();
	void testUnknownEncryptionIsRefused();
	void testEncryptionParam();
	void testSmtpServerParamsOptions();
};


