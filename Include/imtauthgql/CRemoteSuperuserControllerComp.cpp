// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CRemoteSuperuserControllerComp.h>


// ImtCore includes
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Users.h>


namespace imtauthgql
{


// public methods

// reimplemented (ISuperuserController)

bool CRemoteSuperuserControllerComp::SetSuperuserPassword(const QByteArray& password) const
{
	QString errorMessage;

	return CreateSuperuser(password, QByteArray(), errorMessage);
}


// reimplemented (ISuperuserSetupController)

imtauth::ISuperuserSetupController::SetupStatus CRemoteSuperuserControllerComp::GetSetupStatus(QString& errorMessage) const
{
	namespace userssdl = sdl::V1_0::imtauth;

	errorMessage.clear();
	userssdl::CheckSuperuserExistsRequestArguments arguments;
	arguments.input.emplace();

	imtgql::CGqlRequest gqlRequest;
	if (!userssdl::CCheckSuperuserExistsGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
		errorMessage = QStringLiteral("Cannot prepare the superuser status request");

		return SetupStatus::Error;
	}

	const userssdl::CCheckSuperuserPayload response = SendModelRequest<userssdl::CCheckSuperuserPayload>(gqlRequest, errorMessage);
	if (!errorMessage.isEmpty()){
		return SetupStatus::Error;
	}

	if (response.status.has_value() && *response.status == userssdl::ExistsStatus::EXISTS){
		return SetupStatus::ExistingUser;
	}

	if (!response.status.has_value() || *response.status != userssdl::ExistsStatus::NOT_EXISTS){
		errorMessage = response.message.has_value() ? *response.message : QString();

		return SetupStatus::Error;
	}

	if (!response.setupTokenRequired.has_value() || !*response.setupTokenRequired){
		return SetupStatus::NoTokenRequired;
	}

	return ReadLocalSetupToken().isEmpty() ? SetupStatus::InputRequired : SetupStatus::LocalToken;
}


bool CRemoteSuperuserControllerComp::CreateSuperuser(const QByteArray& password, const QByteArray& setupToken, QString& errorMessage) const
{
	errorMessage.clear();

	if (!m_applicationInfoCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ApplicationInfo' was not set", "CRemoteSuperuserControllerComp");
		return false;
	}

	namespace userssdl = sdl::V1_0::imtauth;

	userssdl::CreateSuperuserRequestArguments arguments;

	QString superuserName = m_superuserNameAttrPtr.IsValid() ? *m_superuserNameAttrPtr : QStringLiteral("superuser");
	arguments.input.emplace();
	arguments.input->name = superuserName;

	QString superuserMail = m_superuserMailAttrPtr.IsValid() ? *m_superuserMailAttrPtr : QStringLiteral("superuser");
	arguments.input->mail = superuserMail;

	arguments.input->password = password;

	// The token entered by the user; otherwise a desktop application with the server on the same machine proves the
	// access to it by the token file
	const QByteArray sentSetupToken = setupToken.trimmed().isEmpty() ? ReadLocalSetupToken() : setupToken.trimmed();
	if (!sentSetupToken.isEmpty()){
		arguments.input->setupToken = QString::fromUtf8(sentSetupToken);
	}

	imtgql::CGqlRequest gqlRequest;
	if (userssdl::CCreateSuperuserGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
		typedef userssdl::CCreateSuperuserPayload Response;

		Response response = SendModelRequest<Response>(gqlRequest, errorMessage);
		if (!errorMessage.isEmpty()){
			return false;
		}

		if (response.success.has_value() && *response.success){
			return true;
		}

		if (response.message.has_value()){
			errorMessage = *response.message;
		}
	}

	return false;
}


// private methods

QByteArray CRemoteSuperuserControllerComp::ReadLocalSetupToken() const
{
	if (m_setupTokenCompPtr.IsValid()){
		return m_setupTokenCompPtr->ReadSetupToken();
	}

	return QByteArray();
}


} // namespace imtauthgql


