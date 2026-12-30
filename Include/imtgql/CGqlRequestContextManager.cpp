// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtgql/CGqlRequestContextManager.h>


namespace imtgql
{


thread_local istd::TSharedInterfacePtr<IGqlContext> CGqlRequestContextManager::s_context;
thread_local CGqlRequestContextManager::ForwardedErrorScope* CGqlRequestContextManager::s_forwardedErrorPtr = nullptr;


CGqlRequestContextManager::ForwardedErrorScope::ForwardedErrorScope(const QByteArray& token, QString& errorMessage)
	:m_previousPtr(s_forwardedErrorPtr),
	m_token(token),
	m_errorMessage(errorMessage)
{
	s_forwardedErrorPtr = this;
}


CGqlRequestContextManager::ForwardedErrorScope::~ForwardedErrorScope()
{
	s_forwardedErrorPtr = m_previousPtr;
}


bool CGqlRequestContextManager::ForwardedErrorScope::IsUnauthorized() const
{
	return m_isUnauthorized;
}


bool CGqlRequestContextManager::ForwardedErrorScope::IsForbidden() const
{
	return m_isForbidden;
}


void CGqlRequestContextManager::SetForwardedError(const IGqlContext* contextPtr, const QString& errorMessage, int httpStatus)
{
	if (s_forwardedErrorPtr != nullptr && &s_forwardedErrorPtr->m_errorMessage == &errorMessage){
		const bool isRequestToken = contextPtr != nullptr
					&& !s_forwardedErrorPtr->m_token.isEmpty() && contextPtr->GetToken() == s_forwardedErrorPtr->m_token;
		s_forwardedErrorPtr->m_isUnauthorized = httpStatus == 401 && isRequestToken;
		s_forwardedErrorPtr->m_isForbidden = httpStatus == 403 && isRequestToken;
	}
}


bool CGqlRequestContextManager::IsForwardedUnauthorized(const QString& errorMessage)
{
	return s_forwardedErrorPtr != nullptr && &s_forwardedErrorPtr->m_errorMessage == &errorMessage
				&& s_forwardedErrorPtr->m_isUnauthorized;
}


} // namespace imtgql
