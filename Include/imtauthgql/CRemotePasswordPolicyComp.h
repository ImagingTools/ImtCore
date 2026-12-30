// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IPasswordPolicy.h>
#include <imtclientgql/TClientRequestManagerCompWrap.h>


namespace imtauthgql
{


/**
	Client side of the password policy: asks the server for the published strength rules (GetPasswordPolicy),
	so that a client can show them and check a password candidate before it is sent.
	Only the strength rules are known on the client: the blocklist, the password history and the lifetime
	are checked by the server, which stays authoritative. The methods for them answer neutrally here.
*/
class CRemotePasswordPolicyComp:
			public imtclientgql::TClientRequestManagerCompWrap<ilog::CLoggerComponentBase>,
			virtual public imtauth::IPasswordPolicy
{
public:
	typedef imtclientgql::TClientRequestManagerCompWrap<ilog::CLoggerComponentBase> BaseClass;

	I_BEGIN_COMPONENT(CRemotePasswordPolicyComp)
		I_REGISTER_INTERFACE(imtauth::IPasswordPolicy);
	I_END_COMPONENT;

	// reimplemented (imtauth::IPasswordPolicy)
	virtual StrengthRules GetStrengthRules() const override;
	virtual bool ValidatePasswordStrength(const QByteArray& login, const QString& password, QStringList& violatedRuleIds) const override;
	virtual bool IsPasswordReused(const imtauth::IUserInfo& userInfo, const QByteArray& login, const QByteArray& password) const override;
	virtual bool IsPasswordChangeAllowed(const imtauth::IUserInfo& userInfo) const override;
	virtual LifetimeStatus GetPasswordLifetimeStatus(const imtauth::IUserInfo& userInfo, int& daysUntilExpiration) const override;
	virtual bool IsAssignedPasswordTemporary() const override;
	virtual int GetTemporaryPasswordLifetime() const override;
	virtual int GetPasswordHistoryDepth() const override;
	virtual void OnPasswordChanged(imtauth::IUserInfo& userInfo, const QByteArray& previousPasswordHash) const override;

private:
	/**
		Request the published policy from the server.
		\return \c false if the server could not be asked; the rules then stay neutral.
	*/
	bool RequestPolicy(StrengthRules& rules, int& historyDepth) const;
};


} // namespace imtauthgql


