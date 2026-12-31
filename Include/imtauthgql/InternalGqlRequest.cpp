// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/InternalGqlRequest.h>


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QScopeGuard>

// ImtCore includes
#include <imtbase/imtbase.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <imtgql/IGqlContextCreator.h>
#include <imtgql/IGqlRequestHandler.h>


namespace imtauthgql
{


namespace InternalGqlRequest
{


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
			const QByteArray& languageId)
{
	data = QJsonObject();
	message.clear();
	errorMessage.clear();

	// The context of the user of this request must not stay on the thread
	auto cleanup = qScopeGuard([](){
		imtgql::CGqlRequestContextManager::Clear();
	});

	QJsonObject body;
	body["query"] = QString::fromUtf8(query);
	body["variables"] = variables;

	imtgql::CGqlRequest request;
	qsizetype errorPosition = -1;
	if (!request.ParseQuery(QJsonDocument(body).toJson(QJsonDocument::Compact), errorPosition)){
		errorMessage = QStringLiteral("an internal request could not be parsed");

		return false;
	}

	imtgql::IGqlContext::Headers contextHeaders;
	if (!accessToken.isEmpty()){
		contextHeaders.insert(imtbase::s_authenticationTokenHeaderId, accessToken);
	}

	contextHeaders.insert(imtbase::s_productIdHeaderId, applicationId);

	imtgql::IGqlContextCreator::ContextCreationError contextError;
	imtgql::IGqlContextUniquePtr gqlContextPtr = contextCreator.CreateGqlContext(contextHeaders, contextError);
	if (!gqlContextPtr.IsValid()){
		return false;
	}

	gqlContextPtr->SetLanguageId(languageId);
	request.SetGqlContext(imtgql::IGqlContextSharedPtr(std::move(gqlContextPtr)));

	const QByteArray commandId = request.GetCommandId();
	for (const imtgql::IGqlRequestHandler* handlerPtr : handlers){
		if (handlerPtr == nullptr || !handlerPtr->IsRequestSupported(request)){
			continue;
		}

		QString handlerError;
		const QJsonObject response = handlerPtr->CreateResponse(request, handlerError);
		const QJsonArray errors = response.value("errors").toArray();
		if (response.isEmpty() || !errors.isEmpty()){
			message = errors.isEmpty() ? handlerError : errors.first().toObject().value("message").toString();
			message = message.left(300);

			return false;
		}

		QJsonObject payload = response.contains("data") ? response.value("data").toObject() : response;
		const QString commandKey = QString::fromUtf8(commandId);
		if (payload.value(commandKey).isObject()){
			payload = payload.value(commandKey).toObject();
		}

		data = payload;

		return true;
	}

	errorMessage = QStringLiteral("no handler for the command '%1'").arg(QString::fromUtf8(commandId));

	return false;
}


} // namespace InternalGqlRequest


} // namespace imtauthgql


