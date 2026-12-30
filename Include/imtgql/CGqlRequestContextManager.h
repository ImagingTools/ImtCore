// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtgql/IGqlContext.h>


namespace imtgql
{


class CGqlRequestContextManager
{
public:
	// Carries the upstream status alongside the legacy QString& handler output.
	class ForwardedErrorScope
	{
	public:
		ForwardedErrorScope(const QByteArray& token, QString& errorMessage);
		~ForwardedErrorScope();
		ForwardedErrorScope(const ForwardedErrorScope&) = delete;
		ForwardedErrorScope& operator=(const ForwardedErrorScope&) = delete;

		bool IsUnauthorized() const;
		/**
			Whether the upstream refused the token of the request as forbidden (403).
		*/
		bool IsForbidden() const;

	private:
		friend class CGqlRequestContextManager;
		ForwardedErrorScope* m_previousPtr;
		QByteArray m_token;
		QString& m_errorMessage;
		bool m_isUnauthorized = false;
		bool m_isForbidden = false;
	};

	// Pass the servlet's original error output by reference. The last call for that output replaces
	// the previous status, so report the upstream result that the handler actually returns.
	static void SetForwardedError(const IGqlContext* contextPtr, const QString& errorMessage, int httpStatus);
	// Whether the last SetForwardedError for the servlet's error output was an upstream 401 for the token of the request.
	// For a handler that answers the refusals of a provider in its payload: such a 401 must stay an error of the request.
	static bool IsForwardedUnauthorized(const QString& errorMessage);

	static void SetContext(const IGqlContext* contextPtr)
	{
		if (contextPtr == nullptr) {
			s_context.Reset();
			return;
		}

		s_context.MoveCastedPtr(contextPtr->CloneMe());
	}

	static IGqlContext* GetContext()
	{
		return s_context.GetPtr();
	}

	static void Clear()
	{
		s_context.Reset();
	}

private:
	static thread_local istd::TSharedInterfacePtr<IGqlContext> s_context;
	static thread_local ForwardedErrorScope* s_forwardedErrorPtr;
};


} // namespace imtgql


