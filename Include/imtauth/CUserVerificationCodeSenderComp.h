// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtauth/IUserVerificationCodeSender.h>
#include <imtmail/ISmtpClient.h>
#include <imtmail/ISmtpMessageCreator.h>


namespace imtauth
{


class CUserVerificationCodeSenderComp: public icomp::CComponentBase,  virtual public IUserVerificationCodeSender
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CUserVerificationCodeSenderComp);
		I_REGISTER_INTERFACE(IUserVerificationCodeSender);
		I_ASSIGN(m_smtpClientCompPtr, "SmtpClient", "SMTP client", false, "SmtpClient");
		I_ASSIGN(m_smtpMessageCreatorCompPtr, "SmtpMessageCreator", "SMTP message creator", false, "SmtpMessageCreator");
		I_ASSIGN(m_subjectAttrPtr, "Subject", "Subject of the letter", true, "Imaging Tools: Password Recovery");
		I_ASSIGN(m_bodyTemplateAttrPtr, "BodyTemplate", "Text of the letter, %1 is the code; nothing the user can write goes into it", true, "Your code to restore access to your account: %1\n\nThe code is valid for a few minutes. If you did not ask for it, ignore this letter: your password stays unchanged.");
	I_END_COMPONENT;

	// reimplemented (imtauth::IUserVerificationCodeSender)
	virtual bool SendCode(const IUserInfo& userInfo, const QByteArray& verificationCode) const override;

protected:
	I_REF(imtmail::ISmtpClient, m_smtpClientCompPtr);
	I_REF(imtmail::ISmtpMessageCreator, m_smtpMessageCreatorCompPtr);
	I_TEXTATTR(m_subjectAttrPtr);
	I_TEXTATTR(m_bodyTemplateAttrPtr);
};


} // namespace imtauth


