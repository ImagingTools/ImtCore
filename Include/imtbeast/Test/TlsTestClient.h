// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QByteArray>


/**
	TLS client that shows a certificate and continues its last session, which QSslSocket does not do with Schannel. It waits in its calls.
*/
class TlsTestClient
{
public:
	/**
		\param	hasCertificate	Show the certificate of the tests, see BeastTestCertificate.
		\param	isTls13			\c true for TLS 1.3, \c false for TLS 1.2.
	*/
	TlsTestClient(bool hasCertificate, bool isTls13);
	~TlsTestClient();

	/**
		Send the data with a new connection and read until the server closes it. Empty if the server refuses the client.
		\param	bytesPerSecond	Speed of the reading, 0 - no limit.
	*/
	QByteArray Exchange(int port, const QByteArray& data, int bytesPerSecond = 0);

	/** The last connection continued the session of the one before. */
	bool IsSessionContinued() const;

private:
	struct Impl;

	std::unique_ptr<Impl> m_implPtr;
};


