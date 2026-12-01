# System Use Notification (IEC 62443-4-2 CR 1.12)

> CR 1.12: Components shall provide the capability to display a system use notification message before
> authenticating. The system use notification message shall be configurable by authorized personnel.

## Behaviour

- The sign-in page (`Qml/imtauthgui/AuthorizationPage.qml`) shows the notification above the username field,
  before anybody signs in. A long text scrolls inside its frame.
- If an acknowledgment is required, the user ticks "I have read and accept the notice above"; until then the
  "Sign in" button and the buttons of external identity providers are disabled. Every sign-in page asks again:
  the acceptance is cleared when the page opens and when the session ends.
- The sign-in page of the OAuth authorization server (`imtauth::COAuthAuthorizationServer`, see [OAuth.md](OAuth.md))
  shows the same notification above its form, and a required check box when the acknowledgment is required. It
  reads both through `IOAuthUserAuthenticator::GetSystemUseNotification` and passes the acceptance on to
  `Authorization`.
- The server enforces the acknowledgment too: `Authorization`, `UserToken` (also through LDAP) and
  `BeginExternalLogin` (not when linking an account in a session) are refused with
  "Accept the system use notification to sign in" unless `systemUseNotificationAccepted` is true. The refusal comes
  before the credentials are checked, so it is no failed sign-in attempt.
- Without a configured text nothing is shown and nothing is required.

## Interface

```graphql
type SystemUseNotification {
	enabled: Boolean!
	text: String
	acknowledgmentRequired: Boolean!
}

type Query {
	GetSystemUseNotification: SystemUseNotification!   # public, no session needed
}

input AuthorizationInput {
	...
	systemUseNotificationAccepted: Boolean
}

input BeginExternalLoginInput {
	...
	systemUseNotificationAccepted: Boolean
}
```

API clients that sign in with `Authorization` or `UserToken` send `systemUseNotificationAccepted: true` once the
product requires the acknowledgment.

## Configuration

`imtauthgql::CAuthorizationControllerComp`:

| Reference | Interface | Meaning |
| --- | --- | --- |
| `SystemUseNotificationTextParam` | `iprm::ITextParam` | The text; empty: no notification |
| `SystemUseNotificationAcknowledgmentParam` | `iprm::IEnableableParam` | The user must accept it |

Both are exported from `ImtAuthVoce/AuthorizationController` and `ImtCoreVoce/AuthorizationConcept`, whose command
lists also contain `GetSystemUseNotification`. A product puts both parameters into its server settings, so that
administrators (authorized personnel) change them in the settings page; changes of settings are recorded by the
security audit log where the product has it.

## Not covered

- The text is one text for all languages.
- Sign-in without the page (personal access tokens, server tokens) shows no notification; these are created by a
  signed-in user.
