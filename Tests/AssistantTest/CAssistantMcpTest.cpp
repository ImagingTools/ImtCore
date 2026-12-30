// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CAssistantMcpTest.h"


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtassist/CAssistantActionRegistry.h>
#include <imtassist/CAssistantToolService.h>
#include <imtassist/CMcpProtocol.h>


using namespace imtassist;


namespace
{


const QByteArray s_tenantId = "tenant-a";


/**
	Notes of a tenant: one reading and one changing action, the change checked against a revision.
*/
struct CNoteDomain
{
	QMap<QByteArray, QString> texts;
	QMap<QByteArray, int> revisions;
	QSet<QByteArray> editors;
	int applyCount = 0;
};


class CReadNotesAction: virtual public IAssistantAction
{
public:
	explicit CReadNotesAction(CNoteDomain& domain)
		:m_domain(domain),
		m_parameterSchema("notes.read.parameters", 1),
		m_resultSchema("notes.read.result", 1)
	{
		m_parameterSchema.AddId("noteId", true);
		m_resultSchema.AddString("text", true, 1000);
	}

	virtual QByteArray GetActionId() const override { return "notes.read"; }
	virtual QString GetDescription() const override { return "Read a note."; }
	virtual ActionKind GetActionKind() const override { return AK_READ; }
	virtual const CParameterSchema& GetParameterSchema() const override { return m_parameterSchema; }
	virtual const CParameterSchema& GetResultSchema() const override { return m_resultSchema; }

	virtual bool CheckAccess(const CAssistantRequestContext& context, const QJsonObject& /*parameters*/) const override
	{
		return context.GetTenantId() == s_tenantId;
	}

	virtual ExecutionStatus Execute(const CAssistantRequestContext& /*context*/, const QJsonObject& parameters, Result& result, QString& userError) override
	{
		const QByteArray noteId = parameters.value("noteId").toString().toUtf8();
		if (!m_domain.texts.contains(noteId)){
			userError = QStringLiteral("No such note");

			return ES_FAILED;
		}

		result.data["text"] = m_domain.texts.value(noteId);

		return ES_SUCCEEDED;
	}

	virtual ExecutionStatus PrepareChange(const CAssistantRequestContext&, const QJsonObject&, ChangePreview&, QString&) override { return ES_FAILED; }
	virtual ExecutionStatus ApplyChange(const CAssistantRequestContext&, const QJsonObject&, const QByteArray&, Result&, QString&) override { return ES_FAILED; }

private:
	CNoteDomain& m_domain;
	CParameterSchema m_parameterSchema;
	CParameterSchema m_resultSchema;
};


class CWriteNoteAction: virtual public IAssistantAction
{
public:
	explicit CWriteNoteAction(CNoteDomain& domain)
		:m_domain(domain),
		m_parameterSchema("notes.write.parameters", 1),
		m_resultSchema("notes.write.result", 1)
	{
		m_parameterSchema.AddId("noteId", true);
		m_parameterSchema.AddString("text", true, 1000);
		m_resultSchema.AddId("noteId", true);
	}

	virtual QByteArray GetActionId() const override { return "notes.write"; }
	virtual QString GetDescription() const override { return "Replace the text of a note."; }
	virtual ActionKind GetActionKind() const override { return AK_CHANGE; }
	virtual const CParameterSchema& GetParameterSchema() const override { return m_parameterSchema; }
	virtual const CParameterSchema& GetResultSchema() const override { return m_resultSchema; }

	virtual bool CheckAccess(const CAssistantRequestContext& context, const QJsonObject& parameters) const override
	{
		return (context.GetTenantId() == s_tenantId) && m_domain.editors.contains(context.GetUserId())
					&& m_domain.texts.contains(parameters.value("noteId").toString().toUtf8());
	}

	virtual ExecutionStatus Execute(const CAssistantRequestContext&, const QJsonObject&, Result&, QString&) override { return ES_FAILED; }

