// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtrest/CHttpServletCompBase.h>
#include <imtgql/IGqlContextCreator.h>


namespace imtservergql
{


/**
	Passes the requests on to another servlet. With DenyAnonymousRequests it refuses those of
	callers who have not logged in (HTTP 401) first; without it only passes them on.

	For servlets that do not check the credentials themselves, such as the file access. A caller
	is logged in when the context made of the headers of its request has a user, as in
	\ref CHttpGraphQLServletComp.
*/
class CAuthenticationGuardServletComp: public imtrest::CHttpServletCompBase
{
public:
	using BaseClass = imtrest::CHttpServletCompBase;

	I_BEGIN_COMPONENT(CAuthenticationGuardServletComp);
		I_ASSIGN(m_servletCompPtr, "Servlet", "Servlet the requests are passed on to", true, "Servlet");
		I_ASSIGN(m_gqlContextCreatorCompPtr, "GqlContextCreator", "Checks the credentials of a request", false, "AuthenticationManager");
		I_ASSIGN(m_isAnonymousDeniedAttrPtr, "DenyAnonymousRequests", "Refuse the requests of callers who have not logged in (HTTP 401)", true, false);
	I_END_COMPONENT;

	// reimplemented (imthttp::IRequestServlet)
	virtual bool IsCommandSupported(const QByteArray& commandId) const override;
	virtual imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& subCommandId = QByteArray()) const override;

private:
	bool IsLoggedIn(const imthttp::IRequest& request) const;

private:
	I_REF(imthttp::IRequestServlet, m_servletCompPtr);
	I_REF(imtgql::IGqlContextCreator, m_gqlContextCreatorCompPtr);
	I_ATTR(bool, m_isAnonymousDeniedAttrPtr);
};


} // namespace imtservergql


