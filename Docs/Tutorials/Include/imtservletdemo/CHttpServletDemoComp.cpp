#include <imtservletdemo/CHttpServletDemoComp.h>


// Qt includes
#include <QtCore/QFile>
#include <QtCore/QTextStream>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>
#include <QtCore/QUrlQuery>

// ImtCore includes
#include <imthttp/IRequest.h>
#include <imtrest/IResponder.h>
#include <imthttp/IResponse.h>
#include <imthttp/IProtocolEngine.h>
#include <imthttp/CHttpResponse.h>


namespace imtservletdemo
{


// protected methods

// reimplemented (imtrest::CHttpServletCompBase)

imtrest::IRequestHandler::ConstResponsePtr CHttpServletDemoComp::OnGet(
			const QByteArray& commandId,
			const imthttp::IRequest::CommandParams& commandParams,
			const HeadersMap& headers,
			const imthttp::CHttpRequest& request) const
{
	return imtrest::IRequestHandler::ConstResponsePtr(
				request.GetProtocolEngine().CreateResponse(
				request,
				imthttp::IProtocolEngine::SC_OK,
				"[GET] HELLO WORLD!",
				QByteArray("text/plain; charset=utf-8")));
}


imtrest::IRequestHandler::ConstResponsePtr CHttpServletDemoComp::OnPost(
			const QByteArray& commandId,
			const imthttp::IRequest::CommandParams& commandParams,
			const HeadersMap& headers,
			const imthttp::CHttpRequest& request) const
{
	return imtrest::IRequestHandler::ConstResponsePtr(
				request.GetProtocolEngine().CreateResponse(
				request,
				imthttp::IProtocolEngine::SC_OK,
				"[POST] HELLO WORLD!",
				QByteArray("text/plain; charset=utf-8")));
}


} //namespace imtservletdemo


