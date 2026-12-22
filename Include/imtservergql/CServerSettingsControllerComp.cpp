// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CServerSettingsControllerComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ServerSettings.h>


// std includes
#include <atomic>
#include <map>
#include <memory>

// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QJsonDocument>
#include <QtCore/QSemaphore>
#include <QtCore/QThread>

// ACF includes
#include <iqt/iqt.h>
#include <istd/CChangeGroup.h>
#include <iser/CMemoryWriteArchive.h>

// ImtCore includes
#include <imtauth/IUserInfo.h>
#include <imtauth/SecurityAudit.h>
#include <imtgql/IGqlContext.h>
#include <imtmail/CSmtpMessage.h>
#include <imtserverapp/IJsonRepresentationValidator.h>
#include <imtservergql/RequestParams.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ImtBaseTypes.h>


namespace imtservergql
{


namespace
{


const char* const s_busyMessage = QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "The server is busy, the settings were not read or changed. Try again later");


/// State of a parameter before a change, to tell afterwards whether it was changed
struct ParameterState
{
	const iser::ISerializable* parameterPtr = nullptr;
	/// A copy finds also the change of a value that is not serialized, e.g. a secret
	istd::IChangeableUniquePtr copyPtr;
	QByteArray archiveData;
};

typedef std::map<QByteArray, ParameterState> ParameterStates;


enum TaskStage
{
	TS_WAITING,
	TS_RUNNING,
	TS_ABANDONED
};


/// A task for the main thread, shared with the request that waits for it
struct MainThreadTask
{
	QSemaphore finished;
	std::atomic<int> stage{TS_WAITING};
};


QByteArray Serialize(const iser::ISerializable& parameter)
{
	iser::CMemoryWriteArchive archive(nullptr, false);
	if (!const_cast<iser::ISerializable&>(parameter).Serialize(archive)){
		return QByteArray();
	}

	return QByteArray(static_cast<const char*>(archive.GetBuffer()), archive.GetBufferSize());
}


void CollectParameterStates(const iprm::IParamsSet& paramsSet, const QByteArray& path, ParameterStates& states)
{
	const iprm::IParamsSet::Ids parameterIds = paramsSet.GetParamIds();
	for (const QByteArray& parameterId : parameterIds){
		if (parameterId.contains('/')){
			continue;
		}

		const iser::ISerializable* parameterPtr = paramsSet.GetParameter(parameterId);
		if (parameterPtr == nullptr){
			continue;
		}

		const QByteArray parameterPath = path + '/' + parameterId;

		const iprm::IParamsSet* subParamsSetPtr = dynamic_cast<const iprm::IParamsSet*>(parameterPtr);
		if (subParamsSetPtr != nullptr){
			CollectParameterStates(*subParamsSetPtr, parameterPath, states);

			continue;
		}

		ParameterState state;
		state.parameterPtr = parameterPtr;
		state.archiveData = Serialize(*parameterPtr);
		if ((parameterPtr->GetSupportedOperations() & (istd::IChangeable::SO_CLONE | istd::IChangeable::SO_COMPARE)) ==
					(istd::IChangeable::SO_CLONE | istd::IChangeable::SO_COMPARE)){
			state.copyPtr = parameterPtr->CloneMe();
		}

		states.emplace(parameterPath, std::move(state));
	}
}


QByteArrayList GetChangedParameters(const ParameterStates& states)
{
	QByteArrayList retVal;

	for (const auto& [parameterPath, state] : states){
		const bool isSerializedChanged = Serialize(*state.parameterPtr) != state.archiveData;
		const bool isCopyChanged = state.copyPtr && !state.parameterPtr->IsEqual(*state.copyPtr);
		if (isSerializedChanged || isCopyChanged){
			retVal.append(parameterPath);
		}
	}

	return retVal;
}


} // anonymous namespace


// protected methods

// reimplemented (sdl::V1_0::imtbase::CServerSettingsGqlHandlerCompBase)

