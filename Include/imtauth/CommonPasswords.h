// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QString>


namespace imtauth
{


/**
	Whether a password is in the compiled-in list of frequently used and easily guessed passwords
	(NIST SP 800-63B, 3.1.1.2). The comparison ignores the case.
*/
bool IsCommonPassword(const QString& password);

/**
	Number of entries of the compiled-in list.
*/
int GetCommonPasswordCount();


} // namespace imtauth


