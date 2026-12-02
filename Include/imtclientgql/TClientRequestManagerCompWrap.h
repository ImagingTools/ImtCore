// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtclientgql/IGqlClient.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/CGqlRequestContextManager.h>


namespace imtclientgql
{


/**
	Shared GQL model request helpers (parse + context). No client binding —
	used by both sync and async request-manager wraps.
*/
class CClientRequestModelHelpers
{
public:
	/**
		Kind of failure \c ParseModelResponse found in a response.
	*/
	enum ParseError
	{
		PE_NONE = 0,
		/// The server handled the request and answered with GraphQL \c errors.
		PE_SERVER_ERROR,
		/// The response is not a JSON object or does not match the requested model.
		PE_INVALID_RESPONSE
	};

	/**
		Reads the model of \a commandId from a GraphQL response.
		\param	errorMessage	Receives the first GraphQL error message, or why the response could not be
								read. Empty on success.
		\param	parseErrorPtr	Optional; receives the kind of failure, \c PE_NONE on success.
	*/
	template<class SdlClass>
	static SdlClass ParseModelResponse(
				const QByteArray& responseData,
				const QByteArray& commandId,
				QString& errorMessage,
				ParseError* parseErrorPtr = nullptr)
	{
		errorMessage.clear();
		ParseError localParseError;
		ParseError& parseError = parseErrorPtr != nullptr ? *parseErrorPtr : localParseError;
		parseError = PE_NONE;

		const QJsonDocument document = QJsonDocument::fromJson(responseData);
		if (!document.isObject()){
			errorMessage = QStringLiteral("Response is invalid");
			parseError = PE_INVALID_RESPONSE;
			return SdlClass();
		}

		QJsonObject object = document.object();

		const QJsonValue payloadValue = object.value(QStringLiteral("payload"));
		if (payloadValue.isObject()){
			object = payloadValue.toObject();
		}
		else if (payloadValue.isString()){
			const QJsonDocument nested = QJsonDocument::fromJson(payloadValue.toString().toUtf8());
			if (nested.isObject()){
				object = nested.object();
			}
		}

		const QJsonValue errorsValue = object.value(QStringLiteral("errors"));
		const bool hasErrors = errorsValue.isArray() && !errorsValue.toArray().isEmpty();
		if (hasErrors){
			const QJsonValue firstError = errorsValue.toArray().at(0);
			if (firstError.isObject()){
				errorMessage = firstError.toObject().value(QStringLiteral("message")).toString();
			}
			if (errorMessage.isEmpty()){
				errorMessage = QStringLiteral("GraphQL error");
			}
			parseError = PE_SERVER_ERROR;
			if (!object.contains(QStringLiteral("data"))){
				return SdlClass();
			}
		}

		const QJsonValue dataValue = object.value(QStringLiteral("data"));
		if (dataValue.isObject()){
			object = dataValue.toObject();
			const QJsonValue commandValue = object.value(QString::fromUtf8(commandId));
			if (commandValue.isObject()){
				object = commandValue.toObject();
			}
		}

		SdlClass response;
		if (!response.OptReadFromJsonObject(object)){
			if (!response.ReadFromJsonObject(object)){
				if (errorMessage.isEmpty()){
					errorMessage = QStringLiteral("Response parsing error");
					parseError = PE_INVALID_RESPONSE;
				}
			}
		}
		return response;
	}