sdl::V1_0::imtbase::CParamsSet CServerSettingsControllerComp::OnGetServerSettings(
			const sdl::V1_0::imtbase::CGetServerSettingsGqlRequest& /*getServerSettingsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CParamsSet response;
	const QByteArray languageId = GetLanguageId(gqlRequest);

	if (GetSuperuserLogin(gqlRequest).isEmpty()){
		errorMessage = Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "Only the superuser may read the settings of the server"), languageId);

		return response;
	}

	if (!m_settingsCompPtr.IsValid() || !m_representationControllerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'Settings' or 'RepresentationController' was not set", "CServerSettingsControllerComp");
		errorMessage = Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "The settings of the server are not available"), languageId);

		return response;
	}

	const std::unique_ptr<iprm::CParamsSet> languageParamsPtr = CreateLanguageParams(gqlRequest);

	QJsonObject representation;
	bool isRead = false;
	if (!ExecuteInMainThread([this, &representation, &isRead, &languageParamsPtr](){
				isRead = m_representationControllerCompPtr->GetRepresentationFromDataModel(*m_settingsCompPtr, representation, languageParamsPtr.get());
			})){
		errorMessage = Translate(s_busyMessage, languageId);

		return response;
	}

	if (!isRead || !response.ReadFromJsonObject(representation)){
		errorMessage = Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "The settings of the server cannot be read"), languageId);
		SendErrorMessage(0, errorMessage, "CServerSettingsControllerComp");

		return sdl::V1_0::imtbase::CParamsSet();
	}

	return response;
}


sdl::V1_0::imtbase::CSetServerSettingsPayload CServerSettingsControllerComp::OnSetServerSettings(
			const sdl::V1_0::imtbase::CSetServerSettingsGqlRequest& setServerSettingsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CSetServerSettingsPayload response;
	const QByteArray languageId = GetLanguageId(gqlRequest);

	const QByteArray login = GetSuperuserLogin(gqlRequest);
	if (login.isEmpty()){
		errorMessage = Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "Only the superuser may change the settings of the server"), languageId);

		return response;
	}

	if (!m_settingsCompPtr.IsValid() || !m_representationControllerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'Settings' or 'RepresentationController' was not set", "CServerSettingsControllerComp");
		errorMessage = Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "The settings of the server are not available"), languageId);

		return response;
	}

	const sdl::V1_0::imtbase::SetServerSettingsRequestArguments arguments = setServerSettingsRequest.GetRequestedArguments();
	if (!arguments.input || !arguments.input->sectionId || !arguments.input->data || arguments.input->sectionId->isEmpty()){
		errorMessage = Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "The section and its data are required"), languageId);

		return response;
	}

	const QByteArray sectionId = *arguments.input->sectionId;
	const QJsonDocument document = QJsonDocument::fromJson(arguments.input->data->toUtf8());
	if (!document.isObject()){
		errorMessage = Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "The data of the section are invalid"), languageId);

		return response;
	}

	const std::unique_ptr<iprm::CParamsSet> languageParamsPtr = CreateLanguageParams(gqlRequest);
	const QJsonObject sectionRepresentation = document.object();

	bool isApplied = false;
	QByteArrayList changedParamIds;
	QString applyErrorMessage;
	if (!ExecuteInMainThread([&](){
				isApplied = ApplySection(sectionId, sectionRepresentation, languageParamsPtr.get(), languageId, changedParamIds, applyErrorMessage);
			})){
		errorMessage = Translate(s_busyMessage, languageId);
		SendWarningMessage(0, QStringLiteral("The settings section '%1' was not changed: %2").arg(QString::fromUtf8(sectionId), errorMessage), "CServerSettingsControllerComp");

		return response;
	}

	if (!isApplied){
		errorMessage = applyErrorMessage;
		SendWarningMessage(0, QStringLiteral("The settings section '%1' was not changed: %2").arg(QString::fromUtf8(sectionId), errorMessage), "CServerSettingsControllerComp");

		return response;
	}

	if (!changedParamIds.isEmpty()){
		const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
		imtauth::ReportSecurityEvent(
					m_securityAuditLogCompPtr.GetPtr(),
					imtauth::SecurityAuditEvents::s_configurationChanged,
					imtauth::ISecurityAuditLog::O_SUCCESS,
					login,
					sectionId,
					QStringLiteral("Changed: %1").arg(QString::fromUtf8(changedParamIds.join(", "))),
					(gqlContextPtr != nullptr) ? gqlContextPtr->GetProductId() : QByteArray());
	}

	response.ok = true;

	return response;
}


sdl::V1_0::imtbase::CSendTestMailPayload CServerSettingsControllerComp::OnSendTestMail(
			const sdl::V1_0::imtbase::CSendTestMailGqlRequest& sendTestMailRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CSendTestMailPayload response;
	const QByteArray languageId = GetLanguageId(gqlRequest);

	if (GetSuperuserLogin(gqlRequest).isEmpty()){
		errorMessage = Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "Only the superuser may send a test mail"), languageId);

		return response;
	}

	if (!m_smtpClientCompPtr.IsValid()){
		errorMessage = Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "This server sends no mails"), languageId);

		return response;
	}

	const sdl::V1_0::imtbase::SendTestMailRequestArguments arguments = sendTestMailRequest.GetRequestedArguments();
	const QString recipient = (arguments.input && arguments.input->recipient) ? arguments.input->recipient->trimmed() : QString();
	if (recipient.isEmpty() || !recipient.contains('@')){
		errorMessage = Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "A valid e-mail address of the recipient is required"), languageId);

		return response;
	}

	imtmail::CSmtpMessage message;
	message.SetTo(recipient);
	message.SetSubject(Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "Test mail"), languageId));
	message.SetBody(Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "This is a test mail of the server. The settings of the mail server work."), languageId));

	// The client sends in the background; whether the mail was delivered is in its log
	if (!m_smtpClientCompPtr->SendEmail(message)){
		errorMessage = Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "The test mail could not be sent. Check the settings of the mail server"), languageId);

		return response;
	}

	response.ok = true;

	return response;
}


// private methods

QByteArray CServerSettingsControllerComp::GetLanguageId(const ::imtgql::CGqlRequest& gqlRequest)
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();

	return (gqlContextPtr != nullptr) ? gqlContextPtr->GetLanguageId() : QByteArray();
}


QString CServerSettingsControllerComp::Translate(const char* text, const QByteArray& languageId) const
{
	// Without a language of the request the text stays English, not the language of the server
	if (languageId.isEmpty() || !m_translationManagerCompPtr.IsValid()){
		return QString::fromUtf8(text);
	}

	return QString::fromUtf8(iqt::GetTranslation(m_translationManagerCompPtr.GetPtr(), text, languageId, QByteArrayLiteral("CServerSettingsControllerComp")));
}


QByteArray CServerSettingsControllerComp::GetSuperuserLogin(const ::imtgql::CGqlRequest& gqlRequest)
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr){
		return QByteArray();
	}

	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr->GetUserInfo();
	if ((userInfoPtr == nullptr) || !userInfoPtr->IsAdmin()){
		return QByteArray();
	}

	return userInfoPtr->GetId();
}


bool CServerSettingsControllerComp::ExecuteInMainThread(const std::function<void()>& task) const
{
	QCoreApplication* applicationPtr = QCoreApplication::instance();
	if ((applicationPtr == nullptr) || (QThread::currentThread() == applicationPtr->thread())){
		task();

		return true;
	}

	std::shared_ptr<MainThreadTask> statePtr = std::make_shared<MainThreadTask>();

	QMetaObject::invokeMethod(applicationPtr, [statePtr, task](){
		int expectedStage = TS_WAITING;
		if (!statePtr->stage.compare_exchange_strong(expectedStage, TS_RUNNING)){
			return;
		}

		task();

		statePtr->finished.release();
	}, Qt::QueuedConnection);

	if (statePtr->finished.tryAcquire(1, *m_applyTimeoutAttrPtr)){
		return true;
	}

	int expectedStage = TS_WAITING;
	if (statePtr->stage.compare_exchange_strong(expectedStage, TS_ABANDONED)){
		return false;
	}

	// The task has started, so its result is the answer
	statePtr->finished.acquire();

	return true;
}


bool CServerSettingsControllerComp::ApplySection(
			const QByteArray& sectionId,
			const QJsonObject& sectionRepresentation,
			const iprm::IParamsSet* languageParamsPtr,
			const QByteArray& languageId,
			QByteArrayList& changedParamIds,
			QString& errorMessage) const
{
	if (!m_settingsCompPtr->GetParamIds(true).contains(sectionId) || sectionId.contains('/')){
		errorMessage = Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "Unknown section '%1'"), languageId).arg(QString::fromUtf8(sectionId));

		return false;
	}

	iprm::IParamsSet* sectionPtr = dynamic_cast<iprm::IParamsSet*>(m_settingsCompPtr->GetEditableParameter(sectionId));
	if (sectionPtr == nullptr){
		errorMessage = Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "Unknown section '%1'"), languageId).arg(QString::fromUtf8(sectionId));

		return false;
	}

	// The settings with this section only: the names of the section and of its parameters lead the path in an error
	sdl::V1_0::imtbase::CParameter parameter;
	parameter.id = sectionId;
	parameter.typeId = sdl::V1_0::imtbase::CParamTypeIds::ParamTypeIdsFields::ParamsSet.toUtf8();
	parameter.data = QString::fromUtf8(QJsonDocument(sectionRepresentation).toJson(QJsonDocument::Compact));

	imtsdl::TElementList<sdl::V1_0::imtbase::CParameter> parameters;
	parameters << parameter;

	sdl::V1_0::imtbase::CParamsSet settingsRepresentation;
	settingsRepresentation.parameters = parameters;

	QJsonObject representation;
	if (!settingsRepresentation.WriteToJsonObject(representation)){
		errorMessage = Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "The data of the section are invalid"), languageId);

		return false;
	}

	const imtserverapp::IJsonRepresentationValidator* validatorPtr =
				dynamic_cast<const imtserverapp::IJsonRepresentationValidator*>(m_representationControllerCompPtr.GetPtr());
	if ((validatorPtr != nullptr) && !validatorPtr->CheckRepresentation(representation, *m_settingsCompPtr, errorMessage, languageParamsPtr)){
		return false;
	}

	ParameterStates states;
	CollectParameterStates(*sectionPtr, sectionId, states);

	if (m_settingsChangeAuditCompPtr.IsValid()){
		m_settingsChangeAuditCompPtr->BeginReportedChange();
	}

	bool isApplied = false;
	{
		// The observers of the section, e.g. the store of the settings file, get one notification
		istd::CChangeGroup sectionChangeGroup(sectionPtr);

		isApplied = m_representationControllerCompPtr->GetDataModelFromRepresentation(representation, *m_settingsCompPtr);
	}

	if (m_settingsChangeAuditCompPtr.IsValid()){
		m_settingsChangeAuditCompPtr->EndReportedChange();
	}

	if (!isApplied){
		errorMessage = Translate(QT_TRANSLATE_NOOP("CServerSettingsControllerComp", "The settings could not be changed"), languageId);

		return false;
	}

	changedParamIds = GetChangedParameters(states);

	return true;
}


} // namespace imtservergql