	virtual ExecutionStatus PrepareChange(const CAssistantRequestContext& /*context*/, const QJsonObject& parameters, ChangePreview& preview, QString& /*userError*/) override
	{
		const QByteArray noteId = parameters.value("noteId").toString().toUtf8();

		QJsonObject change;
		change["field"] = QStringLiteral("text");
		change["oldValue"] = m_domain.texts.value(noteId);
		change["newValue"] = parameters.value("text").toString();

		preview.summary = QStringLiteral("Change the note %1").arg(QString::fromUtf8(noteId));
		preview.targetId = noteId;
		preview.changes.append(change);
		preview.stateToken = QByteArray::number(m_domain.revisions.value(noteId));

		return ES_SUCCEEDED;
	}

	virtual ExecutionStatus ApplyChange(const CAssistantRequestContext& /*context*/, const QJsonObject& parameters, const QByteArray& stateToken, Result& result, QString& /*userError*/) override
	{
		const QByteArray noteId = parameters.value("noteId").toString().toUtf8();
		if (QByteArray::number(m_domain.revisions.value(noteId)) != stateToken){
			return ES_STALE;
		}

		m_domain.texts[noteId] = parameters.value("text").toString();
		++m_domain.revisions[noteId];
		++m_domain.applyCount;
		result.data["noteId"] = QString::fromUtf8(noteId);

		return ES_SUCCEEDED;
	}

private:
	CNoteDomain& m_domain;
	CParameterSchema m_parameterSchema;
	CParameterSchema m_resultSchema;
};


class CRecordingAuditLog: virtual public IAssistantAuditLog
{
public:
	QList<Event> events;

	virtual void LogEvent(const Event& event) override
	{
		events.append(event);
	}
};


struct CFixture
{
	CFixture()
		:readAction(domain),
		writeAction(domain)
	{
		domain.texts["n1"] = QStringLiteral("Buy milk");
		domain.revisions["n1"] = 1;
		domain.editors.insert("alice");

		registry.RegisterAction(&readAction);
		registry.RegisterAction(&writeAction);

		service.SetActionRegistry(&registry);
		service.SetAuditLog(&auditLog);
	}

	CNoteDomain domain;
	CReadNotesAction readAction;
	CWriteNoteAction writeAction;
	CAssistantActionRegistry registry;
	CRecordingAuditLog auditLog;
	CAssistantToolService service;
};


CAssistantRequestContext CreateContext(const QByteArray& userId = "alice", const QByteArray& tenantId = s_tenantId)
{
	return CAssistantRequestContext(userId, tenantId);
}


QByteArray Prepare(CFixture& fixture, const CAssistantRequestContext& context, const QString& text = QStringLiteral("Buy bread"))
{
	const CAssistantToolService::CallResult result = fixture.service.CallTool(context, "notes_write", QJsonObject({{"noteId", "n1"}, {"text", text}}));

	return (result.status == CAssistantToolService::CS_OK) ? result.data.value("previewId").toString().toUtf8() : QByteArray();
}


QJsonObject Call(CFixture& fixture, const QJsonObject& message, const CAssistantRequestContext& context = CreateContext())
{
	CMcpProtocol::ServerInfo info;
	info.name = QStringLiteral("Test");
	info.version = QStringLiteral("1.0");
	info.instructions = QStringLiteral("Use the tools.");

	QJsonObject reply;
	if (!CMcpProtocol::HandleMessage(message, context, fixture.service, info, reply)){
		return QJsonObject();
	}

	return reply;
}


QJsonObject Request(const QString& method, const QJsonObject& params = QJsonObject(), const QJsonValue& id = 1)
{
	QJsonObject retVal;
	retVal["jsonrpc"] = QStringLiteral("2.0");
	retVal["id"] = id;
	retVal["method"] = method;
	if (!params.isEmpty()){
		retVal["params"] = params;
	}

	return retVal;
}


} // namespace


void CAssistantMcpTest::testTools_OnePerActionAndApplyDiscard()
{
	CFixture fixture;
	const QList<CAssistantToolService::Tool> tools = fixture.service.GetTools();

	QStringList names;
	for (const CAssistantToolService::Tool& tool: tools){
		names << tool.name;
		QCOMPARE(tool.inputSchema.value("type").toString(), QStringLiteral("object"));
	}

	QCOMPARE(names, QStringList({"notes_read", "notes_write", "assistant_applyChange", "assistant_discardChange"}));
	QVERIFY(!tools[0].isChanging);
	QVERIFY(tools[1].isChanging);
	QVERIFY(tools[1].description.contains("assistant_applyChange"));
	QCOMPARE(tools[2].inputSchema.value("required").toArray(), QJsonArray({"previewId"}));
}


