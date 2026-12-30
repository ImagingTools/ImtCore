// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CExternalAccountSyncComp.h>


namespace imtauth
{


// The first comparison waits until the server has started
constexpr int s_firstSyncDelayMs	= 60000;
constexpr int s_msPerMinute			= 60000;


// protected methods

// reimplemented (icomp::CComponentBase)

void CExternalAccountSyncComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (*m_intervalAttrPtr <= 0){
		return;
	}

	// One comparison at a time: a slow directory must not start a second one
	m_threadPool.setMaxThreadCount(1);

	QObject::connect(&m_timer, &QTimer::timeout, &m_timer, [this](){
		m_timer.setInterval(*m_intervalAttrPtr * s_msPerMinute);

		StartSynchronization();
	});

	m_timer.start(s_firstSyncDelayMs);
}


void CExternalAccountSyncComp::OnComponentDestroyed()
{
	m_timer.stop();
	m_threadPool.clear();
	m_threadPool.waitForDone();

	BaseClass::OnComponentDestroyed();
}


// private methods

void CExternalAccountSyncComp::StartSynchronization()
{
	if (!m_loginControllerCompPtr.IsValid() || m_threadPool.activeThreadCount() > 0){
		return;
	}

	m_threadPool.start([this](){
		const IExternalLoginController::AccountSyncResult result = m_loginControllerCompPtr->SynchronizeAccounts();
		if (result.disabledCount > 0 || result.enabledCount > 0 || !result.isComplete){
			SendInfoMessage(0, QStringLiteral("Comparison with the directories: %1 account(s) checked, %2 user(s) disabled, %3 enabled again, %4 without answer%5")
						.arg(result.checkedCount)
						.arg(result.disabledCount)
						.arg(result.enabledCount)
						.arg(result.unknownCount)
						.arg(result.isComplete ? QString() : QStringLiteral(", incomplete")));
		}
	});
}


} // namespace imtauth


