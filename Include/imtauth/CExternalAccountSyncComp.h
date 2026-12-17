// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QThreadPool>
#include <QtCore/QTimer>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IExternalLoginController.h>


namespace imtauth
{


/**
	Compares the linked external accounts with the directories of their providers at a fixed interval
	(IExternalLoginController::SynchronizeAccounts): a user whose account was disabled or deleted at the provider is
	disabled and signed out. The comparison runs in a thread of its own, one at a time, so the server keeps answering.
*/
class CExternalAccountSyncComp: public ilog::CLoggerComponentBase
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CExternalAccountSyncComp);
		I_ASSIGN(m_loginControllerCompPtr, "ExternalLoginController", "Controller comparing the linked accounts with the directories", true, "ExternalLoginController");
		I_ASSIGN(m_intervalAttrPtr, "SyncInterval", "Minutes between two comparisons, 0 switches them off", true, 15);
	I_END_COMPONENT;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

private:
	void StartSynchronization();

private:
	I_REF(IExternalLoginController, m_loginControllerCompPtr);
	I_ATTR(int, m_intervalAttrPtr);

	QTimer m_timer;
	QThreadPool m_threadPool;
};


} // namespace imtauth