void CAssistantMcpTest::testCall_ReadActionExecutes()
{
	CFixture fixture;
	const CAssistantToolService::CallResult result = fixture.service.CallTool(CreateContext(), "notes_read", QJsonObject({{"noteId", "n1"}}));

	QCOMPARE(result.status, CAssistantToolService::CS_OK);
	QCOMPARE(result.data.value("text").toString(), QStringLiteral("Buy milk"));

	const CAssistantToolService::CallResult failed = fixture.service.CallTool(CreateContext(), "notes_read", QJsonObject({{"noteId", "n9"}}));
	QCOMPARE(failed.status, CAssistantToolService::CS_FAILED);
	QCOMPARE(failed.text, QStringLiteral("No such note"));
}


void CAssistantMcpTest::testCall_RefusesUnknownInvalidAndDenied()
{
	CFixture fixture;

	QCOMPARE(fixture.service.CallTool(CreateContext(), "notes.read", QJsonObject({{"noteId", "n1"}})).status, CAssistantToolService::CS_UNKNOWN_TOOL);
	QCOMPARE(fixture.service.CallTool(CreateContext(), "notes_read", QJsonObject({{"other", "x"}})).status, CAssistantToolService::CS_INVALID_PARAMETERS);
	QCOMPARE(fixture.service.CallTool(CreateContext("alice", "tenant-b"), "notes_read", QJsonObject({{"noteId", "n1"}})).status, CAssistantToolService::CS_ACCESS_DENIED);
	QCOMPARE(fixture.service.CallTool(CAssistantRequestContext(), "notes_read", QJsonObject({{"noteId", "n1"}})).status, CAssistantToolService::CS_ACCESS_DENIED);

	// A user without the right to change gets no preview
	QCOMPARE(fixture.service.CallTool(CreateContext("bob"), "notes_write", QJsonObject({{"noteId", "n1"}, {"text", "x"}})).status, CAssistantToolService::CS_ACCESS_DENIED);
}


void CAssistantMcpTest::testChange_OnlyPrepared()
{
	CFixture fixture;
	const CAssistantToolService::CallResult result = fixture.service.CallTool(CreateContext(), "notes_write", QJsonObject({{"noteId", "n1"}, {"text", "Buy bread"}}));

	QCOMPARE(result.status, CAssistantToolService::CS_OK);
	QVERIFY(!result.data.value("previewId").toString().isEmpty());
	QCOMPARE(result.data.value("applied").toBool(), false);
	QCOMPARE(result.data.value("changes").toArray().first().toObject().value("newValue").toString(), QStringLiteral("Buy bread"));
	QVERIFY(result.text.contains("not applied"));

	QCOMPARE(fixture.domain.texts.value("n1"), QStringLiteral("Buy milk"));
	QCOMPARE(fixture.domain.applyCount, 0);
}


void CAssistantMcpTest::testChange_AppliedOnceByThePreparingUser()
{
	CFixture fixture;
	fixture.domain.editors.insert("bob");
	const QByteArray previewId = Prepare(fixture, CreateContext());
	QVERIFY(!previewId.isEmpty());

	const QJsonObject arguments({{"previewId", QString::fromUtf8(previewId)}});

	// Another user, or the same user in another organization, cannot apply it
	QCOMPARE(fixture.service.CallTool(CreateContext("bob"), "assistant_applyChange", arguments).status, CAssistantToolService::CS_PREVIEW_NOT_FOUND);
	QCOMPARE(fixture.service.CallTool(CreateContext("alice", "tenant-b"), "assistant_applyChange", arguments).status, CAssistantToolService::CS_PREVIEW_NOT_FOUND);
	QCOMPARE(fixture.domain.applyCount, 0);

	const CAssistantToolService::CallResult applied = fixture.service.CallTool(CreateContext(), "assistant_applyChange", arguments);
	QCOMPARE(applied.status, CAssistantToolService::CS_OK);
	QCOMPARE(applied.data.value("noteId").toString(), QStringLiteral("n1"));
	QCOMPARE(fixture.domain.texts.value("n1"), QStringLiteral("Buy bread"));

	const CAssistantToolService::CallResult again = fixture.service.CallTool(CreateContext(), "assistant_applyChange", arguments);
	QCOMPARE(again.status, CAssistantToolService::CS_PREVIEW_ALREADY_APPLIED);
	QCOMPARE(fixture.domain.applyCount, 1);

	const int auditEventCount = fixture.auditLog.events.size();
	QCOMPARE(fixture.service.CallTool(CreateContext(), "assistant_applyChange", QJsonObject({{"previewId", "unknown"}})).status, CAssistantToolService::CS_INVALID_PARAMETERS);
	QCOMPARE(fixture.service.CallTool(CreateContext(), "assistant_applyChange", QJsonObject({{"previewId", "bad\npreview\nid"}})).status, CAssistantToolService::CS_INVALID_PARAMETERS);
	QCOMPARE(fixture.service.CallTool(CreateContext(), "assistant_applyChange", QJsonObject()).status, CAssistantToolService::CS_INVALID_PARAMETERS);
	QCOMPARE(fixture.auditLog.events.size(), auditEventCount);
	QCOMPARE(fixture.service.CallTool(CreateContext(), "assistant_applyChange", QJsonObject({{"previewId", "00000000-0000-0000-0000-000000000001"}})).status, CAssistantToolService::CS_PREVIEW_NOT_FOUND);
}


