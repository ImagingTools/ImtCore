// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IDocumentShareInfo.h>
#include <imtauth/IDocumentShareManager.h>
#include <imtbase/IObjectCollection.h>
#include <imtbase/IDocumentChangeGenerator.h>
#include <imtservergql/CGqlRequestHandlerCompBase.h>
#include <imtservergql/IObjectChangeChecker.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/DocumentRevision_fwd.h>


namespace imtservergql
{


class CDocumentRevisionControllerComp: public sdl::V1_0::imtbase::CDocumentRevisionGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtbase::CDocumentRevisionGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CDocumentRevisionControllerComp);
		I_ASSIGN_MULTI_0(m_collectionIdsAttrPtr, "CollectionIds", "Collection ID-s", false);
		I_ASSIGN_MULTI_0(m_revisionPermissionPathsAttrPtr, "RevisionPermissionPaths", "Permission area of the revisions of each collection, in the order of CollectionIds", false);
		I_ASSIGN_MULTI_0(m_objectCollectionsCompPtr, "ObjectCollections", "Object collections", false);
		I_ASSIGN_MULTI_0(m_documentChangeGeneratorsCompPtr, "DocumentChangeGenerators", "Document change generators", false);
		I_ASSIGN_MULTI_0(m_objectChangeCheckersCompPtr, "ObjectChangeCheckers", "Rules of changing the objects of each collection, in the order of CollectionIds", false);
		I_ASSIGN(m_tenantFilterEnabledAttrPtr, "TenantFilterEnabled", "Check that the document is in a space of the request, as the collection controllers with the tenant filter do; the system documents are always checked", false, false);
		I_ASSIGN_MULTI_0(m_documentShareManagersCompPtr, "DocumentShareManagers", "Managers of the document shares of each collection, in the order of CollectionIds; the shared documents are in a space of their recipients", false);
	I_END_COMPONENT;

protected:
	virtual bool IsCollectionSupported(const QByteArray& typeId) const;
	virtual imtbase::IObjectCollection* FindObjectCollection(const QByteArray& typeId) const;
	virtual imtbase::IDocumentChangeGenerator* FindDocumentChangeGenerator(const QByteArray& typeId) const;
	const IObjectChangeChecker* FindObjectChangeChecker(const QByteArray& collectionId) const;
	bool CheckRevisionChange(
				const ::imtgql::CGqlRequest& gqlRequest,
				const QByteArray& collectionId,
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId,
				int revision,
				QString& errorMessage) const;

	/**
		Check that the request may access the document at the given level: the document is in a space of the request, it is
		shared with it, or it is a system document, which everyone reads and only the superuser changes.
		A document the request may not even read is reported as missing.
		Without TenantFilterEnabled only the system documents are checked: no configuration opens their revisions for changes.
	*/
	bool CheckDocumentAccess(
				const ::imtgql::CGqlRequest& gqlRequest,
				const QByteArray& collectionId,
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId,
				imtauth::IDocumentShareInfo::AccessLevel accessLevel,
				QString& errorMessage) const;
	const imtauth::IDocumentShareManager* FindDocumentShareManager(const QByteArray& collectionId) const;

	// reimplemented (sdl::V1_0::imtbase::CDocumentRevisionGqlHandlerCompBase)
	virtual sdl::V1_0::imtbase::CRevisionInfoList OnGetRevisionInfoList(const sdl::V1_0::imtbase::CGetRevisionInfoListGqlRequest& getRevisionInfoListRequest, const ::imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CBackupRevisionResponse OnBackupRevision(const sdl::V1_0::imtbase::CBackupRevisionGqlRequest& backupRevisionRequest, const ::imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CRestoreRevisionResponse OnRestoreRevision(const sdl::V1_0::imtbase::CRestoreRevisionGqlRequest& restoreRevisionRequest, const ::imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CExportRevisionResponse OnExportRevision(const sdl::V1_0::imtbase::CExportRevisionGqlRequest& exportRevisionRequest, const ::imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CDeleteRevisionResponse OnDeleteRevision(const sdl::V1_0::imtbase::CDeleteRevisionGqlRequest& deleteRevisionRequest, const ::imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;

	// reimplemented (imtgql::IGqlRequestHandler)
	virtual bool IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const override;

	// reimplemented (imtservergql::CPermissibleGqlRequestHandlerComp)
	virtual bool CheckPermissions(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;

protected:
	I_MULTIATTR(QByteArray, m_collectionIdsAttrPtr);
	I_MULTIATTR(QByteArray, m_revisionPermissionPathsAttrPtr);
	I_MULTIREF(imtbase::IObjectCollection, m_objectCollectionsCompPtr);
	I_MULTIREF(imtbase::IDocumentChangeGenerator, m_documentChangeGeneratorsCompPtr);
	I_MULTIREF(IObjectChangeChecker, m_objectChangeCheckersCompPtr);
	I_ATTR(bool, m_tenantFilterEnabledAttrPtr);
	I_MULTIREF(imtauth::IDocumentShareManager, m_documentShareManagersCompPtr);
};


} // namespace imtservergql


