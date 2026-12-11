// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QStringList>

// ImtCore includes
#include <imtauth/IPasswordPolicy.h>


namespace imtauthgui
{


/**
	Texts of the password requirements for the widgets, the same as the QML PasswordPolicyController shows.
*/
class PasswordRequirements
{
	Q_DECLARE_TR_FUNCTIONS(imtauthgui::PasswordRequirements)

public:
	/**
		Describe one rule, as reported by IPasswordPolicy::ValidatePasswordStrength.
		\return Empty string for an unknown rule.
	*/
	static QString DescribeRule(const QString& ruleId, const imtauth::IPasswordPolicy::StrengthRules& rules)
	{
		if (ruleId == QStringLiteral("MinLength")){
			return tr("at least %1 characters").arg(rules.minLength);
		}
		else if (ruleId == QStringLiteral("MaxLength")){
			return tr("at most %1 characters").arg(rules.maxLength);
		}
		else if (ruleId == QStringLiteral("LowercaseRequired")){
			return tr("a lowercase letter");
		}
		else if (ruleId == QStringLiteral("UppercaseRequired")){
			return tr("an uppercase letter");
		}
		else if (ruleId == QStringLiteral("DigitRequired")){
			return tr("a digit");
		}
		else if (ruleId == QStringLiteral("SpecialCharRequired")){
			return tr("a special character");
		}
		else if (ruleId == QStringLiteral("LoginAsPassword")){
			return tr("a password different from the login");
		}
		else if (ruleId == QStringLiteral("BlocklistedPassword")){
			return tr("a password that is not commonly used");
		}

		return QString();
	}

	/**
		List of all configured rules, to be shown next to the password input, so the user knows them before typing.
		\param violatedRuleIdsPtr Rules the current password candidate violates. If given, each rule that can be checked
			on the client is marked as fulfilled or not; the blocklist is known to the server only and stays unmarked.
		\return Empty string if no rule is configured.
	*/
	static QString GetRequirementsText(
				const imtauth::IPasswordPolicy::StrengthRules& rules,
				const QStringList* violatedRuleIdsPtr = nullptr)
	{
		QStringList ruleIds;
		if (rules.minLength > 0){
			ruleIds << QStringLiteral("MinLength");
		}

		if (rules.maxLength > 0){
			ruleIds << QStringLiteral("MaxLength");
		}

		if (rules.requireLowercase){
			ruleIds << QStringLiteral("LowercaseRequired");
		}

		if (rules.requireUppercase){
			ruleIds << QStringLiteral("UppercaseRequired");
		}

		if (rules.requireDigit){
			ruleIds << QStringLiteral("DigitRequired");
		}

		if (rules.requireSpecialChar){
			ruleIds << QStringLiteral("SpecialCharRequired");
		}

		if (rules.rejectLoginAsPassword){
			ruleIds << QStringLiteral("LoginAsPassword");
		}

		if (rules.blocklistUsed){
			ruleIds << QStringLiteral("BlocklistedPassword");
		}

		if (ruleIds.isEmpty()){
			return QString();
		}

		QString text = tr("Password requirements:");
		for (const QString& ruleId : ruleIds){
			QChar marker(0x2022); // bullet: not checked
			if (violatedRuleIdsPtr != nullptr && ruleId != QStringLiteral("BlocklistedPassword")){
				marker = violatedRuleIdsPtr->contains(ruleId) ? QChar(0x2717) : QChar(0x2713); // ballot x : check mark
			}

			text += QStringLiteral("\n") + marker + QStringLiteral(" ") + DescribeRule(ruleId, rules);
		}

		return text;
	}
};


} // namespace imtauthgui


