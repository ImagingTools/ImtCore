import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtguigql 1.0
import imtauthAuthorizationSdl 1.0

QtObject {
    id: container;

    property string permissionPath: ""
	property string accessToken: "";
	property string refreshToken: "";
    property string login: "";
    property string userId: "";
    property string systemId: "";
    property string productId: "";
    // The user accepted the system use notification shown before the sign-in
    property bool systemUseNotificationAccepted: false;
    property var permissions: [];
    // The user is the superuser of the server, told by the server at the sign-in
    property bool isSuperuser: false;
    property bool isTokenGlobal: true

    // The last sign-in failed without an answer of the server: nothing is known about the password
    property bool isServerUnreachable: false;

    // Days until the password expires, reported by the last login (0 = no warning)
    property int passwordExpiresInDays: 0;

    signal accepted();
    signal failed(string message);
    signal passwordExpired();
    // The password was right; the code of the second factor is still needed
    signal mfaRequired();
    // The password was right; a second factor must be set up first
    signal mfaSetupRequired();
    // The organization of the user signs in with this external provider only, the password was refused
    signal externalProviderRequired(string providerId, string providerName);

    property string modelState: container.authorizationGqlModel.state;

    // Nobody is signed in yet: the language goes with the request, so a failed sign-in is answered in it
    function getHeaders(){
        let headers = {}
        if (context && context.language && context.language !== ""){
            headers["languageid"] = context.language
        }

        return headers
    }

    function authorization(loginF, passwordF, mfaCodeF){
        request.addInputParam(AuthorizationInputTypeMetaInfo.s_login, loginF);
        request.addInputParam(AuthorizationInputTypeMetaInfo.s_password, passwordF);
        request.addInputParam(AuthorizationInputTypeMetaInfo.s_productId, container.productId);
        request.addInputParam(AuthorizationInputTypeMetaInfo.s_mfaCode, mfaCodeF ? mfaCodeF : "");
        request.addInputParam(AuthorizationInputTypeMetaInfo.s_systemUseNotificationAccepted, container.systemUseNotificationAccepted);

        request.send();
    }

    function setLoginData(refreshToken, accessToken, userId, login, systemId, permissions, isSuperuser){
		container.refreshToken = refreshToken
		container.accessToken = accessToken
		container.userId = userId
		container.login = login
		container.systemId = systemId
		container.permissions = permissions
		container.isSuperuser = isSuperuser === true

        accepted()
	}

    property GqlSdlRequestSender request : GqlSdlRequestSender {
        permissionPath: container.permissionPath
        gqlCommandId: ImtauthAuthorizationSdlCommandIds.s_authorization;
        sdlObjectComp:
            Component {
            AuthorizationPayload {
                onFinished: {
                    // The payload carries no token: the user signs in with the provider of the organization
                    if (hasExternalProviderRequired()){
                        container.externalProviderRequired(m_externalProviderRequired.m_id, m_externalProviderRequired.m_name);

                        return;
                    }

                    // The password was right, but the payload carries no token until the second factor is given
                    if (m_mfaSetupRequired === true){
                        container.mfaSetupRequired();

                        return;
                    }

                    if (m_mfaRequired === true){
                        container.mfaRequired();

                        return;
                    }

                    // Credentials were accepted but the account is deactivated: the payload
                    // carries no token, so this must not go through setLoginData().
                    if (m_accountDisabled === true){
                        container.isServerUnreachable = false;
                        container.failed(qsTr("This account has been deactivated. Please contact your administrator."));

                        return;
                    }

                    // The password must be changed first: the payload carries no token either.
                    if (m_passwordExpired === true){
                        container.passwordExpired();

                        return;
                    }

                    container.passwordExpiresInDays = m_passwordExpiresInDays;
                    container.setLoginData(m_refreshToken, m_token, m_userId, m_username, m_systemId, m_permissions.split(';'), m_isSuperuser)
                }
            }
        }

        function getHeaders(){
            return container.getHeaders();
        }

        // Suppress the generic ModalDialog error for credential failures.
        // Emit failed so the login page shows a non-modal message near the button.
        function onError(message, type){
            container.isServerUnreachable = container.request.state === "Error";
            container.failed(container.isServerUnreachable ? qsTr("The server cannot be reached. Check the connection and try again.") : message || "");
        }
    }

    property GqlModel authorizationGqlModel: GqlModel {}
}
