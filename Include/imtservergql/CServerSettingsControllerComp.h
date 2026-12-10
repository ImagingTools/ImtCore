// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// std includes
#include <functional>

// ImtCore includes
#include <imtauth/ISecurityAuditLog.h>
#include <imtauth/ISettingsChangeAudit.h>
#include <imtmail/ISmtpClient.h>
#include <imtserverapp/IJsonRepresentationController.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ServerSettings_fwd.h>


namespace imtservergql
{


/**
	Settings of the server that apply to all users (GetServerSettings, SetServerSettings), for the superuser only.
	Each parameter of Settings is a section; a product lists in its composition the sections that may be changed this way
	(e.g. LDAP, SMTP, sessions), the others are left to the configurator.

	A change of a section is checked as a whole and applied in one change group of the section, so its observers
	(e.g. the store of the settings file) get one notification; a refused change leaves the section as it was.
	The settings are read and changed in the main thread, where the components of the server observe them; the request
	waits for it up to ApplyTimeout. A change is reported to the security audit trail with the user and the IDs of the
	changed parameters, never their values; SettingsChangeAudit leaves it out of its own report.
*/
class CServerSettingsControllerComp: public sdl::V1_0::imtbase::CServerSettingsGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtbase::CServerSettingsGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CServerSettingsControllerComp);
		I_ASSIGN(m_settingsCompPtr, "Settings", "Sections of the server settings that the superuser may change, each one a parameter set", true, "AdminSettings");
		I_ASSIGN(m_representationControllerCompPtr, "RepresentationController", "Representation of the settings; it should refuse unknown parameters", true, "RepresentationController");
		I_ASSIGN(m_securityAuditLogCompPtr, "SecurityAuditLog", "Security audit trail of the changes", false, "SecurityAuditLog");
		I_ASSIGN(m_settingsChangeAuditCompPtr, "SettingsChangeAudit", "Audit of the changes of the settings file, which leaves out the changes reported here", false, "SettingsAudit");
		I_ASSIGN(m_smtpClientCompPtr, "SmtpClient", "Client that sends the test mail (SendTestMail)", false, "SmtpClient");
		I_ASSIGN(m_applyTimeoutAttrPtr, "ApplyTimeout", "Milliseconds a request waits for the main thread to read or change the settings", true, 10000);
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtbase::CServerSettingsGqlHandlerCompBase)
	virtual sdl::V1_0::imtbase::CParamsSet OnGetServerSettings(
				const sdl::V1_0::imtbase::CGetServerSettingsGqlRequest& getServerSettingsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CSetServerSettingsPayload OnSetServerSettings(
				const sdl::V1_0::imtbase::CSetServerSettingsGqlRequest& setServerSettingsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CSendTestMailPayload OnSendTestMail(
				const sdl::V1_0::imtbase::CSendTestMailGqlRequest& sendTestMailRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

private:
	/// Login of the superuser who sent the request, empty for anybody else
	static QByteArray GetSuperuserLogin(const ::imtgql::CGqlRequest& gqlRequest);

	/// Language of the request, empty without it
	static QByteArray GetLanguageId(const ::imtgql::CGqlRequest& gqlRequest);

	/// Text in the language of the request, English without it; the texts are marked with QT_TRANSLATE_NOOP("CServerSettingsControllerComp", ...)
	QString Translate(const char* text, const QByteArray& languageId) const;

	/**
		Run the task in the main thread and wait for it up to ApplyTimeout. A task that has not started by then is not run
		and false is returned.
	*/
	bool ExecuteInMainThread(const std::function<void()>& task) const;

	/// Change of a section, in the main thread; the IDs of the changed parameters are set if it succeeded
	bool ApplySection(
				const QByteArray& sectionId,
				const QJsonObject& sectionRepresentation,
				const iprm::IParamsSet* languageParamsPtr,
				const QByteArray& languageId,
				QByteArrayList& changedParamIds,
				QString& errorMessage) const;

private:
	I_REF(iprm::IParamsSet, m_settingsCompPtr);
	I_REF(imtserverapp::IJsonRepresentationController, m_representationControllerCompPtr);
	I_REF(imtauth::ISecurityAuditLog, m_securityAuditLogCompPtr);
	I_REF(imtauth::ISettingsChangeAudit, m_settingsChangeAuditCompPtr);
	I_REF(imtmail::ISmtpClient, m_smtpClientCompPtr);
	I_ATTR(int, m_applyTimeoutAttrPtr);
};


} // namespace imtservergql


