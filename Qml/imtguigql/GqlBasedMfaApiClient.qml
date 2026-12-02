// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import imtauthAuthorizationSdl 1.0
import imtauthgui 1.0
import imtguigql 1.0

/**
 * The setup of the second factor over GraphQL.
 */
MfaApiClient {
	id: root

	function beginEnrollment(login, password){
		root.__credentialsInput.m_login = login
		root.__credentialsInput.m_password = password
		root.__credentialsInput.m_code = ""
		root.__beginRequest.send(root.__credentialsInput)
		root.__credentialsInput.m_password = ""
	}

	function completeEnrollment(login, password, code){
		root.__credentialsInput.m_login = login
		root.__credentialsInput.m_password = password
		root.__credentialsInput.m_code = code
		root.__completeRequest.send(root.__credentialsInput)
		root.__credentialsInput.m_password = ""
	}

	property MfaCredentialsInput __credentialsInput: MfaCredentialsInput {}

	property GqlSdlRequestSender __beginRequest: GqlSdlRequestSender {
		gqlCommandId: ImtauthAuthorizationSdlCommandIds.s_beginMfaEnrollment
		requestType: 1
		sdlObjectComp: Component {
			MfaEnrollmentPayload {
				onFinished: {
					if (m_ok){
						root.enrollmentStarted(m_secret, m_otpAuthUri)
					}
					else{
						root.operationFailed(m_message)
					}
				}
			}
		}

		function onError(message, type){
			root.operationFailed(message)
		}
	}

	property GqlSdlRequestSender __completeRequest: GqlSdlRequestSender {
		gqlCommandId: ImtauthAuthorizationSdlCommandIds.s_completeMfaEnrollment
		requestType: 1
		sdlObjectComp: Component {
			MfaRecoveryCodesPayload {
				onFinished: {
					if (m_ok){
						root.enrollmentCompleted(m_recoveryCodes ? m_recoveryCodes : [])
					}
					else{
						root.operationFailed(m_message)
					}
				}
			}
		}

		function onError(message, type){
			root.operationFailed(message)
		}
	}
}
