// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QString>


namespace imtgql
{
	class IGqlContextCreator;
	class IGqlRequestHandler;
}


namespace imtauthgql
{


/**
	GraphQL requests a page of the server sends to the handlers of its own process.
*/
namespace InternalGqlRequest
{


/**
	Run a request like one of a client of the application.
	\param applicationId	product of the context: the application itself.
	\param accessToken		session of the user, empty: anonymous.
	\param data				[out] payload of the command.
	\param message			[out] first error of the handler, for the user.
	\param errorMessage		[out] technical reason, for the log; empty if the handler refused the request.
	\param languageId		[optional] language of the message, e.g. "de_DE"; empty: English.
	\return false if the request failed.
*/
bool Execute(
			const imtgql::IGqlContextCreator& contextCreator,
			const QList<const imtgql::IGqlRequestHandler*>& handlers,
			const QByteArray& applicationId,
			const QByteArray& query,
			const QJsonObject& variables,
			const QByteArray& accessToken,
			QJsonObject& data,
			QString& message,
			QString& errorMessage,
			const QByteArray& languageId = QByteArray());


} // namespace InternalGqlRequest


} // namespace imtauthgql


