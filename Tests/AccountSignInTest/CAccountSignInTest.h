// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Sign-in with the accounts of the server on its own page: the controller, the page over HTTP and the browser that stays
	signed in.
*/
class CAccountSignInTest: public QObject
{
	Q_OBJECT

private Q_SLOTS:
	void testProvider_OfferedWithSafeUrlOnly_data();
	void testProvider_OfferedWithSafeUrlOnly();
	void testProvider_OtherProvidersArePassedOn();
	void testBegin_LinkIsRefused();
	void testPage_HeadersAndEscaping();
	void testPage_LanguageOfBrowser();
	void testPage_LanguageOfApplication();
	void testPage_NameOfApplication();
	void testFindLanguage_data();
	void testFindLanguage();
	void testPage_UnknownStateAndSecondUse();
	void testPage_SignInIsVisibleToRequestLimit_data();
	void testPage_SignInIsVisibleToRequestLimit();
	void testOAuthForm_SignInIsVisibleToRequestLimit_data();
	void testOAuthForm_SignInIsVisibleToRequestLimit();
	void testOAuthPage_HiddenSignInIsRefused_data();
	void testOAuthPage_HiddenSignInIsRefused();
	void testPage_ForeignOriginIsRefused_data();
	void testPage_ForeignOriginIsRefused();
	void testSignIn_GivesUserAndProductOnce();
	void testSignIn_RefusalIsShownAndLoginWaits();
	void testSignIn_ReportsOfAuthorization_data();
	void testSignIn_ReportsOfAuthorization();
	void testSignIn_SecondFactor();
	void testSignIn_CodeWithoutSecondFactorSaysNothing();
	void testSignIn_Cancel();
	void testBrowser_ConfirmsInsteadOfPassword();
	void testBrowser_AnotherAccountReplacesFirst();
	void testBrowser_WithoutLifetimeSignsInEachTime();
	void testBrowser_EndsWithSessionUserAndProvider();
	void testBrowser_EndsWithSignOutInApplication();
	void testBrowser_UnknownKeyCannotContinue();
	void testSecondFactorRetryIsLimited();
};


