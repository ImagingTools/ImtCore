// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/IBinaryDataController.h>
#include <imtrest/CHttpFileProviderBasedServletComp.h>


namespace imtrest
{


/**
	Servlet for the files the users upload (POST), read (GET) and delete (DELETE).

	A user may store a web page. The browser saves such a file instead of opening it as a page of the application:
	only the types that cannot run a script (pictures, PDF, plain text, audio, video) are shown in place.
*/
class CHttpFileControllerServletComp: public CHttpFileProviderBasedServletComp
{
public:
	typedef CHttpFileProviderBasedServletComp BaseClass;

	I_BEGIN_COMPONENT(CHttpFileControllerServletComp)
		I_REGISTER_INTERFACE(imthttp::IRequestServlet)
		I_ASSIGN_MULTI_0(m_binaryDataControllersCompPtr, "BinaryDataControllers", "Binary data controllers", false);
	I_END_COMPONENT

protected:
	// reimplemented (CHttpServletCompBase)
	imthttp::ConstResponsePtr OnGet(
				const QByteArray& commandId,
				const imthttp::IRequest::CommandParams& commandParams,
				const HeadersMap& headers,
				const imthttp::CHttpRequest& request) const override;
	imthttp::ConstResponsePtr OnPost(
				const QByteArray& commandId,
				const imthttp::IRequest::CommandParams& commandParams,
				const HeadersMap& headers,
				const imthttp::CHttpRequest& request) const override;
	imthttp::ConstResponsePtr OnDelete(
				const QByteArray& commandId,
				const imthttp::IRequest::CommandParams& commandParams,
				const HeadersMap& headers,
				const imthttp::CHttpRequest& request) const override;

private:
	I_MULTIREF(imtbase::IBinaryDataController, m_binaryDataControllersCompPtr);
};


} // namespace imtrest


