// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtassist/CAssistantToolService.h>


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QSet>
#include <QtCore/QUuid>


namespace imtassist
{


const QString CAssistantToolService::s_applyToolName = QStringLiteral("assistant_applyChange");
const QString CAssistantToolService::s_discardToolName = QStringLiteral("assistant_discardChange");


namespace
{


bool IsValidPreviewId(const QByteArray& previewId)
{
	QUuid uuid = QUuid::fromString(QString::fromUtf8(previewId));

	return !uuid.isNull() && (uuid.toString(QUuid::WithoutBraces).toLatin1() == previewId);
}


QJsonObject CreatePreviewIdSchema()
{
	QJsonObject previewId;
	previewId["type"] = QStringLiteral("string");
	previewId["description"] = QStringLiteral("ID of the prepared change (previewId of the result of the changing tool)");

	QJsonObject properties;
	properties["previewId"] = previewId;

	QJsonObject retVal;
	retVal["type"] = QStringLiteral("object");
	retVal["properties"] = properties;
	retVal["required"] = QJsonArray({QStringLiteral("previewId")});
	retVal["additionalProperties"] = false;

	return retVal;
}


bool AreValidChanges(const QJsonArray& changes)
{
	for (const QJsonValue& change: changes){
		if (!change.isObject()){
			return false;
		}
	}

	return true;
}


} // namespace


CAssistantToolService::CAssistantToolService()
	:m_actionRegistryPtr(nullptr),
	m_auditLogPtr(nullptr)
{
}


void CAssistantToolService::SetActionRegistry(const IAssistantActionRegistry* registryPtr)
{
	m_actionRegistryPtr = registryPtr;
}


void CAssistantToolService::SetAuditLog(IAssistantAuditLog* auditLogPtr)
{
	m_auditLogPtr = auditLogPtr;
}


CActionPreviewStore& CAssistantToolService::GetPreviewStore()
{
	return m_previewStore;
}


QList<CAssistantToolService::Tool> CAssistantToolService::GetTools() const
{
	QList<Tool> retVal;
	if (m_actionRegistryPtr == nullptr){
		return retVal;
	}

	QSet<QString> names;
	for (const QByteArray& actionId: m_actionRegistryPtr->GetActionIds()){
		const IAssistantAction* actionPtr = m_actionRegistryPtr->GetAction(actionId);
		const QString name = GetToolName(actionId);
		if ((actionPtr == nullptr) || names.contains(name) || (name == s_applyToolName) || (name == s_discardToolName)){
			continue;
		}

		names.insert(name);

		Tool tool;
		tool.name = name;
		tool.actionId = actionId;
		tool.isChanging = (actionPtr->GetActionKind() == IAssistantAction::AK_CHANGE);
		tool.description = actionPtr->GetDescription();
		if (tool.isChanging){
			tool.description += QStringLiteral(" Only prepares the change: show its preview to the user and call %1 with the previewId after the user confirmed it.").arg(s_applyToolName);
		}

		tool.inputSchema = actionPtr->GetParameterSchema().ToJsonSchema();
		retVal.append(tool);
	}

	Tool apply;
	apply.name = s_applyToolName;
	apply.isChanging = true;
	apply.description = QStringLiteral("Apply a prepared change after the user confirmed its preview. A change can be applied once, by the user who prepared it, within some minutes; it is refused if the data changed in between.");
	apply.inputSchema = CreatePreviewIdSchema();
	retVal.append(apply);

	Tool discard;
	discard.name = s_discardToolName;
	discard.description = QStringLiteral("Discard a prepared change the user did not confirm. Nothing is changed.");
	discard.inputSchema = CreatePreviewIdSchema();
	retVal.append(discard);

	return retVal;
}


CAssistantToolService::CallResult CAssistantToolService::CallTool(const CAssistantRequestContext& context, const QString& toolName, const QJsonObject& arguments)
{
	if (!context.IsValid()){
		return CreateResult(CS_ACCESS_DENIED, QStringLiteral("The request has no authenticated user."));
	}

	if (toolName == s_applyToolName){
		return ApplyChange(context, arguments);
	}

	if (toolName == s_discardToolName){
		return DiscardChange(context, arguments);
	}

	IAssistantAction* actionPtr = FindAction(toolName);
	if (actionPtr == nullptr){
		Log(IAssistantAuditLog::ET_ACTION_REJECTED, context, "UnknownAction");

		return CreateResult(CS_UNKNOWN_TOOL, QStringLiteral("The tool does not exist."));
	}

	const QByteArray actionId = actionPtr->GetActionId();

	QString validationError;
	if (!actionPtr->GetParameterSchema().Validate(arguments, &validationError)){
		Log(IAssistantAuditLog::ET_ACTION_REJECTED, context, "InvalidParameters", actionId);

		// The error names the parameter and the rule, not the value
		return CreateResult(CS_INVALID_PARAMETERS, QStringLiteral("Invalid parameters: %1").arg(validationError));
	}

	if (!actionPtr->CheckAccess(context, arguments)){
		Log(IAssistantAuditLog::ET_ACTION_REJECTED, context, "AccessDenied", actionId);

		return CreateResult(CS_ACCESS_DENIED, QStringLiteral("You are not allowed to perform this function."));
	}

	if (actionPtr->GetActionKind() == IAssistantAction::AK_READ){
		return ExecuteAction(context, *actionPtr, arguments);
	}

	return PrepareChange(context, *actionPtr, arguments);
}


QString CAssistantToolService::GetToolName(const QByteArray& actionId)
{
	QString retVal = QString::fromUtf8(actionId);
	retVal.replace(QLatin1Char('.'), QLatin1Char('_'));

	return retVal;
}


QByteArray CAssistantToolService::GetStatusCode(CallStatus status)
{
	switch (status){
	case CS_OK:
		return QByteArrayLiteral("ok");
	case CS_UNKNOWN_TOOL:
		return QByteArrayLiteral("unknownTool");
	case CS_INVALID_PARAMETERS:
		return QByteArrayLiteral("invalidParameters");
	case CS_ACCESS_DENIED:
		return QByteArrayLiteral("accessDenied");
	case CS_STALE:
		return QByteArrayLiteral("stale");
	case CS_PREVIEW_NOT_FOUND:
		return QByteArrayLiteral("previewNotFound");
	case CS_PREVIEW_EXPIRED:
		return QByteArrayLiteral("previewExpired");
	case CS_PREVIEW_REJECTED:
		return QByteArrayLiteral("previewDiscarded");
	case CS_PREVIEW_IN_PROGRESS:
		return QByteArrayLiteral("previewInProgress");
	case CS_PREVIEW_ALREADY_APPLIED:
		return QByteArrayLiteral("alreadyApplied");
	default:
		return QByteArrayLiteral("failed");
	}
}


// private methods

IAssistantAction* CAssistantToolService::FindAction(const QString& toolName) const
{
	if (m_actionRegistryPtr == nullptr){
		return nullptr;
	}

	for (const QByteArray& actionId: m_actionRegistryPtr->GetActionIds()){
		if (GetToolName(actionId) == toolName){
			return m_actionRegistryPtr->GetAction(actionId);
		}
	}

	return nullptr;
}


CAssistantToolService::CallResult CAssistantToolService::ExecuteAction(const CAssistantRequestContext& context, IAssistantAction& action, const QJsonObject& arguments)
{
	const QByteArray actionId = action.GetActionId();

	IAssistantAction::Result result;
	QString userError;
	const IAssistantAction::ExecutionStatus status = action.Execute(context, arguments, result, userError);
	if (status != IAssistantAction::ES_SUCCEEDED){
		const bool isDenied = (status == IAssistantAction::ES_ACCESS_DENIED);
		Log(IAssistantAuditLog::ET_ACTION_EXECUTED, context, isDenied ? QByteArray("AccessDenied") : QByteArray("ActionFailed"), actionId);

		return CreateResult(isDenied ? CS_ACCESS_DENIED : CS_FAILED, userError.isEmpty() ? QStringLiteral("The function could not be executed.") : userError);
	}

	if (!action.GetResultSchema().Validate(result.data)){
		Log(IAssistantAuditLog::ET_ACTION_EXECUTED, context, "InvalidResult", actionId);

		return CreateResult(CS_FAILED, QStringLiteral("The function returned an invalid result."));
	}

	Log(IAssistantAuditLog::ET_ACTION_EXECUTED, context, "ok", actionId);

	return CreateResult(CS_OK, result.text, result.data);
}


CAssistantToolService::CallResult CAssistantToolService::PrepareChange(const CAssistantRequestContext& context, IAssistantAction& action, const QJsonObject& arguments)
{
	const QByteArray actionId = action.GetActionId();

	IAssistantAction::ChangePreview change;
	QString userError;
	const IAssistantAction::ExecutionStatus status = action.PrepareChange(context, arguments, change, userError);
	if ((status != IAssistantAction::ES_SUCCEEDED) || !AreValidChanges(change.changes)){
		const bool isDenied = (status == IAssistantAction::ES_ACCESS_DENIED);
		Log(IAssistantAuditLog::ET_ACTION_REJECTED, context, isDenied ? QByteArray("AccessDenied") : QByteArray("ActionFailed"), actionId);

		return CreateResult(isDenied ? CS_ACCESS_DENIED : CS_FAILED, userError.isEmpty() ? QStringLiteral("The change could not be prepared.") : userError);
	}

	CActionPreviewStore::Preview preview;
	preview.actionId = actionId;
	preview.schemaVersion = action.GetParameterSchema().GetVersion();
	preview.conversationId = QByteArrayLiteral("mcp");
	preview.parameters = arguments;
	preview.change = change;

	const QByteArray previewId = m_previewStore.AddPreview(context, preview);
	if (previewId.isEmpty() || !m_previewStore.GetPreview(previewId, context, preview)){
		Log(IAssistantAuditLog::ET_ACTION_REJECTED, context, "ActionFailed", actionId);

		return CreateResult(CS_FAILED, QStringLiteral("The change could not be prepared."));
	}

	Log(IAssistantAuditLog::ET_PREVIEW_CREATED, context, "ok", actionId, previewId);

	return CreateResult(
				CS_OK,
				QStringLiteral("Prepared, not applied: %1 Show the change to the user; apply it with %2 only after the user confirmed it.").arg(change.summary, s_applyToolName),
				CreatePreviewData(previewId, preview, m_previewStore.GetTimeToLive()));
}


CAssistantToolService::CallResult CAssistantToolService::ApplyChange(const CAssistantRequestContext& context, const QJsonObject& arguments)
{
	const QByteArray previewId = arguments.value(QStringLiteral("previewId")).toString().toUtf8();
	if (!IsValidPreviewId(previewId) || (arguments.size() != 1)){
		return CreateResult(CS_INVALID_PARAMETERS, QStringLiteral("Invalid parameters: previewId is required"));
	}

	CActionPreviewStore::Preview preview;
	const CActionPreviewStore::ClaimResult claimResult = m_previewStore.ClaimForExecution(previewId, context, preview);
	switch (claimResult){
	case CActionPreviewStore::CR_CLAIMED:
		break;
	case CActionPreviewStore::CR_ALREADY_COMPLETED:
		Log(IAssistantAuditLog::ET_PREVIEW_CONFIRMED, context, "alreadyProcessed", preview.actionId, previewId);
		if (preview.executionStatus == IAssistantAction::ES_SUCCEEDED){
			return CreateResult(CS_PREVIEW_ALREADY_APPLIED, QStringLiteral("The change was applied before."), preview.result.data);
		}

		return CreateResult(CS_PREVIEW_ALREADY_APPLIED, QStringLiteral("The change was processed before and failed: %1").arg(preview.userError));
	case CActionPreviewStore::CR_EXPIRED:
		Log(IAssistantAuditLog::ET_PREVIEW_CONFIRMED, context, "PreviewExpired", preview.actionId, previewId);

		return CreateResult(CS_PREVIEW_EXPIRED, QStringLiteral("The prepared change has expired. Prepare it again."));
	case CActionPreviewStore::CR_REJECTED:
		Log(IAssistantAuditLog::ET_PREVIEW_CONFIRMED, context, "PreviewRejected", preview.actionId, previewId);

		return CreateResult(CS_PREVIEW_REJECTED, QStringLiteral("The prepared change was discarded."));
	case CActionPreviewStore::CR_IN_PROGRESS:
		return CreateResult(CS_PREVIEW_IN_PROGRESS, QStringLiteral("The change is being applied."));
	default:
		Log(IAssistantAuditLog::ET_PREVIEW_CONFIRMED, context, "PreviewNotFound", QByteArray(), previewId);

		return CreateResult(CS_PREVIEW_NOT_FOUND, QStringLiteral("The prepared change does not exist."));
	}

	IAssistantAction* actionPtr = (m_actionRegistryPtr != nullptr) ? m_actionRegistryPtr->GetAction(preview.actionId) : nullptr;

	IAssistantAction::ExecutionStatus status = IAssistantAction::ES_FAILED;
	IAssistantAction::Result result;
	QString userError;
	QByteArray outcome = "failed";

	if ((actionPtr == nullptr) || (actionPtr->GetActionKind() != IAssistantAction::AK_CHANGE)){
		outcome = "UnknownAction";
	}
	else if ((actionPtr->GetParameterSchema().GetVersion() != preview.schemaVersion) || !actionPtr->GetParameterSchema().Validate(preview.parameters)){
		status = IAssistantAction::ES_STALE;
		outcome = "PreviewStale";
	}
	else if (!actionPtr->CheckAccess(context, preview.parameters)){
		status = IAssistantAction::ES_ACCESS_DENIED;
		outcome = "AccessDenied";
	}
	else{
		status = actionPtr->ApplyChange(context, preview.parameters, preview.change.stateToken, result, userError);
		outcome = (status == IAssistantAction::ES_SUCCEEDED) ? QByteArray("succeeded") : GetStatusCode(CS_FAILED);
		if ((status == IAssistantAction::ES_SUCCEEDED) && !actionPtr->GetResultSchema().Validate(result.data)){
			result.data = QJsonObject();
			outcome = "succeededWithInvalidResult";
		}
		else if (status != IAssistantAction::ES_SUCCEEDED){
			result = IAssistantAction::Result();
		}
	}

	m_previewStore.CompleteExecution(previewId, status, result, userError);
	Log(IAssistantAuditLog::ET_PREVIEW_CONFIRMED, context, outcome, preview.actionId, previewId);

	switch (status){
	case IAssistantAction::ES_SUCCEEDED:
		return CreateResult(CS_OK, result.text.isEmpty() ? QStringLiteral("The change was applied.") : result.text, result.data);
	case IAssistantAction::ES_STALE:
		return CreateResult(CS_STALE, QStringLiteral("The data changed after the preview. Prepare the change again."));
	case IAssistantAction::ES_ACCESS_DENIED:
		return CreateResult(CS_ACCESS_DENIED, QStringLiteral("You are not allowed to perform this change."));
	default:
		return CreateResult(CS_FAILED, userError.isEmpty() ? QStringLiteral("The change could not be applied.") : userError);
	}
}


CAssistantToolService::CallResult CAssistantToolService::DiscardChange(const CAssistantRequestContext& context, const QJsonObject& arguments)
{
	const QByteArray previewId = arguments.value(QStringLiteral("previewId")).toString().toUtf8();
	if (previewId.isEmpty() || (arguments.size() != 1)){
		return CreateResult(CS_INVALID_PARAMETERS, QStringLiteral("Invalid parameters: previewId is required"));
	}

	if (!m_previewStore.RejectPreview(previewId, context)){
		return CreateResult(CS_PREVIEW_NOT_FOUND, QStringLiteral("No prepared change to discard."));
	}

	Log(IAssistantAuditLog::ET_PREVIEW_REJECTED, context, "ok", QByteArray(), previewId);

	return CreateResult(CS_OK, QStringLiteral("The prepared change was discarded."));
}


void CAssistantToolService::Log(IAssistantAuditLog::EventType type, const CAssistantRequestContext& context, const QByteArray& outcome, const QByteArray& actionId, const QByteArray& previewId) const
{
	if (m_auditLogPtr == nullptr){
		return;
	}

	IAssistantAuditLog::Event event;
	event.type = type;
	event.correlationId = context.GetCorrelationId();
	event.userId = context.GetUserId();
	event.tenantId = context.GetTenantId();
	event.actionId = actionId;
	event.previewId = previewId;
	event.outcome = outcome;

	m_auditLogPtr->LogEvent(event);
}


CAssistantToolService::CallResult CAssistantToolService::CreateResult(CallStatus status, const QString& text, const QJsonObject& data)
{
	CallResult retVal;
	retVal.status = status;
	retVal.text = text;
	retVal.data = data;

	return retVal;
}


QJsonObject CAssistantToolService::CreatePreviewData(const QByteArray& previewId, const CActionPreviewStore::Preview& preview, int timeToLive)
{
	QJsonObject retVal;
	retVal["previewId"] = QString::fromUtf8(previewId);
	retVal["summary"] = preview.change.summary;
	retVal["target"] = preview.change.targetLabel;
	retVal["targetId"] = QString::fromUtf8(preview.change.targetId);
	retVal["changes"] = preview.change.changes;
	retVal["impact"] = preview.change.impact;
	retVal["expiresInSeconds"] = timeToLive;
	retVal["applied"] = false;

	return retVal;
}


} // namespace imtassist

