// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of the SMTP client (CSmtpClientComp) against a server in the same process
*/
class CSmtpClientTest: public QObject
{
	Q_OBJECT

private slots:
	void cleanup();

	void testDelivery_data();
	void testDelivery();
	void testStartTls_RefusedByServer();
	void testStartTls_DataBeforeEncryptionRefused();
	void testUntrustedCertificateRefused_data();
	void testUntrustedCertificateRefused();
	void testSender_data();
	void testSender();
	void testSenderHeader_data();
	void testSenderHeader();
};
