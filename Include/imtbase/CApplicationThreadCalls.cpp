// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/CApplicationThreadCalls.h>


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QMutex>
#include <QtCore/QMutexLocker>
#include <QtCore/QVector>

// STL includes
#include <algorithm>


namespace imtbase
{


namespace
{


struct PendingCall
{
	const void* ownerPtr = nullptr;
	CApplicationThreadCalls::Function function;
};


QMutex s_pendingCallsMutex;
QVector<PendingCall> s_pendingCalls;
bool s_isPreRoutineAdded = false;


void MakePendingCalls()
{
	QVector<PendingCall> calls;
	{
		QMutexLocker locker(&s_pendingCallsMutex);

		calls.swap(s_pendingCalls);
	}

	for (const PendingCall& call : std::as_const(calls)){
		call.function();
	}
}


// Also called by Qt at the end of the creation of QCoreApplication
void SchedulePendingCalls()
{
	QCoreApplication* applicationPtr = QCoreApplication::instance();
	if (applicationPtr == nullptr){
		return;
	}

	// In the thread of the application, when its event loop runs
	QMetaObject::invokeMethod(applicationPtr, &MakePendingCalls, Qt::QueuedConnection);
}


} // namespace


// public static methods

void CApplicationThreadCalls::Post(const void* ownerPtr, const Function& function)
{
	bool isApplicationCreated = false;
	{
		QMutexLocker locker(&s_pendingCallsMutex);

		s_pendingCalls.append(PendingCall{ownerPtr, function});

		isApplicationCreated = (QCoreApplication::instance() != nullptr);
		if (!isApplicationCreated && !s_isPreRoutineAdded){
			s_isPreRoutineAdded = true;

			// Called at the end of the creation of QCoreApplication, or right now if it was created meanwhile
			qAddPreRoutine(&SchedulePendingCalls);
		}
	}

	if (isApplicationCreated){
		SchedulePendingCalls();
	}
}


void CApplicationThreadCalls::Cancel(const void* ownerPtr)
{
	QMutexLocker locker(&s_pendingCallsMutex);

	s_pendingCalls.erase(
				std::remove_if(s_pendingCalls.begin(), s_pendingCalls.end(), [ownerPtr](const PendingCall& call){ return call.ownerPtr == ownerPtr; }),
				s_pendingCalls.end());
}


} // namespace imtbase