void CAssistantMcpTest::testChange_StaleAfterDataChanged()
{
	CFixture fixture;
	const QByteArray previewId = Prepare(fixture, CreateContext());

	// Changed by someone else between preview and confirmation
	fixture.domain.texts["n1"] = QStringLiteral("Buy eggs");
	++fixture.domain.revisions["n1"];

	const CAssistantToolService::CallResult result = fixture.service.CallTool(CreateContext(), "assistant_applyChange", QJsonObject({{"previewId", QString::fromUtf8(previewId)}}));
	QCOMPARE(result.status, CAssistantToolService::CS_STALE);
	QCOMPARE(fixture.domain.texts.value("n1"), QStringLiteral("Buy eggs"));

	// The right to change is checked again when the change is applied
	const QByteArray secondPreviewId = Prepare(fixture, CreateContext());
	fixture.domain.editors.remove("alice");
	QCOMPARE(fixture.service.CallTool(CreateContext(), "assistant_applyChange", QJsonObject({{"previewId", QString::fromUtf8(secondPreviewId)}})).status, CAssistantToolService::CS_ACCESS_DENIED);
	QCOMPARE(fixture.domain.applyCount, 0);
}


void CAssistantMcpTest::testChange_Discarded()
{
	CFixture fixture;
	const QByteArray previewId = Prepare(fixture, CreateContext());
	const QJsonObject arguments({{"previewId", QString::fromUtf8(previewId)}});

	QCOMPARE(fixture.service.CallTool(CreateContext("bob"), "assistant_discardChange", arguments).status, CAssistantToolService::CS_PREVIEW_NOT_FOUND);
	QCOMPARE(fixture.service.CallTool(CreateContext(), "assistant_discardChange", arguments).status, CAssistantToolService::CS_OK);
	QCOMPARE(fixture.service.CallTool(CreateContext(), "assistant_applyChange", arguments).status, CAssistantToolService::CS_PREVIEW_REJECTED);
	QCOMPARE(fixture.domain.applyCount, 0);
}


void CAssistantMcpTest::testAudit_NoValues()
{
	CFixture fixture;
	const QByteArray previewId = Prepare(fixture, CreateContext(), QStringLiteral("secret text"));
	fixture.service.CallTool(CreateContext(), "assistant_applyChange", QJsonObject({{"previewId", QString::fromUtf8(previewId)}}));

	QVERIFY(fixture.auditLog.events.size() >= 2);
	for (const IAssistantAuditLog::Event& event: fixture.auditLog.events){
		QCOMPARE(event.userId, QByteArray("alice"));
		QCOMPARE(event.tenantId, s_tenantId);
		QVERIFY(!event.outcome.contains("secret"));
		QVERIFY(!event.actionId.contains("secret"));
	}

	QCOMPARE(fixture.auditLog.events.last().type, IAssistantAuditLog::ET_PREVIEW_CONFIRMED);
	QCOMPARE(fixture.auditLog.events.last().previewId, previewId);
}


