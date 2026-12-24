// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <idoc/IDocumentManager.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtbase/IOperationContext.h>
#include <imtbase/IDocumentChangeGenerator.h>
#include <imtdoc/IDocumentService.h>
#include <imtauth/IUserActionManager.h>
#include <imtauth/IDocumentShareManager.h>
#include <imtservergql/IDocumentAccessChecker.h>
#include <imtbasesdl/SDL/1.0/CPP/CollectionDocumentService_fwd.h>
#include <imtbasesdl/SDL/1.0/CPP/UndoManager_fwd.h>


namespace imtservergql
{


namespace CDM = sdl::V1_0::imtbase;


class CCollectionDocumentServiceControllerComp: public sdl::V1_0::imtbase::CCollectionDocumentServiceGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtbase::CCollectionDocumentServiceGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CCollectionDocumentServiceControllerComp)
		I_ASSIGN(m_documentManagerCompPtr, "CollectionDocumentService", "Collection-related document manager", true, "CollectionDocumentService");
		I_ASSIGN(m_documentChangeGeneratorCompPtr, "DocumentChangeGenerator", "Change generator producing the document history entries on save", false, "DocumentChangeGenerator");
		I_ASSIGN(m_collectionIdAttrPtr, "CollectionId", "ID of the underlaying document collection", true, "");
		I_ASSIGN(m_userActionManagerCompPtr, "UserActionManager", "Records the save of a document as a user action", false, "UserActionManager");
		I_ASSIGN(m_objectCollectionCompPtr, "ObjectCollection", "Document collection: opening and saving a document require the organization to have access to it; if not set, both are refused", true, "ObjectCollection");
		I_ASSIGN(m_isOrganizationCheckedAttrPtr, "IsOrganizationChecked", "The organization of the request must have access to the document; switched off only if the documents belong to persons and their handler checks who may see and change them", true, true);
		I_ASSIGN(m_documentShareManagerCompPtr, "DocumentShareManager", "Document shares; if set, a share grants access only while the organizations are related", false, "DocumentShareManager");
		I_ASSIGN(m_documentAccessCheckerCompPtr, "DocumentAccessChecker", "Tells who may open and save a document; if set, it decides instead of the organization", false, "DocumentAccessChecker");
	I_END_COMPONENT

protected:
	virtual sdl::V1_0::imtbase::CDocumentList OnGetOpenedDocumentList(
				const sdl::V1_0::imtbase::CGetOpenedDocumentListGqlRequest& getOpenedDocumentListRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CDocumentInfo OnCreateNewDocument(
				const sdl::V1_0::imtbase::CCreateNewDocumentGqlRequest& createNewDocumentRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CDocumentInfo OnOpenDocument(
				const sdl::V1_0::imtbase::COpenDocumentGqlRequest& openDocumentRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CDocumentInfo OnGetDocumentName(
				const sdl::V1_0::imtbase::CGetDocumentNameGqlRequest& getDocumentNameRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CDocumentOperationStatus OnSetDocumentName(
				const sdl::V1_0::imtbase::CSetDocumentNameGqlRequest& setDocumentNameRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CDocumentOperationStatus OnSaveDocument(
				const sdl::V1_0::imtbase::CSaveDocumentGqlRequest& saveDocumentRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CDocumentOperationStatus OnCloseDocument(
				const sdl::V1_0::imtbase::CCloseDocumentGqlRequest& closeDocumentRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CUndoInfo OnGetUndoInfo(
				const sdl::V1_0::imtbase::CGetUndoInfoGqlRequest& getUndoInfoRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CUndoStatus OnDoUndo(
				const sdl::V1_0::imtbase::CDoUndoGqlRequest& doUndoRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CUndoStatus OnDoRedo(
				const sdl::V1_0::imtbase::CDoRedoGqlRequest& doRedoRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CUndoStatus OnResetUndo(
				const sdl::V1_0::imtbase::CResetUndoGqlRequest& resetUndoRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	// reimplemented (::imtservergql::CPermissibleGqlRequestHandlerComp)
	bool IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const override;

	QByteArray GetWorkspaceId(const ::imtgql::CGqlRequest& gqlRequest) const;
	/**
		Get the ID of the collection element an open document instance is bound to.
		Returns an empty ID for documents which were never saved before.
	*/
	QByteArray GetCollectionObjectId(const QByteArray& workspaceId, const QByteArray& documentId) const;

	/**
		Check whether the document instance is open in the given workspace.
	*/
	bool IsDocumentOpened(const QByteArray& workspaceId, const QByteArray& documentId) const;

	/**
		Check whether an open document instance can only be closed (e.g.\ it was opened from an object revision).
	*/
	bool IsDocumentReadOnly(const QByteArray& workspaceId, const QByteArray& documentId) const;

	/**
		Check that the organization of the request may access the collection object with at least the given level.
		Without the collection every access is refused. DocumentAccessChecker decides instead of the organization if it is set.
		Without it nothing is checked if IsOrganizationChecked is off.
	*/
	virtual bool CheckObjectAccess(
				const ::imtgql::CGqlRequest& gqlRequest,
				const QByteArray& objectId,
				imtauth::IDocumentShareInfo::AccessLevel accessLevel,
				QString& errorMessage) const;

private:
	int GetObjectFactoryIndex(const QByteArray& typeId) const;
	/**
		Fill the changes collection of \a operationContext with the differences produced by saving
		the given document instance, so that the collection can store them as history.
	*/
	void GenerateDocumentChanges(
				const QByteArray& workspaceId,
				const QByteArray& documentId,
				imtbase::IOperationContext& operationContext) const;
	QString GetObjectTypeName(const QByteArray& typeId) const;
	void CreateUserActionLog(
				const QByteArray& workspaceId,
				const QByteArray& documentId,
				const QByteArray& actionTypeId,
				const QString& documentName,
				const ::imtgql::CGqlRequest& gqlRequest) const;

private:
	I_REF(imtdoc::IDocumentService, m_documentManagerCompPtr);
	I_REF(imtbase::IDocumentChangeGenerator, m_documentChangeGeneratorCompPtr);
	I_ATTR(QByteArray, m_collectionIdAttrPtr);
	I_REF(imtauth::IUserActionManager, m_userActionManagerCompPtr);
	I_REF(imtbase::IObjectCollection, m_objectCollectionCompPtr);
	I_REF(imtauth::IDocumentShareManager, m_documentShareManagerCompPtr);
	I_ATTR(bool, m_isOrganizationCheckedAttrPtr);
	I_REF(IDocumentAccessChecker, m_documentAccessCheckerCompPtr);
};


} // namespace imtservergql

