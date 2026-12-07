// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QString>


/**
	Removes a key of the account from the TPM (Microsoft Platform Crypto Provider); kept apart from the test because
	of the macros of windows.h. Does nothing on other systems.
	\return False if the key could not be removed.
*/
bool DeleteTpmTestKey(const QString& keyName);


