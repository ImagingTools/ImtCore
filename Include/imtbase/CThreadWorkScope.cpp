// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/CThreadWorkScope.h>


// STL includes
#include <utility>
#include <vector>

// Qt includes
#include <QtCore/QtGlobal>


namespace imtbase
{


static thread_local int s_scopeDepth = 0;
static thread_local std::vector<std::function<void()>> s_endFunctions;


// public methods

CThreadWorkScope::CThreadWorkScope()
{
	++s_scopeDepth;
}


CThreadWorkScope::~CThreadWorkScope()
{
	if (s_scopeDepth == 1){
		// A function may start a work itself: the scope is still active, so a function added meanwhile is called as well
		while (!s_endFunctions.empty()){
			const std::function<void()> function = std::move(s_endFunctions.back());
			s_endFunctions.pop_back();

			function();
		}
	}

	--s_scopeDepth;
}


// public static methods

bool CThreadWorkScope::IsActive()
{
	return s_scopeDepth > 0;
}


void CThreadWorkScope::CallAtEnd(std::function<void()> function)
{
	Q_ASSERT(IsActive());

	s_endFunctions.push_back(std::move(function));
}


} // namespace imtbase


