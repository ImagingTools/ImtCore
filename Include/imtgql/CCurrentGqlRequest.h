// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtgql/IGqlRequest.h>


namespace imtgql
{


/**
	The GraphQL request that the server processes on the current thread on behalf of a server-side caller.

	A component that answers a request asks its servlet for the request (IGqlRequestProvider), i.e. the
	request that came over HTTP. A server-side caller, e.g. an action of the assistant or the MCP endpoint,
	builds its own request with the context of the user and calls the handlers directly; while it does so,
	it sets that request here, so that the handlers take the user, the organization and the headers of the
	call (e.g. the document action) from it instead of from the request of the servlet.

	\ingroup imtgql
*/
class CCurrentGqlRequest
{
public:
	/**
		Sets the request for its lifetime and restores the previous one afterwards.
	*/
	class Scope
	{
	public:
		explicit Scope(const IGqlRequest& request)
			:m_previousRequestPtr(Current())
		{
			Current() = &request;
		}

		~Scope()
		{
			Current() = m_previousRequestPtr;
		}

		Scope(const Scope&) = delete;
		Scope& operator=(const Scope&) = delete;

	private:
		const IGqlRequest* m_previousRequestPtr;
	};

	/**
		The request set by the innermost scope of the current thread, or null.
	*/
	static const IGqlRequest* Get()
	{
		return Current();
	}

private:
	static const IGqlRequest*& Current()
	{
		static thread_local const IGqlRequest* s_requestPtr = nullptr;

		return s_requestPtr;
	}
};


} // namespace imtgql


