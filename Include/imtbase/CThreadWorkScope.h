// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <functional>


namespace imtbase
{


/**
	A piece of work of the current thread: one request, one message or one task of a pool.
	A resource that is given to a thread for a work (for example a connection to the database, see imtdb::CDatabaseConnectionPool) is given
	back when the outermost scope of the thread ends, so a thread that waits for its next work holds nothing.
	The scopes can be nested, only the outermost one counts. The code outside of a scope works as well, but its thread keeps the resources
	until it ends.
*/
class CThreadWorkScope
{
public:
	CThreadWorkScope();
	~CThreadWorkScope();

	CThreadWorkScope(const CThreadWorkScope&) = delete;
	CThreadWorkScope& operator=(const CThreadWorkScope&) = delete;

	/**
		The current thread is inside of a scope.
	*/
	static bool IsActive();

	/**
		Call \a function in the current thread when its outermost scope ends. It should be called only inside of a scope, and the function
		should not throw. The functions are called in the reverse order.
	*/
	static void CallAtEnd(std::function<void()> function);
};


} // namespace imtbase


