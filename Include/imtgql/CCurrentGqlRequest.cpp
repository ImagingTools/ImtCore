// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtgql/CCurrentGqlRequest.h>


namespace imtgql
{


CCurrentGqlRequest::Scope::Scope(const IGqlRequest& request)
	:m_previousRequestPtr(CCurrentGqlRequest::Current())
{
	CCurrentGqlRequest::Current() = &request;
}


CCurrentGqlRequest::Scope::~Scope()
{
	CCurrentGqlRequest::Current() = m_previousRequestPtr;
}


const IGqlRequest* CCurrentGqlRequest::Get()
{
	return Current();
}


const IGqlRequest*& CCurrentGqlRequest::Current()
{
	static thread_local const IGqlRequest* s_requestPtr = nullptr;

	return s_requestPtr;
}


} // namespace imtgql