void CAssistantMcpTest::testProtocol_Initialize()
{
	CFixture fixture;

	const QJsonObject reply = Call(fixture, Request("initialize", QJsonObject({{"protocolVersion", "2025-06-18"}, {"capabilities", QJsonObject()}})));
	const QJsonObject result = reply.value("result").toObject();
	QCOMPARE(reply.value("id").toInt(), 1);
	QCOMPARE(result.value("protocolVersion").toString(), QStringLiteral("2025-06-18"));
	QVERIFY(result.value("capabilities").toObject().contains("tools"));
	QCOMPARE(result.value("serverInfo").toObject().value("name").toString(), QStringLiteral("Test"));
	QCOMPARE(result.value("instructions").toString(), QStringLiteral("Use the tools."));

	// An unknown version gets the newest one of the server
	const QJsonObject other = Call(fixture, Request("initialize", QJsonObject({{"protocolVersion", "2024-01-01"}})));
	QCOMPARE(other.value("result").toObject().value("protocolVersion").toString(), CMcpProtocol::GetSupportedVersions().first());

	QCOMPARE(Call(fixture, Request("ping", QJsonObject(), "p")).value("result").toObject(), QJsonObject());
	QCOMPARE(Call(fixture, Request("ping", QJsonObject(), "p")).value("id").toString(), QStringLiteral("p"));
}


void CAssistantMcpTest::testProtocol_ListAndCallTools()
{
	CFixture fixture;

	const QJsonArray tools = Call(fixture, Request("tools/list")).value("result").toObject().value("tools").toArray();
	QCOMPARE(tools.size(), 4);
	QCOMPARE(tools[0].toObject().value("name").toString(), QStringLiteral("notes_read"));
	QCOMPARE(tools[0].toObject().value("annotations").toObject().value("readOnlyHint").toBool(), true);
	QCOMPARE(tools[1].toObject().value("annotations").toObject().value("readOnlyHint").toBool(), false);
	QVERIFY(tools[1].toObject().value("inputSchema").toObject().value("properties").toObject().contains("text"));

	const QJsonObject call = Call(fixture, Request("tools/call", QJsonObject({{"name", "notes_read"}, {"arguments", QJsonObject({{"noteId", "n1"}})}})));
	const QJsonObject result = call.value("result").toObject();
	QCOMPARE(result.value("isError").toBool(), false);
	QCOMPARE(result.value("structuredContent").toObject().value("status").toString(), QStringLiteral("ok"));
	QCOMPARE(result.value("structuredContent").toObject().value("result").toObject().value("text").toString(), QStringLiteral("Buy milk"));
	const QJsonObject content = result.value("content").toArray().first().toObject();
	QCOMPARE(content.value("type").toString(), QStringLiteral("text"));
	QCOMPARE(QJsonDocument::fromJson(content.value("text").toString().toUtf8()).object(), result.value("structuredContent").toObject());

	// A failing tool is a result the agent can read, not an error of the protocol
	const QJsonObject denied = Call(fixture, Request("tools/call", QJsonObject({{"name", "notes_write"}, {"arguments", QJsonObject({{"noteId", "n1"}, {"text", "x"}})}})), CreateContext("bob"));
	QCOMPARE(denied.value("result").toObject().value("isError").toBool(), true);
	QCOMPARE(denied.value("result").toObject().value("structuredContent").toObject().value("status").toString(), QStringLiteral("accessDenied"));

	const QJsonObject unknown = Call(fixture, Request("tools/call", QJsonObject({{"name", "nothing"}})));
	QCOMPARE(unknown.value("error").toObject().value("code").toInt(), int(CMcpProtocol::EC_INVALID_PARAMS));
}


