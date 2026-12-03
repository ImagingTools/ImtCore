// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12

/**
 * MfaApiClient
 *
 * Abstract contract for the setup of the second factor with login and password, also before the user can sign in.
 * This file MUST NOT import imtguigql or any SDL module.
 */
QtObject {
	// Key of the authenticator app in Base32 and the otpauth link of the started setup
	signal enrollmentStarted(string secret, string otpAuthUri)
	// The second factor is active; the recovery codes are shown once
	signal enrollmentCompleted(var recoveryCodes)
	signal operationFailed(string message)

	function beginEnrollment(login, password) {}
	function completeEnrollment(login, password, code) {}
}
