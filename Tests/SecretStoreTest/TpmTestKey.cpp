// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "TpmTestKey.h"


#if defined(Q_OS_WIN)
// Windows includes
#include <windows.h>
#include <ncrypt.h>
#endif


bool DeleteTpmTestKey(const QString& keyName)
{
#if defined(Q_OS_WIN)
	NCRYPT_PROV_HANDLE provider = 0;
	if (NCryptOpenStorageProvider(&provider, MS_PLATFORM_CRYPTO_PROVIDER, 0) != ERROR_SUCCESS){
		return false;
	}

	bool retVal = false;
	NCRYPT_KEY_HANDLE key = 0;
	if (NCryptOpenKey(provider, &key, reinterpret_cast<LPCWSTR>(keyName.utf16()), 0, 0) == ERROR_SUCCESS){
		// Frees the key handle as well
		retVal = NCryptDeleteKey(key, 0) == ERROR_SUCCESS;
	}

	NCryptFreeObject(provider);

	return retVal;
#else
	Q_UNUSED(keyName);

	return true;
#endif
}


