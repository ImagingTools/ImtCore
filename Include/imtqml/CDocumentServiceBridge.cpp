// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtqml/CDocumentServiceBridge.h>


// Qt includes
#include <QtCore/QCoreApplication>

// ACF includes
#include <idoc/IUndoManager.h>

// ImtCore includes
#include <imtdoc/imtdoc.h>


namespace imtqml
{


namespace
{


/**
	\brief Schedule \a fn on the GUI thread via the global
	\c QCoreApplication, so that callbacks from this bridge always
	fire on the GUI thread regardless of where the caller invoked
	the method from.
*/
template<class Fn>
void PostToMainThread(Fn&& fn)
{
	QCoreApplication* appPtr = QCoreApplication::instance();
	if (appPtr == nullptr){
		// In headless / unit-test scenarios fall back to a direct call
		// so that the contract "callback fires exactly once" still
		// holds.
		fn();
		return;
	}
	QMetaObject::invokeMethod(appPtr, std::forward<Fn>(fn), Qt::QueuedConnection);
}


IDocumentServiceBridge::OperationStatus MapStatus(imtdoc::IDocumentService::OperationStatus status)
{
	switch (status){
		case imtdoc::IDocumentService::OS_OK:
			return IDocumentServiceBridge::OS_OK;
		case imtdoc::IDocumentService::OS_INVALID_WORKSPACE_ID:
			return IDocumentServiceBridge::OS_INVALID_USER_ID;
		case imtdoc::IDocumentService::OS_INVALID_DOCUMENT_ID:
			return IDocumentServiceBridge::OS_INVALID_DOCUMENT_ID;
		case imtdoc::IDocumentService::OS_INVALID_DOCUMENT_DATA:
			return IDocumentServiceBridge::OS_INVALID_DOCUMENT_DATA;
		case imtdoc::IDocumentService::OS_FAILED:
		default:
			return IDocumentServiceBridge::OS_FAILED;
	}
}


QString StatusToErrorMessage(imtdoc::IDocumentService::OperationStatus status)
{
	switch (status){
		case imtdoc::IDocumentService::OS_OK:
			return QString();
		case imtdoc::IDocumentService::OS_INVALID_WORKSPACE_ID:
			return QStringLiteral("Invalid user id");
		case imtdoc::IDocumentService::OS_INVALID_DOCUMENT_ID:
			return QStringLiteral("Invalid document id");
		case imtdoc::IDocumentService::OS_INVALID_DOCUMENT_DATA:
			return QStringLiteral("Invalid document data");
		case imtdoc::IDocumentService::OS_FAILED:
		default:
			return QStringLiteral("Operation failed");
	}
}


const QString c_noManagerError = QStringLiteral(
		"CDocumentServiceBridge: no IDocumentService wired (DocumentService attribute is not set)");


} // anonymous namespace


CDocumentServiceBridge* CDocumentServiceBridge::s_instancePtr = nullptr;


CDocumentServiceBridge::~CDocumentServiceBridge()
{
	if (s_instancePtr == this){
		s_instancePtr = nullptr;
	}
}


CDocumentServiceBridge* CDocumentServiceBridge::Instance()
{
	return s_instancePtr;
}


// reimplemented (icomp::CComponentBase)

void CDocumentServiceBridge::OnComponentCreated()
{
	BaseClass::OnComponentCreated();
	s_instancePtr = this;
}


// reimplemented (IDocumentServiceBridge)

void CDocumentServiceBridge::GetOpenedDocumentList(
		const QString& /*collectionId*/,
		DocumentListCallback callback)
{
	if (!callback){
		return;
	}
	imtdoc::IDocumentService* mgrPtr = m_documentManagerCompPtr.GetPtr();
	if (mgrPtr == nullptr){
		PostToMainThread([cb = std::move(callback)]() mutable {
				cb({}, c_noManagerError);
			});
		return;
	}
	imtdoc::IDocumentService::DocumentList list = mgrPtr->GetOpenedDocumentList(QByteArray());
	QList<OpenedDocumentInfo> result;
	result.reserve(list.size());
	for (const auto& item: list){
		OpenedDocumentInfo info;
		info.documentId = QString::fromUtf8(item.documentId);
		info.typeId = QString::fromUtf8(item.typeId);
		info.name = item.name;
		info.objectId = imtdoc::SourceRefToObjectId(item.documentSourceRef);
		info.hasNameProvider = item.hasNameProvider;
		info.isReadOnly = item.isReadOnly;
		result.append(info);
	}
	PostToMainThread([cb = std::move(callback), result = std::move(result)]() mutable {
			cb(result, QString());
		});
}


void CDocumentServiceBridge::OpenDocument(
		const QString& /*collectionId*/,
		const QString& typeId,
		const QString& documentId,
		DocumentCallback callback)
{
	if (!callback){
		return;
	}
	imtdoc::IDocumentService* mgrPtr = m_documentManagerCompPtr.GetPtr();
	if (mgrPtr == nullptr){
		PostToMainThread([cb = std::move(callback)]() mutable {
				cb(OpenedDocumentInfo{}, c_noManagerError);
			});
		return;
	}
	imtdoc::IDocumentService::TaskParams params;
	params.workspaceId = QByteArray();
	params.documentSourceRef = imtdoc::ObjectIdToSourceRef(documentId.toUtf8());
	const QByteArray taskId = mgrPtr->BeginDocumentTask(imtdoc::IDocumentService::TT_OPEN, params);
	const imtdoc::IDocumentService::TaskResult result = mgrPtr->WaitForTaskFinished(taskId);
	if (result.status != imtdoc::IDocumentService::OS_OK || result.documentId.isEmpty()){
		QString message = result.errorMessage;
		if (message.isEmpty()){
			message = QStringLiteral("Failed to open document");
		}
		PostToMainThread([cb = std::move(callback), message = std::move(message)]() mutable {
				cb(OpenedDocumentInfo{}, message);
			});
		return;
	}
	OpenedDocumentInfo info;
	info.documentId = QString::fromUtf8(result.documentId);
	info.typeId = typeId;
	info.objectId = documentId;
	const imtdoc::IDocumentService::DocumentList documentList = mgrPtr->GetOpenedDocumentList(QByteArray());
	bool isDocumentFound = false;
	for (const auto& item: documentList){
		if (item.documentId == result.documentId){
			info.typeId = QString::fromUtf8(item.typeId);
			info.objectId = QString::fromUtf8(imtdoc::SourceRefToObjectId(item.documentSourceRef));
			info.name = item.name;
			info.hasNameProvider = item.hasNameProvider;
			info.isReadOnly = item.isReadOnly;
			isDocumentFound = true;
			break;
		}
	}
	if (!isDocumentFound){
		QString name;
		if (mgrPtr->GetDocumentName(QByteArray(), result.documentId, name) == imtdoc::IDocumentService::OS_OK){
			info.name = name;
		}
	}
	PostToMainThread([cb = std::move(callback), info = std::move(info)]() mutable {
			cb(info, QString());
		});
}


void CDocumentServiceBridge::CreateDocument(
		const QString& /*collectionId*/,
		const QString& typeId,
		DocumentCallback callback)
{
	if (!callback){
		return;
	}
	imtdoc::IDocumentService* mgrPtr = m_documentManagerCompPtr.GetPtr();
	if (mgrPtr == nullptr){
		PostToMainThread([cb = std::move(callback)]() mutable {
				cb(OpenedDocumentInfo{}, c_noManagerError);
			});
		return;
	}
	imtdoc::IDocumentService::TaskParams params;
	params.workspaceId = QByteArray();
	params.documentTypeId = typeId.toUtf8();
	const QByteArray taskId = mgrPtr->BeginDocumentTask(imtdoc::IDocumentService::TT_NEW, params);
	const imtdoc::IDocumentService::TaskResult result = mgrPtr->WaitForTaskFinished(taskId);
	if (result.status != imtdoc::IDocumentService::OS_OK || result.documentId.isEmpty()){
		QString message = result.errorMessage;
		if (message.isEmpty()){
			message = QStringLiteral("Failed to create document");
		}
		PostToMainThread([cb = std::move(callback), message = std::move(message)]() mutable {
				cb(OpenedDocumentInfo{}, message);
			});
		return;
	}
	OpenedDocumentInfo info;
	info.documentId = QString::fromUtf8(result.documentId);
	info.typeId = typeId;
	QString name;
	if (mgrPtr->GetDocumentName(QByteArray(), result.documentId, name) == imtdoc::IDocumentService::OS_OK){
		info.name = name;
	}
	PostToMainThread([cb = std::move(callback), info = std::move(info)]() mutable {
			cb(info, QString());
		});
}


void CDocumentServiceBridge::SaveDocument(
		const QString& /*collectionId*/,
		const QString& documentId,
		const QString& documentName,
		StatusCallback callback)
{
	if (!callback){
		return;
	}
	imtdoc::IDocumentService* mgrPtr = m_documentManagerCompPtr.GetPtr();
	if (mgrPtr == nullptr){
		PostToMainThread([cb = std::move(callback)]() mutable {
				cb(OS_FAILED, c_noManagerError);
			});
		return;
	}
	imtdoc::IDocumentService::TaskParams params;
	params.workspaceId = QByteArray();
	params.documentId = documentId.toUtf8();
	params.documentName = documentName;
	const QByteArray taskId = mgrPtr->BeginDocumentTask(imtdoc::IDocumentService::TT_SAVE, params);
	const imtdoc::IDocumentService::TaskResult result = mgrPtr->WaitForTaskFinished(taskId);
	const auto mapped = MapStatus(result.status);
	QString message = result.errorMessage;
	if (message.isEmpty() && result.status != imtdoc::IDocumentService::OS_OK){
		message = StatusToErrorMessage(result.status);
	}
	PostToMainThread([cb = std::move(callback), mapped, message = std::move(message)]() mutable {
			cb(mapped, message);
		});
}


void CDocumentServiceBridge::CloseDocument(
		const QString& /*collectionId*/,
		const QString& documentId,
		VoidCallback callback)
{
	if (!callback){
		return;
	}
	imtdoc::IDocumentService* mgrPtr = m_documentManagerCompPtr.GetPtr();
	if (mgrPtr == nullptr){
		PostToMainThread([cb = std::move(callback)]() mutable {
				cb(c_noManagerError);
			});
		return;
	}
	imtdoc::IDocumentService::TaskParams params;
	params.workspaceId = QByteArray();
	params.documentId = documentId.toUtf8();
	const QByteArray taskId = mgrPtr->BeginDocumentTask(imtdoc::IDocumentService::TT_CLOSE, params);
	const imtdoc::IDocumentService::TaskResult result = mgrPtr->WaitForTaskFinished(taskId);
	QString message;
	if (result.status != imtdoc::IDocumentService::OS_OK){
		message = result.errorMessage;
		if (message.isEmpty()){
			message = StatusToErrorMessage(result.status);
		}
	}
	PostToMainThread([cb = std::move(callback), message = std::move(message)]() mutable {
			cb(message);
		});
}


namespace
{


/**
	\brief Resolve the IUndoManager attached to a given document.
	Returns \c nullptr and an error message in \a errorMessage on
	failure. When \a isChangeRequired is \c true, read-only documents
	are rejected.
*/
idoc::IUndoManager* ResolveUndoManager(
		imtdoc::IDocumentService* mgrPtr,
		const QString& documentId,
		QString& errorMessage,
		bool isChangeRequired = true)
{
	if (mgrPtr == nullptr){
		errorMessage = c_noManagerError;
		return nullptr;
	}
	if (isChangeRequired){
		const QByteArray documentIdUtf8 = documentId.toUtf8();
		const imtdoc::IDocumentService::DocumentList list = mgrPtr->GetOpenedDocumentList(QByteArray());
		for (const auto& item: list){
			if (item.documentId == documentIdUtf8 && item.isReadOnly){
				errorMessage = QStringLiteral("Document is read-only");
				return nullptr;
			}
		}
	}
	idoc::IUndoManager* undoManagerPtr = nullptr;
	const auto status = mgrPtr->GetDocumentUndoManager(
			QByteArray(), documentId.toUtf8(), undoManagerPtr);
	if (status != imtdoc::IDocumentService::OS_OK || undoManagerPtr == nullptr){
		errorMessage = StatusToErrorMessage(status);
		if (errorMessage.isEmpty()){
			errorMessage = QStringLiteral("Undo manager is not available");
		}
		return nullptr;
	}
	return undoManagerPtr;
}


} // anonymous namespace


void CDocumentServiceBridge::DoUndo(
		const QString& /*collectionId*/,
		const QString& documentId,
		int steps,
		VoidCallback callback)
{
	if (!callback){
		return;
	}
	QString errorMessage;
	idoc::IUndoManager* undoManagerPtr = ResolveUndoManager(
			m_documentManagerCompPtr.GetPtr(), documentId, errorMessage);
	if (undoManagerPtr == nullptr){
		PostToMainThread([cb = std::move(callback), errorMessage]() mutable {
				cb(errorMessage);
			});
		return;
	}
	const bool ok = undoManagerPtr->DoUndo(steps);
	QString message;
	if (!ok){
		message = QStringLiteral("Undo failed");
	}
	PostToMainThread([cb = std::move(callback), message = std::move(message)]() mutable {
			cb(message);
		});
}


void CDocumentServiceBridge::DoRedo(
		const QString& /*collectionId*/,
		const QString& documentId,
		int steps,
		VoidCallback callback)
{
	if (!callback){
		return;
	}
	QString errorMessage;
	idoc::IUndoManager* undoManagerPtr = ResolveUndoManager(
			m_documentManagerCompPtr.GetPtr(), documentId, errorMessage);
	if (undoManagerPtr == nullptr){
		PostToMainThread([cb = std::move(callback), errorMessage]() mutable {
				cb(errorMessage);
			});
		return;
	}
	const bool ok = undoManagerPtr->DoRedo(steps);
	QString message;
	if (!ok){
		message = QStringLiteral("Redo failed");
	}
	PostToMainThread([cb = std::move(callback), message = std::move(message)]() mutable {
			cb(message);
		});
}


void CDocumentServiceBridge::ResetUndo(
		const QString& /*collectionId*/,
		const QString& documentId,
		VoidCallback callback)
{
	if (!callback){
		return;
	}
	QString errorMessage;
	idoc::IUndoManager* undoManagerPtr = ResolveUndoManager(
			m_documentManagerCompPtr.GetPtr(), documentId, errorMessage);
	if (undoManagerPtr == nullptr){
		PostToMainThread([cb = std::move(callback), errorMessage]() mutable {
				cb(errorMessage);
			});
		return;
	}
	undoManagerPtr->ResetUndo();
	PostToMainThread([cb = std::move(callback)]() mutable {
			cb(QString());
		});
}


void CDocumentServiceBridge::GetUndoInfo(
		const QString& /*collectionId*/,
		const QString& documentId,
		UndoInfoCallback callback)
{
	if (!callback){
		return;
	}
	QString errorMessage;
	idoc::IUndoManager* undoManagerPtr = ResolveUndoManager(
			m_documentManagerCompPtr.GetPtr(), documentId, errorMessage, false);
	if (undoManagerPtr == nullptr){
		PostToMainThread([cb = std::move(callback), errorMessage]() mutable {
				cb(0, 0, false, errorMessage);
			});
		return;
	}
	const int undoSteps = undoManagerPtr->GetAvailableUndoSteps();
	const int redoSteps = undoManagerPtr->GetAvailableRedoSteps();
	const bool isDirty = undoSteps > 0;
	PostToMainThread([cb = std::move(callback), undoSteps, redoSteps, isDirty]() mutable {
			cb(undoSteps, redoSteps, isDirty, QString());
		});
}


} // namespace imtqml
