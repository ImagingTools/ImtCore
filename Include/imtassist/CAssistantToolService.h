// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QList>

// ImtCore includes
#include <imtassist/CActionPreviewStore.h>
#include <imtassist/IAssistantActionRegistry.h>
#include <imtassist/IAssistantAuditLog.h>


namespace imtassist
{


/**
	The actions of the assistant as tools for an AI agent of the customer (the MCP endpoint).

	The model runs on the side of the customer: it lists the tools and calls them. A reading action is executed
	directly. A changing action is only prepared: the call returns the preview with an ID, and the change is applied by
	the tool \c assistant_applyChange with that ID, after the user of the agent confirmed it. The preview stays bound to
	the user and the tenant that prepared it and to the state token of the action, exactly as in the built-in
	assistant; a stale, expired, foreign or already applied preview is refused.

	Tool names are the action IDs with '.' replaced by '_', because agents accept only letters, digits, '_' and '-'.
	Parameter values, results and texts are never logged; the audit log gets the action, the preview and the outcome.

	\ingroup imtassist
*/
class CAssistantToolService
{
public:
	enum CallStatus
	{
		CS_OK,
		CS_UNKNOWN_TOOL,
		CS_INVALID_PARAMETERS,
		CS_ACCESS_DENIED,
		CS_FAILED,
		/**
			The target changed after the preview, or the action changed its parameters.
		*/
		CS_STALE,
		CS_PREVIEW_NOT_FOUND,
		CS_PREVIEW_EXPIRED,
		CS_PREVIEW_REJECTED,
		CS_PREVIEW_IN_PROGRESS,
		/**
			The preview was applied before; the result of that application is returned again.
		*/
		CS_PREVIEW_ALREADY_APPLIED
	};

	struct Tool
	{
		QString name;
		QByteArray actionId;
		QString description;
		QJsonObject inputSchema;
		bool isChanging = false;
	};

	struct CallResult
	{
		CallStatus status = CS_FAILED;
		/**
			Structured result: the data of a reading action, the preview of a prepared change or the result of an applied change.
		*/
		QJsonObject data;
		/**
			Text for the user of the agent, without confidential details.
		*/
		QString text;
	};

	static const QString s_applyToolName;
	static const QString s_discardToolName;

	CAssistantToolService();

	void SetActionRegistry(const IAssistantActionRegistry* registryPtr);
	void SetAuditLog(IAssistantAuditLog* auditLogPtr);
	CActionPreviewStore& GetPreviewStore();

	/**
		The tools: one per registered action, then the tools to apply or discard a prepared change.
	*/
	QList<Tool> GetTools() const;

	/**
		Call a tool for the principal of the context.
	*/
	CallResult CallTool(const CAssistantRequestContext& context, const QString& toolName, const QJsonObject& arguments);

	/**
		Name of the tool of an action.
	*/
	static QString GetToolName(const QByteArray& actionId);

	/**
		Code of a status for the agent, e.g. "accessDenied".
	*/
	static QByteArray GetStatusCode(CallStatus status);

private:
	IAssistantAction* FindAction(const QString& toolName) const;
	CallResult ExecuteAction(const CAssistantRequestContext& context, IAssistantAction& action, const QJsonObject& arguments);
	CallResult PrepareChange(const CAssistantRequestContext& context, IAssistantAction& action, const QJsonObject& arguments);
	CallResult ApplyChange(const CAssistantRequestContext& context, const QJsonObject& arguments);
	CallResult DiscardChange(const CAssistantRequestContext& context, const QJsonObject& arguments);
	void Log(IAssistantAuditLog::EventType type, const CAssistantRequestContext& context, const QByteArray& outcome, const QByteArray& actionId = QByteArray(), const QByteArray& previewId = QByteArray()) const;
	static CallResult CreateResult(CallStatus status, const QString& text, const QJsonObject& data = QJsonObject());
	static QJsonObject CreatePreviewData(const QByteArray& previewId, const CActionPreviewStore::Preview& preview, int timeToLive);

private:
	const IAssistantActionRegistry* m_actionRegistryPtr;
	IAssistantAuditLog* m_auditLogPtr;
	CActionPreviewStore m_previewStore;
};


} // namespace imtassist


