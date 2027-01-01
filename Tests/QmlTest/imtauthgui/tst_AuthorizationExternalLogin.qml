import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtqmltest 1.0

TestCase {
	id: testCase

	name: "AuthorizationExternalLogin"

	SignalSpy {
		id: mfaRequiredSpy

		target: AuthorizationController
		signalName: "externalLoginMfaRequired"
	}

	SignalSpy {
		id: failedSpy

		target: AuthorizationController
		signalName: "externalLoginFailed"
	}

	SignalSpy {
		id: providerRequiredSpy

		target: AuthorizationController
		signalName: "externalProviderRequired"
	}

	function init(){
		GqlTestTransport.reset()
		mfaRequiredSpy.clear()
		failedSpy.clear()
		providerRequiredSpy.clear()
	}

	function cleanup(){
		AuthorizationController.cancelExternalLogin()
		AuthorizationController.logoutForce()
		GqlTestTransport.reset()
	}

	function requestsOf(commandId){
		return GqlTestTransport.requests().filter(function(request){ return request.commandId === commandId })
	}

	function signIn(token){
		AuthorizationController.userTokenProvider.login = "user"
		AuthorizationController.userTokenProvider.userId = "user-id"
		AuthorizationController.userTokenProvider.accessToken = token
		AuthorizationController.setAccessToken(token)
	}

	function startExternalLogin(){
		GqlTestTransport.queueResponse("BeginExternalLogin", JSON.stringify({"data": {"BeginExternalLogin": {"loginId": "login-1", "authorizationUrl": "https://idp.example.com/authorize?state=s1"}}}))

		AuthorizationController.loginWithExternalProvider("corp")

		tryVerify(function(){ return GqlTestTransport.openedUrls().length === 1 }, 3000, "The sign-in page of the provider opens")
		compare(GqlTestTransport.openedUrls()[0], "https://idp.example.com/authorize?state=s1")
	}

	function authorization(token){
		return {"userId": "user-id", "username": "erin@corp.example", "token": token, "refreshToken": "refresh-1", "systemId": "", "permissions": "", "isSuperuser": false}
	}

	// The provider confirmed the account; the server asks for the second factor before the session starts
	function test_secondFactorAfterTheProvider(){
		GqlTestTransport.queueResponse("CompleteExternalLogin", JSON.stringify({"data": {"CompleteExternalLogin": {"status": "MfaRequired", "message": "Enter the code"}}}))
		startExternalLogin()

		tryCompare(mfaRequiredSpy, "count", 1, 5000)
		compare(mfaRequiredSpy.signalArguments[0][0], "Enter the code")

		// A poll without the code would count as a failed attempt: the polling stops
		wait(2500)
		compare(requestsOf("CompleteExternalLogin").length, 1, "No poll while the code is asked for")
		verify(AuthorizationController.externalLoginInProgress)

		GqlTestTransport.queueResponse("CompleteExternalLogin", JSON.stringify({"data": {"CompleteExternalLogin": {"status": "SignedIn", "authorization": testCase.authorization("token-after-second-factor")}}}))
		AuthorizationController.completeExternalLoginWithCode("123456")

		tryCompare(AuthorizationController.userTokenProvider, "accessToken", "token-after-second-factor", 3000)
		let completion = requestsOf("CompleteExternalLogin")[1]
		verify(completion.body.indexOf("login-1") >= 0, completion.body)
		verify(completion.body.indexOf("mfaCode") >= 0 && completion.body.indexOf("123456") >= 0, "The code goes with the login: " + completion.body)
		verify(!AuthorizationController.externalLoginInProgress)
	}

	function test_wrongSecondFactorIsAskedAgain(){
		GqlTestTransport.queueResponse("CompleteExternalLogin", JSON.stringify({"data": {"CompleteExternalLogin": {"status": "MfaRequired", "message": ""}}}))
		startExternalLogin()
		tryCompare(mfaRequiredSpy, "count", 1, 5000)

		GqlTestTransport.queueResponse("CompleteExternalLogin", JSON.stringify({"data": {"CompleteExternalLogin": {"status": "MfaRequired", "message": "The code is not correct"}}}))
		AuthorizationController.completeExternalLoginWithCode("000000")

		tryCompare(mfaRequiredSpy, "count", 2, 3000)
		compare(mfaRequiredSpy.signalArguments[1][0], "The code is not correct")
		compare(AuthorizationController.userTokenProvider.accessToken, "")
	}

	// An account that must still set up a second factor cannot sign in this way
	function test_secondFactorSetupFailsTheLogin(){
		GqlTestTransport.queueResponse("CompleteExternalLogin", JSON.stringify({"data": {"CompleteExternalLogin": {"status": "MfaSetupRequired", "message": ""}}}))
		startExternalLogin()

		tryCompare(failedSpy, "count", 1, 5000)
		verify(!AuthorizationController.externalLoginInProgress)
		compare(mfaRequiredSpy.count, 0)
	}

	function test_codeWithoutAWaitingLoginSendsNothing(){
		AuthorizationController.completeExternalLoginWithCode("123456")

		wait(300)
		compare(GqlTestTransport.requestCount, 0)
	}

	// Home realm discovery: the organization of the e-mail signs in with its provider only
	function test_requiredProviderIsReported(){
		GqlTestTransport.queueResponse("Authorization", JSON.stringify({"data": {"Authorization": {"externalProviderRequired": {"id": "corp", "name": "Corp SSO", "providerType": "OpenIdConnect"}}}}))

		AuthorizationController.userTokenProvider.authorization("erin@corp.example", "password", "")

		tryCompare(providerRequiredSpy, "count", 1, 3000)
		compare(providerRequiredSpy.signalArguments[0][0], "corp")
		compare(providerRequiredSpy.signalArguments[0][1], "Corp SSO")
		compare(AuthorizationController.userTokenProvider.accessToken, "", "No session")
	}

	// Single logout: the provider ends its session too
	function test_logoutOpensTheSignOutOfTheProvider(){
		signIn("access-token-of-the-session")
		GqlTestTransport.queueResponse("Logout", JSON.stringify({"data": {"Logout": {"ok": true, "logoutUrl": "https://idp.example.com/logout?id_token_hint=h1"}}}))

		AuthorizationController.logout()

		tryVerify(function(){ return GqlTestTransport.openedUrls().length === 1 }, 3000, "The sign-out page of the provider opens")
		compare(GqlTestTransport.openedUrls()[0], "https://idp.example.com/logout?id_token_hint=h1")
	}

	function test_logoutWithoutProviderOpensNothing(){
		signIn("access-token-of-the-session")
		GqlTestTransport.queueResponse("Logout", JSON.stringify({"data": {"Logout": {"ok": true, "logoutUrl": ""}}}))

		AuthorizationController.logout()

		tryCompare(GqlTestTransport, "requestCount", 1, 3000)
		wait(300)
		compare(GqlTestTransport.openedUrls().length, 0)
	}

	function test_logoutUrlMustBeAWebAddress(){
		signIn("access-token-of-the-session")
		GqlTestTransport.queueResponse("Logout", JSON.stringify({"data": {"Logout": {"ok": true, "logoutUrl": "file:///etc/passwd"}}}))

		AuthorizationController.logout()

		tryCompare(GqlTestTransport, "requestCount", 1, 3000)
		wait(300)
		compare(GqlTestTransport.openedUrls().length, 0)
	}

	// The server shows its page in the language of the application: a page prepared before the change is not opened
	function test_changedLanguagePreparesTheLoginAnew(){
		let providers = AuthorizationController.externalLoginProviders
		AuthorizationController.interfaceLanguage = "en_US"
		AuthorizationController.externalLoginProviders = [{"id": "account", "name": "Puma", "type": "Account"}]
		for (let number = 1; number <= 3; number++){
			GqlTestTransport.queueResponse("BeginExternalLogin", JSON.stringify({"data": {"BeginExternalLogin": {"loginId": "login-" + number, "authorizationUrl": "https://puma.example.com/SignIn?state=" + number}}}))
		}

		AuthorizationController.prepareExternalLogins(false)
		tryVerify(function(){ return requestsOf("BeginExternalLogin").length === 1 }, 3000)
		// The answer may still be on its way: it is for the old language then
		AuthorizationController.interfaceLanguage = "de_DE"
		tryVerify(function(){ return requestsOf("BeginExternalLogin").length === 2 }, 3000)
		wait(300)
		compare(requestsOf("BeginExternalLogin").length, 2, "One login per provider")

		AuthorizationController.interfaceLanguage = "ru_RU"
		tryVerify(function(){ return requestsOf("BeginExternalLogin").length === 3 }, 3000)
		wait(300)

		AuthorizationController.loginWithExternalProvider("account")
		compare(GqlTestTransport.openedUrls()[0], "https://puma.example.com/SignIn?state=3")

		AuthorizationController.cancelExternalLogin()
		AuthorizationController.externalLoginProviders = providers
		AuthorizationController.interfaceLanguage = ""
	}

	// The account of the server is offered for the sign-in, but there is nothing to link
	function test_ownAccountIsNotLinkable(){
		let providers = AuthorizationController.externalLoginProviders
		AuthorizationController.externalLoginProviders = [{"id": "account", "name": "Puma", "type": "Account"}, {"id": "corp", "name": "Corp SSO", "type": "Generic"}]

		let linkableProviders = AuthorizationController.getLinkableLoginProviders()
		AuthorizationController.externalLoginProviders = providers

		compare(linkableProviders.length, 1)
		compare(linkableProviders[0].id, "corp")
	}
}
