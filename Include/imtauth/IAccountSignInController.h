// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	Sign-in with the accounts of this server on its own page in the browser (single sign-on).

	An application starts the sign-in with IExternalLoginController::BeginLogin and opens the page. The page finishes it
	here: with a new sign-in of the user, or with the account this browser is signed in with already.
	The browser is known by a key it keeps in a cookie; the server stores only the hash of the key.

	\ingroup Authorization
*/
class IAccountSignInController: virtual public istd::IPolymorphic
{
public:
	/**
		Sign-in an application has started.
	*/
	struct PendingSignIn
	{
		/// Product the user signs in to, empty for this server itself.
		QByteArray productId;
		/// Language of the application, e.g. "de_DE"; empty if it named none.
		QByteArray languageId;
	};

	/**
		Account a browser is signed in with.
	*/
	struct BrowserAccount
	{
		QByteArray userId;
		QString login;
		QString name;
	};

	/**
		Result of finishing a sign-in. The page tells the user about it in his language.
	*/
	enum SignInStatus
	{
		SS_SIGNED_IN,
		SS_NOT_CONFIGURED,
		/// There is no such sign-in: it has expired or was finished already.
		SS_EXPIRED,
		/// The browser is signed in no more.
		SS_BROWSER_NOT_SIGNED_IN,
		/// The result cannot be stored.
		SS_FAILED
	};

	/**
		Public URL of the sign-in page; empty if the sign-in in the browser is off.
	*/
	virtual QString GetSignInUrl() const = 0;

	/**
		Find a sign-in that waits for the user.
		\param state	value from the URL of the page.
		\return false if there is none, it has expired or was finished already.
	*/
	virtual bool FindSignIn(const QByteArray& state, PendingSignIn& signIn) const = 0;

	/**
		Find the account the browser is signed in with. The account must still be open: the session of its sign-in exists,
		the user is enabled and may sign in without another provider.
	*/
	virtual bool FindBrowserAccount(const QByteArray& browserKey, BrowserAccount& account) const = 0;

	/**
		Finish a sign-in for the user who has just signed in on the page.
		\param accessToken				token of the session opened by the page; the browser stays signed in as long as this session.
										It is closed if the sign-in cannot be finished.
		\param isSecondFactorEntered	the user entered a code, and the sign-in accepted it.
		\param browserKey				[in, out] key of the browser before, whose sign-in ends; its new key.
	*/
	virtual SignInStatus CompleteSignIn(
				const QByteArray& state,
				const QByteArray& accessToken,
				bool isSecondFactorEntered,
				QByteArray& browserKey) const = 0;

	/**
		Finish a sign-in with the account the browser is signed in with. Called only after the user confirmed it.
	*/
	virtual SignInStatus ContinueSignIn(const QByteArray& state, const QByteArray& browserKey) const = 0;

	/**
		Finish a sign-in as cancelled by the user.
	*/
	virtual bool CancelSignIn(const QByteArray& state) const = 0;
};


} // namespace imtauth