	static void AttachMissingContext(IGqlClient::GqlRequestPtr& requestPtr)
	{
		if (!requestPtr.IsValid() || requestPtr->GetRequestContext() != nullptr){
			return;
		}
		imtgql::IGqlContext* currentContextPtr = imtgql::CGqlRequestContextManager::GetContext();
		if (currentContextPtr == nullptr){
			return;
		}
		imtgql::CGqlRequest* concreteRequestPtr = dynamic_cast<imtgql::CGqlRequest*>(requestPtr.GetPtr());
		if (concreteRequestPtr == nullptr){
			return;
		}
		istd::IChangeableUniquePtr clonedContextPtr = currentContextPtr->CloneMe();
		imtgql::IGqlContextUniquePtr castedContextPtr;
		castedContextPtr.MoveCastedPtr(std::move(clonedContextPtr));
		concreteRequestPtr->SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(castedContextPtr)));
	}

	template<class SdlClass>
	static IGqlClient::GqlModelResult<SdlClass> ParseModelResult(const IGqlClient::GqlResult& result, const QByteArray& commandId)
	{
		if (result.errorCategory != IGqlClient::EC_NONE){
			return {{}, result.errorCategory,
						result.errorMessage.isEmpty() ? QStringLiteral("GraphQL request failed") : result.errorMessage,
						result.httpStatus};
		}
		if (!result.responsePtr.IsValid()){
			return {{}, IGqlClient::EC_INVALID_RESPONSE, QStringLiteral("Response is missing")};
		}

		IGqlClient::GqlModelResult<SdlClass> retVal;
		retVal.httpStatus = result.httpStatus;
		ParseError parseError = PE_NONE;
		retVal.model = ParseModelResponse<SdlClass>(result.responsePtr->GetResponseData(), commandId, retVal.errorMessage, &parseError);
		switch (parseError){
		case PE_NONE:
			retVal.errorCategory = IGqlClient::EC_NONE;
			break;
		case PE_SERVER_ERROR:
			retVal.errorCategory = IGqlClient::EC_SERVER_ERROR;
			break;
		case PE_INVALID_RESPONSE:
			retVal.errorCategory = IGqlClient::EC_INVALID_RESPONSE;
			break;
		}
		return retVal;
	}
};


/**
	Synchronous GQL model requests via \c IGqlClient (\c ApiClient).
*/
template <class Base>
class TClientRequestManagerCompWrap: public Base
{
public:
	typedef Base BaseClass;

	I_BEGIN_BASE_COMPONENT(TClientRequestManagerCompWrap);
		I_ASSIGN(m_apiClientCompPtr, "ApiClient", "Synchronous API Client (IGqlClient)", true, "ApiClient");
	I_END_COMPONENT;

protected:
	template<class SdlClass>
	IGqlClient::GqlModelResult<SdlClass> SendModelRequest(
				const imtgql::IGqlRequest& request, QString* forwardedErrorPtr = nullptr) const
	{
		if (!m_apiClientCompPtr.IsValid()){
			return {{}, IGqlClient::EC_INTERNAL, QStringLiteral("API client is not configured")};
		}

		IGqlClient::GqlRequestPtr requestPtr;
		requestPtr.MoveCastedPtr(request.CloneMe());
		if (!requestPtr.IsValid()){
			return {{}, IGqlClient::EC_INVALID_REQUEST, QStringLiteral("Request is invalid")};
		}

		CClientRequestModelHelpers::AttachMissingContext(requestPtr);

		const auto result = CClientRequestModelHelpers::ParseModelResult<SdlClass>(
					m_apiClientCompPtr->SendRequest(requestPtr), request.GetCommandId());
		if (forwardedErrorPtr != nullptr){
			imtgql::CGqlRequestContextManager::SetForwardedError(
						requestPtr->GetRequestContext(), *forwardedErrorPtr, result.httpStatus);
		}
		return result;
	}

	template<class SdlClass>
	SdlClass SendModelRequest(const imtgql::IGqlRequest& request, QString& errorMessage) const
	{
		const auto result = SendModelRequest<SdlClass>(request, &errorMessage);
		errorMessage = result.errorMessage;
		return result.model;
	}

	bool HasApiClient() const
	{
		return m_apiClientCompPtr.IsValid();
	}

protected:
	I_REF(imtclientgql::IGqlClient, m_apiClientCompPtr);
};


typedef TClientRequestManagerCompWrap<icomp::CComponentBase> CClientRequestManagerCompBase;


} // namespace imtclientgql
