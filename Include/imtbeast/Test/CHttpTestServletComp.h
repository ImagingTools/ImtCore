// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <functional>

// Qt includes
#include <QtCore/QMutex>

// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imthttp/CHttpRequest.h>
#include <imthttp/IRequestServlet.h>


/**
	Servlet of HTTP. It answers at once with the function of the test, or takes the request as a worker manager does.
*/
class CHttpTestServletComp:
			public icomp::CComponentBase,
			virtual public imthttp::IRequestServlet
{
public:
	typedef icomp::CComponentBase BaseClass;
	typedef std::function<imthttp::ConstResponsePtr(const imthttp::CHttpRequest& request)> Handler;

	I_BEGIN_COMPONENT(CHttpTestServletComp);
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
	I_END_COMPONENT;

	~CHttpTestServletComp()
	{
		qDeleteAll(m_takenRequests);
	}

	// reimplemented (imthttp::IRequestServlet)
	bool IsCommandSupported(const QByteArray& /*commandId*/) const override
	{
		return true;
	}

	imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& /*subCommandId*/) const override
	{
		const auto& httpRequest = dynamic_cast<const imthttp::CHttpRequest&>(request);
		if (httpRequest.GetCommandId() == "/taken"){
			QMutexLocker locker(&m_mutex);

			m_takenRequests.append(&request);

			return {};
		}

		if (handler){
			return handler(httpRequest);
		}

		return CreateResponse(request, request.GetCommandId() + "|" + request.GetBody());
	}

	static imthttp::ConstResponsePtr CreateResponse(const imthttp::IRequest& request, const QByteArray& body)
	{
		return imthttp::ConstResponsePtr(request.GetProtocolEngine().CreateResponse(
					request, imthttp::IProtocolEngine::SC_OK, body, "text/plain").PopInterfacePtr());
	}

	QList<const imthttp::IRequest*> GetTakenRequests() const
	{
		QMutexLocker locker(&m_mutex);

		return m_takenRequests;
	}

	Handler handler;

private:
	mutable QMutex m_mutex;
	mutable QList<const imthttp::IRequest*> m_takenRequests;
};


