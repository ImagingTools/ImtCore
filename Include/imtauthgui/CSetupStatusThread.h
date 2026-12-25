// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


#include <QtCore/QThread>

#include <imtauth/IPasswordPolicy.h>
#include <imtauth/ISuperuserProvider.h>
#include <imtauth/ISuperuserSetupController.h>


namespace imtauthgui
{


/** One outstanding status check per login window. Only run() executes on the worker. */
class CSetupStatusThread: public QThread
{
public:
	using Status = imtauth::ISuperuserSetupController::SetupStatus;

	void Check(
				const imtauth::ISuperuserProvider& provider,
				const imtauth::ISuperuserSetupController* setupPtr,
				const imtauth::IPasswordPolicy* policyPtr)
	{
		if (m_creating){
			// A reconnect may precede the reply to CreateSuperuser. Check once after it completes.
			m_checkAfterCreation = true;

			return;
		}

		if (m_pending){
			m_restart = m_discard;
			return;
		}

		m_providerPtr = &provider;
		m_setupPtr = setupPtr;
		m_policyPtr = policyPtr;
		m_pending = true;
		m_discard = false;
		start();
	}

	void Cancel()
	{
		m_checkAfterCreation = false;
		m_discard = true;
		m_restart = false;
		if (m_pending){
			requestInterruption();
			// Leave the nested network event loop. DoSyncPost aborts the unfinished reply.
			quit();
		}
	}

	// Keep the guard until the GUI handles the queued creation result, even if the worker has exited.
	bool BeginCreation()
	{
		if (m_creating){
			return false;
		}

		m_creating = true;
		Cancel();

		return true;
	}

	// Returns whether the GUI should request fresh status before acting on the creation reply.
	bool EndCreation()
	{
		m_creating = false;
		const bool checkAfterCreation = m_checkAfterCreation;
		m_checkAfterCreation = false;

		return checkAfterCreation;
	}

	// Called on the GUI thread from the queued finished signal. Discard replies from a previous connection.
	bool TakeResult(Status& status, QString& message, imtauth::IPasswordPolicy::StrengthRules& rules)
	{
		m_pending = false;
		if (m_restart){
			m_restart = false;
			Check(*m_providerPtr, m_setupPtr, m_policyPtr);

			return false;
		}

		if (m_discard){
			return false;
		}

		status = m_status;
		message = m_message;
		rules = m_rules;

		return true;
	}

protected:
	void run() override
	{
		if (isInterruptionRequested()){
			return;
		}

		m_message.clear();
		m_status = ReadStatus();
		if (!isInterruptionRequested() && m_policyPtr != nullptr && m_status != Status::ExistingUser && m_status != Status::Error){
			m_rules = m_policyPtr->GetStrengthRules();
		}
	}

private:
	Status ReadStatus()
	{
		if (m_setupPtr != nullptr){
			return m_setupPtr->GetSetupStatus(m_message);
		}

		switch (m_providerPtr->SuperuserExists(m_message)){
		case imtauth::ISuperuserProvider::ES_EXISTS:
			return Status::ExistingUser;
		case imtauth::ISuperuserProvider::ES_NOT_EXISTS:
			return Status::NoTokenRequired;
		default:
			return Status::Error;
		}
	}

private:
	const imtauth::IPasswordPolicy* m_policyPtr = nullptr;
	imtauth::IPasswordPolicy::StrengthRules m_rules;
	const imtauth::ISuperuserProvider* m_providerPtr = nullptr;
	const imtauth::ISuperuserSetupController* m_setupPtr = nullptr;
	Status m_status = Status::Error;
	QString m_message;
	bool m_creating = false;
	bool m_checkAfterCreation = false;
	bool m_pending = false;
	bool m_discard = false;
	bool m_restart = false;
};


} // namespace imtauthgui
