// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>


/**
	Self-signed certificate of 127.0.0.1 with its key, made for these tests only. It protects nothing.
*/
namespace BeastTestCertificate
{


inline const QByteArray s_certificatePem(
			"-----BEGIN CERTIFICATE-----\n"
			"MIIBmDCCAT6gAwIBAgIUaDrblVPhsv+6dp+gUoc3Vv/I7PkwCgYIKoZIzj0EAwIw\n"
			"GDEWMBQGA1UEAwwNaW10YmVhc3QgdGVzdDAgFw0yNjEyMjkxMjM5NDBaGA8yMTI2\n"
			"MTIwNTEyMzk0MFowGDEWMBQGA1UEAwwNaW10YmVhc3QgdGVzdDBZMBMGByqGSM49\n"
			"AgEGCCqGSM49AwEHA0IABFS8sSLsZ5UwZ78Z17rXKhwWa1zmOPUVI4vCpVhudSYK\n"
			"J4wcAvNq+whdET2H7oDdcpAMnb+lHdHLd7b+jP32VcejZDBiMB0GA1UdDgQWBBQK\n"
			"ICB6/63xIXJ62RGk5JY3ez6rQDAfBgNVHSMEGDAWgBQKICB6/63xIXJ62RGk5JY3\n"
			"ez6rQDAPBgNVHRMBAf8EBTADAQH/MA8GA1UdEQQIMAaHBH8AAAEwCgYIKoZIzj0E\n"
			"AwIDSAAwRQIgZVEPKLMqgLZQMUNw8wTPr9n8RYPIUTxCNKNMP4WJiBgCIQDpsO1p\n"
			"2pxtd0j6rZaEWqE9ynafVkLY1igClKM92x1OmA==\n"
			"-----END CERTIFICATE-----\n");


inline const QByteArray s_privateKeyPem(
			"-----BEGIN PRIVATE KEY-----\n"
			"MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQghx9OHdHa8PtC2hDu\n"
			"9y8lRuKXNtrJlX9/mH/HvROLizihRANCAARUvLEi7GeVMGe/Gde61yocFmtc5jj1\n"
			"FSOLwqVYbnUmCieMHALzavsIXRE9h+6A3XKQDJ2/pR3Ry3e2/oz99lXH\n"
			"-----END PRIVATE KEY-----\n");


} // namespace BeastTestCertificate


