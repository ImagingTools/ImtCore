// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>


namespace imtbeast
{


/**
	Encryption of the connections. The certificates and the key are in the PEM format.
*/
struct TlsSettings
{
	QByteArray certificateChain;
	QByteArray privateKey;

	/**
		The certificates the clients are checked with. Empty: the clients are not asked for a certificate.
	*/
	QByteArray clientAuthorities;

	bool isTls13Required = false;
};


} // namespace imtbeast