void CAssistantMcpTest::testProtocol_InvalidMessages()
{
	CFixture fixture;

	QCOMPARE(Call(fixture, Request("resources/list")).value("error").toObject().value("code").toInt(), int(CMcpProtocol::EC_METHOD_NOT_FOUND));

	QJsonObject notification = Request("notifications/initialized");
	notification.remove("id");
	CMcpProtocol::ServerInfo info;
	QJsonObject reply;
	QVERIFY(!CMcpProtocol::HandleMessage(notification, CreateContext(), fixture.service, info, reply));

	QJsonObject noVersion = Request("ping");
	noVersion.remove("jsonrpc");
	QCOMPARE(Call(fixture, noVersion).value("error").toObject().value("code").toInt(), int(CMcpProtocol::EC_INVALID_REQUEST));

	QVERIFY(CMcpProtocol::HandleMessage(QJsonArray({Request("ping")}), CreateContext(), fixture.service, info, reply));
	QCOMPARE(reply.value("error").toObject().value("code").toInt(), int(CMcpProtocol::EC_INVALID_REQUEST));

	QJsonObject badParams = Request("tools/call");
	badParams["params"] = QJsonArray();
	QCOMPARE(Call(fixture, badParams).value("error").toObject().value("code").toInt(), int(CMcpProtocol::EC_INVALID_PARAMS));

	QCOMPARE(Call(fixture, Request("tools/call", QJsonObject({{"name", "notes_read"}, {"arguments", "x"}}))).value("error").toObject().value("code").toInt(), int(CMcpProtocol::EC_INVALID_PARAMS));
	QCOMPARE(fixture.domain.applyCount, 0);
}


void CAssistantMcpTest::testServlet_AccessToken()
{
	QVERIFY(CMcpProtocol::GetAccessToken(QByteArray(), QByteArray()).isEmpty());
	QCOMPARE(CMcpProtocol::GetAccessToken(QByteArray(), "Bearer imt_pat_abc"), QByteArray("imt_pat_abc"));
	QCOMPARE(CMcpProtocol::GetAccessToken(QByteArray(), "bearer  imt_pat_abc "), QByteArray("imt_pat_abc"));
	QVERIFY(CMcpProtocol::GetAccessToken(QByteArray(), "Basic dXNlcjpwYXNz").isEmpty());
	QVERIFY(CMcpProtocol::GetAccessToken(QByteArray(), "Bearer ").isEmpty());
	QCOMPARE(CMcpProtocol::GetAccessToken("imt_pat_header", "Bearer imt_pat_abc"), QByteArray("imt_pat_header"));
}


void CAssistantMcpTest::testProtocol_ResourceMetadata()
{
	QCOMPARE(CMcpProtocol::GetResourceMetadataPath(QStringLiteral("https://prolife.example.com/ProLife/mcp")), QByteArray(".well-known/oauth-protected-resource/ProLife/mcp"));
	QCOMPARE(CMcpProtocol::GetResourceMetadataPath(QStringLiteral("https://prolife.example.com/ProLife/mcp/")), QByteArray(".well-known/oauth-protected-resource/ProLife/mcp"));
	QCOMPARE(CMcpProtocol::GetResourceMetadataPath(QStringLiteral("not a url")), QByteArray());
	QCOMPARE(CMcpProtocol::GetResourceMetadataUrl(QStringLiteral("https://prolife.example.com:8443/ProLife/mcp?x=1")), QStringLiteral("https://prolife.example.com:8443/.well-known/oauth-protected-resource/ProLife/mcp"));

	const QJsonObject metadata = CMcpProtocol::CreateResourceMetadata(QStringLiteral("https://prolife.example.com/ProLife/mcp"), {QStringLiteral("https://puma.example.com")}, QStringLiteral("ProLife"));
	QCOMPARE(metadata.value("resource").toString(), QStringLiteral("https://prolife.example.com/ProLife/mcp"));
	QCOMPARE(metadata.value("authorization_servers").toArray(), QJsonArray({"https://puma.example.com"}));
	QCOMPARE(metadata.value("bearer_methods_supported").toArray(), QJsonArray({"header"}));
	QCOMPARE(metadata.value("resource_name").toString(), QStringLiteral("ProLife"));

	QCOMPARE(CMcpProtocol::CreateAuthenticateHeader(QStringLiteral("https://prolife.example.com/ProLife/mcp"), QByteArray()),
				QByteArray("Bearer resource_metadata=\"https://prolife.example.com/.well-known/oauth-protected-resource/ProLife/mcp\""));
	QCOMPARE(CMcpProtocol::CreateAuthenticateHeader(QStringLiteral("https://prolife.example.com/ProLife/mcp"), "invalid_token"),
				QByteArray("Bearer error=\"invalid_token\", resource_metadata=\"https://prolife.example.com/.well-known/oauth-protected-resource/ProLife/mcp\""));
}


I_ADD_TEST(CAssistantMcpTest);
