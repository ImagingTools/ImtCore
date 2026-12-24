// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <functional>


namespace imtbase
{


/**
	Calls made in the thread of the application, once it processes its events.

	Components are often created before QCoreApplication exists, sometimes in another thread whose event loop does not
	run: their timers and queued calls never come, and the settings read through the application (e.g. the settings
	described by a schema) are not available yet. A call posted here is made in the thread of the application as soon as
	its event loop runs: it is queued at the end of the creation of QCoreApplication, or at once if it exists.
*/
class CApplicationThreadCalls
{
public:
	typedef std::function<void()> Function;

	CApplicationThreadCalls() = delete;

	/**
		Posts \a function of \a ownerPtr. It can be called from any thread.
	*/
	static void Post(const void* ownerPtr, const Function& function);

	/**
		Removes the calls of \a ownerPtr that are not made yet. It is called by the owner before it is destroyed, in the
		thread of the application or before the application runs.
	*/
	static void Cancel(const void* ownerPtr);
};


} // namespace imtbase


