// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

#include <memory>


// ACF includes
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtbase/ISearchController.h>
#include <imtbase/IObjectCollection.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtbase/IOperationContext.h>
#include <imtbase/IDocumentChangeGenerator.h>
#include <imtbase/IOperationContextController.h>
#include <imtbase/IUpdateRevisionBase.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtservergql/CPermissibleGqlRequestHandlerComp.h>
#include <imtservergql/IObjectChangeChecker.h>
#include <imtgql/IGqlRequestExtractor.h>
#include <imtbase/IComplexCollectionFilter.h>
#include <imtbase/CMimeType.h>
#include <imtcol/ICollectionHeadersProvider.h>
#include <imtserverapp/CParamSetRepresentationController.h>
#include <imtserverapp/CComplexCollectionFilterRepresentationController.h>
#include <imtserverapp/CDocumentFilterRepresentationController.h>
#include <imtserverapp/CObjectIdFilterRepresentationController.h>
#include <imtcol/CDocumentCollectionFilter.h>
#include <imtcol/CObjectIdFilter.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtauth/IUserActionManager.h>
#include <imtauth/CTenantFilterParam.h>
#include <imtauth/IContractDocumentJournal.h>
#include <imtauth/IDocumentShareManager.h>
#include <imtauth/IDocumentTenantTransfer.h>
#include <imtauthgql/ISpaceAccessProvider.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ImtCollection_fwd.h>


#undef GetObject


namespace imtservergql
{


class CObjectCollectionControllerAttrCompBase:
			virtual public imtgql::IGqlRequestExtractor,
			virtual public imtbase::ISearchController,
			public sdl::V1_0::imtbase::CImtCollectionGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtbase::CImtCollectionGqlHandlerCompBase BaseClass;

	I_BEGIN_BASE_COMPONENT(CObjectCollectionControllerAttrCompBase)
		I_REGISTER_INTERFACE(imtgql::IGqlRequestExtractor)
		I_REGISTER_INTERFACE(imtbase::ISearchController)
		I_ASSIGN(m_collectionIdAttrPtr, "CollectionId", "Collection-ID", true, "");
		I_ASSIGN(m_collectionNameAttrPtr, "CollectionName", "Collection Name", true, "");
		I_ASSIGN(m_documentShareManagerCompPtr, "DocumentShareManager", "Manager of the document shares; if set, documents of the collection can be shared with related organizations", false, "DocumentShareManager");
		I_ASSIGN(m_contractDocumentJournalCompPtr, "ContractDocumentJournal", "Journal of the contracts told what is done to the shared documents", false, "ContractDocumentJournal");
		I_ASSIGN(m_documentTenantTransferCompPtr, "DocumentTenantTransfer", "Moves the documents of the collection to another space; if set, documents can be transferred", false, "DocumentTenantTransfer");
		I_ASSIGN(m_spaceAccessProviderCompPtr, "SpaceAccessProvider", "Access of the user to the spaces the documents are transferred between", false, "SpaceAccessProvider");
		I_ASSIGN_MULTI_0(m_headerFilterHeaderIdsAttrPtr, "HeaderFilterHeaderIds", "Request headers that restrict a list to one value of a field (e.g. a page showing one product category)", false);
		I_ASSIGN_MULTI_0(m_headerFilterFieldIdsAttrPtr, "HeaderFilterFieldIds", "Fields restricted by the headers of HeaderFilterHeaderIds, in the same order", false);
		I_ASSIGN_MULTI_0(m_searchHeaderValuesAttrPtr, "SearchHeaderValues", "Values of the headers of HeaderFilterHeaderIds for the search over all collections, which has no page to send them", false);
	I_END_COMPONENT

protected:
	I_ATTR(QByteArray, m_collectionIdAttrPtr);
	I_ATTR(QString, m_collectionNameAttrPtr);
	I_REF(imtauth::IDocumentShareManager, m_documentShareManagerCompPtr);
	I_REF(imtauth::IContractDocumentJournal, m_contractDocumentJournalCompPtr);
	I_REF(imtauth::IDocumentTenantTransfer, m_documentTenantTransferCompPtr);
	I_REF(imtauthgql::ISpaceAccessProvider, m_spaceAccessProviderCompPtr);
	I_MULTIATTR(QByteArray, m_headerFilterHeaderIdsAttrPtr);
	I_MULTIATTR(QByteArray, m_headerFilterFieldIdsAttrPtr);
	I_MULTIATTR(QByteArray, m_searchHeaderValuesAttrPtr);
};


class CObjectCollectionControllerCompBase:
			public CObjectCollectionControllerAttrCompBase,
			virtual public IObjectChangeChecker
{
public:
	typedef CObjectCollectionControllerAttrCompBase BaseClass;

	I_BEGIN_COMPONENT(CObjectCollectionControllerCompBase);
		I_REGISTER_INTERFACE(IObjectChangeChecker);
		I_ASSIGN_MULTI_0(m_replaceableFieldsAttrPtr, "ReplaceableFilterFields", "List of filter fields to be replaced", false);
		I_ASSIGN_MULTI_0(m_replacementFieldsAttrPtr, "ReplacementFilterFields", "List of filter fields to replace with", false);
		I_ASSIGN(m_objectCollectionCompPtr, "ObjectCollection", "Object collection", true, "ObjectCollection");
		I_ASSIGN(m_userActionManagerCompPtr, "UserActionManager", "User action manager", false, "UserActionManager");
		I_ASSIGN(m_headersProviderCompPtr, "HeadersProvider", "Collection headers provider", false, "HeadersProvider");
		I_ASSIGN(m_operationContextControllerCompPtr, "OperationContextController", "Operation context controller", false, "OperationContextController");
		I_ASSIGN(m_tenantFilterEnabledAttrPtr, "TenantFilterEnabled", "Enable tenant filter param injection", false, false);
		I_ASSIGN_MULTI_0(m_objectTypeIdAttrPtr, "ObjectTypeIds", "Object type IDs", false);
		I_ASSIGN_MULTI_0(m_objectIconPathsAttrPtr, "ObjectIconPaths", "List of item paths related to object type-IDs", false);
		I_ASSIGN_MULTI_0(m_objectFactCompPtr, "CollectionObjectFactory", "Collection object factories", false);
		I_ASSIGN_MULTI_0(m_mimeTypeAttrPtr, "MimeType", "Mime type for the import/export object", false);
		I_ASSIGN_MULTI_0(m_importExportObjectFactCompPtr, "ImportExportObjectFactory", "Object factory for the import/export object", false);
		I_ASSIGN_MULTI_0(m_filePersistenceCompPtr, "FilePersistence", "File persistence for the import/export object", false);
		I_ASSIGN(m_versionInfoCompPtr, "VersionInfo", "Version info", false, "VersionInfo");
	I_END_COMPONENT;

	enum OperationType
	{
		OT_UNKNOWN,
		OT_NEW,
		OT_GET,
		OT_UPDATE,
		OT_LIST
	};

	virtual QMap<int, QByteArray> GetSupportedCommandIds() const;

	// reimplemented (ISearchController)
	virtual QByteArray GetControllerId() const override;
	virtual QString GetControllerName() const override;
	virtual int GetMatchCount(const QString& text) const override;
	virtual const imtbase::ISearchResults* Search(const QString& text, int offset, int count) const override;

	// reimplemented (sdl::V1_0::imtbase::CImtCollectionGqlHandlerCompBase)
	virtual sdl::V1_0::imtbase::CDuplicateElementsPayload OnDuplicateElements(
				const sdl::V1_0::imtbase::CDuplicateElementsGqlRequest& duplicateElementsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CVisualStatus OnGetObjectVisualStatus(
				const sdl::V1_0::imtbase::CGetObjectVisualStatusGqlRequest& getObjectVisualStatusRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CRemoveElementsPayload OnRemoveElements(
				const sdl::V1_0::imtbase::CRemoveElementsGqlRequest& removeElementsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CRemoveElementSetPayload OnRemoveElementSet(
				const sdl::V1_0::imtbase::CRemoveElementSetGqlRequest& removeElementSetRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CRestoreObjectsPayload OnRestoreObjects(
				const sdl::V1_0::imtbase::CRestoreObjectsGqlRequest& restoreObjectsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CRestoreObjectSetPayload OnRestoreObjectSet(
				const sdl::V1_0::imtbase::CRestoreObjectSetGqlRequest& restoreObjectSetRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CSetObjectNamePayload OnSetObjectName(
				const sdl::V1_0::imtbase::CSetObjectNameGqlRequest& setObjectNameRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CSetObjectDescriptionPayload OnSetObjectDescription(
				const sdl::V1_0::imtbase::CSetObjectDescriptionGqlRequest& setObjectDescriptionRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CExportObjectPayload OnExportObject(
				const sdl::V1_0::imtbase::CExportObjectGqlRequest& exportObjectRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CImportObjectPayload OnImportObject(
				const sdl::V1_0::imtbase::CImportObjectGqlRequest& importObjectRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CGetObjectTypeIdPayload OnGetObjectTypeId(
				const sdl::V1_0::imtbase::CGetObjectTypeIdGqlRequest& getObjectTypeIdRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CGetCollectionHeadersPayload OnGetCollectionHeaders(
				const sdl::V1_0::imtbase::CGetCollectionHeadersGqlRequest& getCollectionHeadersRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CGetElementsCountPayload OnGetElementsCount(
				const sdl::V1_0::imtbase::CGetElementsCountGqlRequest& getElementsCountRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CGetElementIdsPayload OnGetElementIds(
				const sdl::V1_0::imtbase::CGetElementIdsGqlRequest& getElementIdsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CInsertNewObjectPayload OnInsertNewObject(
				const sdl::V1_0::imtbase::CInsertNewObjectGqlRequest& insertNewObjectRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CSetObjectDataPayload OnSetObjectData(
				const sdl::V1_0::imtbase::CSetObjectDataGqlRequest& setObjectDataRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CGetObjectDataPayload OnGetObjectData(
				const sdl::V1_0::imtbase::CGetObjectDataGqlRequest& getObjectDataRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CGetDataMetaInfoPayload OnGetDataMetaInfo(
				const sdl::V1_0::imtbase::CGetDataMetaInfoGqlRequest& getDataMetaInfoRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CGetElementInfoPayload OnGetElementInfo(
				const sdl::V1_0::imtbase::CGetElementInfoGqlRequest& getElementInfoRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CGetElementMetaInfoPayload OnGetElementMetaInfo(
				const sdl::V1_0::imtbase::CGetElementMetaInfoGqlRequest& getElementMetaInfoRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CCreateSubCollectionPayload OnCreateSubCollection(
				const sdl::V1_0::imtbase::CCreateSubCollectionGqlRequest& createSubCollectionRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CGetDocumentAccessPayload OnGetDocumentAccess(
				const sdl::V1_0::imtbase::CGetDocumentAccessGqlRequest& getDocumentAccessRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CGetDocumentSharesPayload OnGetDocumentShares(
				const sdl::V1_0::imtbase::CGetDocumentSharesGqlRequest& getDocumentSharesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CGetDocumentShareTargetsPayload OnGetDocumentShareTargets(
				const sdl::V1_0::imtbase::CGetDocumentShareTargetsGqlRequest& getDocumentShareTargetsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CShareDocumentsPayload OnShareDocuments(
				const sdl::V1_0::imtbase::CShareDocumentsGqlRequest& shareDocumentsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CRevokeDocumentSharesPayload OnRevokeDocumentShares(
				const sdl::V1_0::imtbase::CRevokeDocumentSharesGqlRequest& revokeDocumentSharesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CTransferDocumentsPayload OnTransferDocuments(
				const sdl::V1_0::imtbase::CTransferDocumentsGqlRequest& transferDocumentsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	// reimplemented (imtservergql::CGqlRequestHandlerCompBase)
	virtual QJsonObject CreateInternalResponse(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;
	virtual bool IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const override;

	// reimplemented (IObjectChangeChecker)
	virtual bool CheckObjectRead(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArray& objectId,
				QString& errorMessage) const override;
	virtual bool CheckObjectChange(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArray& objectId,
				const istd::IChangeable* dataPtr,
				QString& errorMessage) const override;

	// reimplemented (imtgql::IGqlRequestExtractor)
	virtual istd::IChangeableUniquePtr ExtractObject(const imtgql::CGqlRequest& gqlRequest, QByteArray& newObjectId, QString& errorMessage) const override;

protected:
	/**
		What of the settings of the access to the documents contradicts each other, empty when nothing does.
		The settings are read, not the components they refer to.
	*/
	QStringList GetAccessSettingErrors() const;
	void ReplaceComplexFilterFields(imtbase::IComplexCollectionFilter& filter) const;

	/**
		Restricts the request to the objects whose HeaderFilterFieldIds fields equal the values of the
		HeaderFilterHeaderIds headers sent with it, and to the fixed filters of the collection (AddFixedFilters).
		The restriction is AND-ed with the client's own filter.
	*/
	void SetSearchHeaders(imtgql::CGqlRequest& gqlRequest) const;
	void ApplyHeaderFilters(const imtgql::CGqlRequest& gqlRequest, iprm::CParamsSet& filterParams) const;

	/**
		Adds the conditions every request of this collection is restricted to, whatever the client sends;
		e.g. a collection showing the objects of one kind out of a repository shared with other collections.
		The conditions are AND-ed; an OR-group goes into fixedExpression.filterExpressions.
	*/
	virtual void AddFixedFilters(const imtgql::CGqlRequest& gqlRequest, imtbase::IComplexCollectionFilter::FilterExpression& fixedExpression) const;
	void UpdateFieldsInfoFromHeaders(imtbase::IComplexCollectionFilter& filter) const;

	virtual bool GetOperationFromRequest(const imtgql::CGqlRequest& gqlRequest, imtgql::CGqlParamObject& gqlObject, QString& errorMessage, int& operationType) const;
	virtual QByteArray GetObjectIdFromInputParams(const imtgql::CGqlParamObject &inputParams) const;
	virtual QByteArray GetObjectIdFromRequest(const imtgql::CGqlRequest& gqlRequest) const;
	virtual QJsonObject GetObjectFromRequest(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	virtual QJsonObject InsertObject(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	virtual QJsonObject UpdateObject(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;

	/**
		Revision of the object \c objectId as it is given to the clients. An update made from another revision is refused.
		Override it if the representation of the object also shows data stored outside of it.
		\param revisionState	Revisions of the stored object.
		\return Text compared for equality only, empty if the collection has no revisions.
	*/
	virtual QByteArray CreateSourceRevision(const QByteArray& objectId, const imtbase::IUpdateRevisionBase::RevisionState& revisionState) const;
	/**
		\return Revisions of the stored object, not valid if the collection has none.
	*/
	imtbase::IUpdateRevisionBase::RevisionState GetStoredRevisionState(const QByteArray& objectId) const;

	virtual QJsonObject RenameObject(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	virtual QJsonObject SetObjectDescription(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	virtual QJsonObject GetObjectListFromRequest(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	virtual QJsonObject GetElementsCount(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	virtual QJsonObject DeleteObject(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	/// \todo rename to GetElementMetaInfo
	virtual QJsonObject GetMetaInfo(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	virtual QJsonObject GetInfo(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	virtual QJsonObject GetDataMetaInfo(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	virtual QJsonObject GetObjectTypeId(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	virtual QJsonObject ImportObject(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	virtual QJsonObject ExportObject(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;

	virtual bool ConvertObject(const istd::IChangeable& source, istd::IChangeable& target, QString& errorMessage) const;
	/**
		Prepare an imported object for the collection of the tenant of the request, after it is converted and before it is checked and inserted.
		The default implementation accepts the object unchanged.
	*/
	virtual bool PrepareImportedObject(const imtgql::CGqlRequest& gqlRequest, istd::IChangeable& object, QString& errorMessage) const;

	struct PreparedObjectImport
	{
		QByteArray objectId;
		QByteArray typeId;
		QString name;
		QString description;
		istd::IChangeableUniquePtr objectPtr;
	};

	enum class ImportIdCheck
	{
		RequireUnused,
		DeferToCaller // For a read-only plan with a caller-specific scope check.
	};

	bool PrepareObjectImport(
				const sdl::V1_0::imtbase::CImportObjectInput& input,
				const QByteArray& data,
				const imtgql::CGqlRequest& gqlRequest,
				ImportIdCheck idCheck,
				PreparedObjectImport& prepared,
				QString& errorMessage) const;
	bool InsertPreparedObjectImport(
				const PreparedObjectImport& prepared,
				const imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const;
	virtual int GetObjectTypeIdIndex(const QByteArray& typeId) const;
	virtual int GetMimeTypeIndex(const QString& mimeType) const;
	virtual QString GetExtensionFromMimeType(const imtbase::CMimeType& mimeType) const;
	virtual QString GetExportFileName(const QByteArray& objectId) const;
	virtual bool UpdateObjectFromRequest(const imtgql::CGqlRequest& gqlRequest, istd::IChangeable& object, QString& errorMessage) const;
	virtual QVariant GetInputArgumentFromRequest(const imtgql::CGqlRequest& gqlRequest, const QString& argumentKey) const;
	virtual imtbase::ICollectionInfo::Ids ExtractObjectIdsForRemoval(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;

	using GqlItemSetupContext = std::shared_ptr<const void>;
	virtual GqlItemSetupContext CreateGqlItemSetupContext(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	virtual bool SetupGqlItemWithContext(
			const imtgql::CGqlRequest& gqlRequest,
			const GqlItemSetupContext& setupContext,
			QJsonObject& itemObj,
			const imtbase::IObjectCollectionIterator* objectCollectionIterator,
			QString& errorMessage) const;

	/**
		Setup a GraphQL item based on the information about an element in the object collection.
	*/
	virtual bool SetupGqlItem(
			const imtgql::CGqlRequest& gqlRequest,
			QJsonObject& itemObj,
			const QByteArray& collectionId,
			QString& errorMessage) const;

	virtual bool SetupGqlItem(
			const imtgql::CGqlRequest& gqlRequest,
			QJsonObject& itemObj,
			const imtbase::IObjectCollectionIterator* objectCollectionIterator,
			QString& errorMessage) const;

	/**
		Extract information-IDs from the GraphQL object.
	*/
	virtual QByteArrayList GetInformationIds(const imtgql::CGqlRequest& gqlRequest, const QByteArray& objectId) const;

	/**
		Get specific information about the the object in the collection.
	*/
	virtual QVariant GetObjectInformation(const QByteArray& informationId, const QByteArray& objectId) const;

	/**
		Get  object type-Id.
	*/
	virtual QByteArray GetObjectTypeIdFromRequest(const imtgql::CGqlRequest& gqlRequest) const;

	/**
		Create  representation from the data object.
	*/
	virtual bool CreateRepresentationFromObject(
				const istd::IChangeable& data,
				const QByteArray& objectTypeId,
				const imtgql::CGqlRequest& gqlRequest,
				QJsonObject& dataObj,
				QString& errorMessage) const;

	/**
		Create object from the GraphQL
	*/
	[[deprecated]] virtual istd::IChangeableUniquePtr CreateObjectFromInputParams(const QList<imtgql::CGqlParamObject>& inputParams, QByteArray &objectId, QString& errorMessage) const;

	/**
		Create object from the GraphQL
	*/
	virtual istd::IChangeableUniquePtr CreateObjectFromRequest(const imtgql::CGqlRequest& gqlRequest, QByteArray& newObjectId, QString& errorMessage) const;

	/**
		Prepare filters from the GraphQL
	*/
	virtual void PrepareFilters(const imtgql::CGqlRequest& gqlRequest, const imtgql::CGqlParamObject& viewParamsGql, iprm::CParamsSet& filterParams) const;

	/**
		Add the filters that limit a selection to what the requester may see: the additional filters and the tenant filter.
		Every selection made for a request applies them, whatever the command.
	*/
	void AddAccessFilters(const imtgql::CGqlRequest& gqlRequest, const imtgql::CGqlParamObject& viewParamsGql, iprm::CParamsSet& filterParams) const;

	/**
		Set multiple optional additional filters to initially get a more refined collection.
	*/
	virtual void SetAdditionalFilters(const imtgql::CGqlRequest& gqlRequest,const imtgql::CGqlParamObject& viewParamsGql, iprm::CParamsSet* filterParams) const;
	
	virtual void SetAdditionalFilters(const imtgql::CGqlRequest& gqlRequest, imtbase::CComplexCollectionFilter& complexFilter) const;

	/**
		Create an optional tenant filter param to be injected into filter params.
		Returns nullptr when tenant filtering is disabled.
		The returned pointer is owned by the caller (ParamsSet takes ownership).
	*/
	virtual imtauth::CTenantFilterParam* CreateTenantFilterParam(const imtgql::CGqlRequest& gqlRequest) const;

	/**
		Check that the requesting organization may access the objects with at least the given level.
		An object is accessible if it belongs to the organization or to no organization, or if it is shared with
		the organization. DAL_OWNER excludes the shared objects. Always succeeds if tenant filtering is disabled.
	*/
	/**
		Check an object received as raw data before it is stored.
		\param objectId ID of the object to overwrite, empty for a new object.
	*/
	virtual bool CheckObjectData(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArray& objectId,
				const istd::IChangeable& object,
				QString& errorMessage) const;
	/**
		Adapt an object received as raw data by \c SetObjectData to the stored object it overwrites, after \ref CheckObjectData
		and before it is stored. A controller whose \ref CreateAdaptedObjectData hands out a part of the object keeps the rest of
		the stored object here. The default implementation changes nothing.
		\param objectId ID of the object to overwrite.
	*/
	virtual bool AdaptObjectToStore(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArray& objectId,
				istd::IChangeable& object,
				QString& errorMessage) const;
	virtual bool CheckObjectAccess(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArrayList& objectIds,
				imtauth::IDocumentShareInfo::AccessLevel accessLevel,
				QString& errorMessage) const;

	/**
		Get the objects of the given list which belong to the requesting organization itself.
	*/
	QByteArrayList GetOwnObjectIds(const imtgql::CGqlRequest& gqlRequest, const QByteArrayList& objectIds) const;

	/**
		Check a document of the collection before it is transferred to another space.
		\param reason Why the document stays, shown to the user.
	*/
	virtual bool CheckDocumentTransfer(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArray& objectId,
				const QByteArray& targetTenantId,
				imtbase::TenantType targetTenantType,
				QString& reason) const;

	/**
		Check that the user may move documents from the space of the session to the target space, an organization or a
		personal space, and the permissions it needs there.
		\param mayBypassPermissions Set if the user moves the documents of any space: the superuser without a permission boundary.
		\return False if the transfer is refused; the reason is in \a errorMessage, and in \a response if it is no failure to read.
	*/
	bool CheckTransferSpaces(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArray& sourceTenantId,
				imtbase::TenantType sourceTenantType,
				const QByteArray& targetTenantId,
				imtbase::TenantType targetTenantType,
				bool& mayBypassPermissions,
				sdl::V1_0::imtbase::CTransferDocumentsPayload& response,
				QString& errorMessage) const;

	/**
		Translate a message of the document transfer to the language of the request.
	*/
	QString TranslateTransferText(const imtgql::CGqlRequest& gqlRequest, const QByteArray& text) const;

	/**
		Tell whether the access to a space holds one of the declared permissions; nothing declared needs nothing.
	*/
	bool HoldsSpacePermissions(
				const imtgql::CGqlRequest& gqlRequest,
				const imtauthgql::ISpaceAccessProvider::SpaceAccess& access,
				const QByteArrayList& declaredPermissions,
				bool isOrganization) const;

	/**
		Add to the access the permissions its permissions imply in the product of the request, within the bound of the space.
	*/
	void AddImpliedSpacePermissions(
				const imtgql::CGqlRequest& gqlRequest,
				imtbase::TenantType tenantType,
				imtauthgql::ISpaceAccessProvider::SpaceAccess& access) const;
	void TransferReadyDocuments(
				const imtgql::CGqlRequest& gqlRequest,
				const imtauth::IDocumentTenantTransfer::DocumentOwners& owners,
				const QHash<QByteArray, imtauth::DocumentShares>& sharesByObject,
				const QByteArray& targetTenantId,
				imtbase::TenantType targetTenantType,
				QList<sdl::V1_0::imtbase::CDocumentTransferItem>& items) const;
	bool RevokeTransferredShares(const imtgql::CGqlRequest& gqlRequest, const imtauth::DocumentShares& shares) const;

	/**
		Add the sharing fields to a list item: the related organizations and the access level of the requesting one.
	*/
	void SetupSharingInfo(const imtauth::ITenantFilterParam* tenantFilterPtr, const QByteArray& objectId, QJsonObject& itemObj) const;

	/**
		Mark the system documents of a list page: every item gets the field \c isSystem, and a system document also gets the
		access level the request has to it and the space of the system documents as its owner.
		If the spaces of the documents cannot be read, no item is marked and all of them are given for reading only.
		\param objectIds The objects of the items, in the same order.
	*/
	void SetupSystemDocumentInfo(const imtgql::CGqlRequest& gqlRequest, const QByteArrayList& objectIds, QJsonArray& items) const;

	/**
		The system documents (bound to imtbase::TT_SYSTEM) among the objects; none if the collection cannot transfer documents.
		\return False if the spaces of the objects could not be read: which of them are system documents is not known then.
	*/
	bool GetSystemObjectIds(const QByteArrayList& objectIds, QSet<QByteArray>& systemObjectIds) const;

	/**
		Name of the space of the system documents in the language of the request.
	*/
	QString GetSystemSpaceName(const imtgql::CGqlRequest& gqlRequest) const;

	/**
		Highest access level of the request to the system documents: the superuser changes them, everyone else reads them.
	*/
	static imtauth::IDocumentShareInfo::AccessLevel GetSystemDocumentsAccessLevel(const imtgql::CGqlRequest& gqlRequest);
	void AppendSharingMetaInfo(const imtgql::CGqlRequest& gqlRequest, const QByteArray& objectId, QList<sdl::V1_0::imtbase::CParameter>& parameters) const;
	QJsonObject CreateElementMetaInfoResponse(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;

	virtual istd::IChangeableUniquePtr CreateObject(const QByteArray& typeId) const;
	virtual QString GetObjectNameFromRequest(const imtgql::CGqlRequest& gqlRequest) const;
	virtual bool CreateCollectionFilterFromViewParamsSdl(
				const sdl::V1_0::imtbase::CCollectionViewParams& viewParams,
				int& offset,
				int& count,
				iprm::CParamsSet& filterParams) const;
	virtual bool CreateCollectionFilterFromSdl(
				sdl::V1_0::imtbase::CComplexCollectionFilter& collectionFilter,
				iprm::CParamsSet& filterParams) const;
	virtual bool CreateDocumentFilterFromSdl(
				sdl::V1_0::imtbase::CDocumentCollectionFilter& documentFilter,
				iprm::CParamsSet& filterParams) const;
	virtual QString ConvertMetaInfoToString(int infoType, const QVariant& metaInfoValue) const;

protected:
	// Helper to build the OR-contains filter used by search (shared by count + paged item fetch).
	void BuildSearchComplexFilter(const QString& text, sdl::V1_0::imtbase::CComplexCollectionFilter& outFilter) const;
	/**
		Read the parameters of a request into \a paramsSet. A registered filter that the request sends is added to the set
		first, a filter that it does not send stays out of the selection.
	*/
	bool GetParamsSetFromRepresentation(sdl::V1_0::imtbase::CParamsSet& representation, iprm::CParamsSet& paramsSet) const;
	bool RegisterFilterToSelectionParams(
				iser::ISerializable& filterParam,
				const imtserverapp::IJsonRepresentationController& representationController);

	// By returning False, you can prevent the deletion of elements.
	virtual bool OnBeforeRemoveElements(const QByteArrayList& elementIds, const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	virtual void OnAfterRemoveElements(const QByteArrayList& elementIds, const imtgql::CGqlRequest& gqlRequest) const;

	virtual bool OnBeforeSetObjectName(const QByteArray& objectId, QString& newName, const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	virtual void OnAfterSetObjectName(const QByteArray& objectId, const QString& oldName, const QString& newName, const imtgql::CGqlRequest& gqlRequest) const;

	virtual bool OnBeforeSetObjectDescription(
				const QByteArray& objectId,
				QString& description,
				const imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const;
	virtual void OnAfterSetObjectDescription(
				const QByteArray& objectId,
				const QString& description,
				const imtgql::CGqlRequest& gqlRequest) const;

	/**
		Tell whether the derived controller mirrors the element description into the document body and
		therefore writes its own history revision in \ref OnAfterSetObjectDescription. If it returns true,
		no separate history entry is created for the description, so the history stays free of duplicates.
	*/
	virtual bool IsDescriptionStoredInDocument() const;

	/**
		Check whether the changes of the operation include the attribute \a key, so the revision of the operation tells it already.
	*/
	bool IsChangeRecorded(imtbase::IOperationContext* operationContextPtr, const QByteArray& key) const;

	/**
		Create an optionally adapted copy of the collection object before it is serialized
		as payload of the \c GetObjectData request.
		The default implementation returns an invalid pointer, meaning the original
		collection object is serialized unchanged.
		\param errorMessage	Set when the object cannot be handed out; the result is invalid then.
	*/
	virtual istd::IChangeableUniquePtr CreateAdaptedObjectData(
				const QByteArray& objectId,
				const istd::IChangeable& object,
				const imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const;

	/**
		Write a change history entry for a collection element attribute that is stored outside of
		the document body (name, description). Such attributes are not covered by the document
		comparison, so the entry is created explicitly and stored as a new document revision.
		Does nothing when no operation context controller is configured.
		\param operationTypeId	Operation type of the entry, e.g. \c Rename.
		\return True if the history entry was written.
	*/
	bool CreateElementAttributeHistoryEntry(
				const QByteArray& objectId,
				const QByteArray& operationTypeId,
				const QByteArray& key,
				const QString& keyName,
				const QString& oldValue,
				const QString& newValue) const;

	QByteArray ExtractObjectIdFromGetObjectTypeIdGqlRequest(const imtgql::CGqlRequest& gqlRequest) const;
	QByteArray ExtractObjectIdFromGetObjectDataGqlRequest(const imtgql::CGqlRequest& gqlRequest) const;
	/**
		Create the context of inserting a new object: by the operation context controller if it is set, otherwise from the request.
		The context names the tenant the new object belongs to. The returned pointer is owned by the caller.
	*/
	imtbase::IOperationContext* CreateInsertOperationContext(const imtgql::CGqlRequest& gqlRequest, const QByteArray& objectId, const istd::IChangeable* objectPtr) const;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	bool CheckObjectAccessInScope(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArrayList& objectIds,
				imtauth::SharingScope sharingScope,
				imtauth::IDocumentShareInfo::AccessLevel accessLevel) const;

	virtual bool DoUpdateObjectFromRequest(const imtgql::CGqlRequest& gqlRequest, istd::IChangeable& object, QByteArray& newObjectId, QString& errorMessage) const;
	bool SerializeObject(istd::IChangeable& object, QByteArray& objectData) const;
	bool DeSerializeObject(istd::IChangeable& object, const QByteArray& objectData) const;
	bool CreateUserActionLog(
				const QByteArray& objectId,
				const QByteArray& objectTypeId,
				const QByteArray& actionTypeId,
				const imtgql::CGqlRequest& gqlRequest) const;

protected:
	QMap<QByteArray, QByteArray> m_fieldReplacementMap;

private:
	iprm::CParamsSet m_selectionParams;
	imtcol::CDocumentCollectionFilter m_documentCollectionFilter;
	imtcol::CObjectIdFilter m_objectIdFilter;
	imtbase::CComplexCollectionFilter m_complexCollectionFilter;
	imtserverapp::CParamSetRepresentationController m_paramSetRepresentationController;
	imtserverapp::CDocumentFilterRepresentationController m_documentFilterRepresentationController;
	imtserverapp::CComplexCollectionFilterRepresentationController m_complexCollectionFilterRepresentationController;
	imtserverapp::CObjectIdFilterRepresentationController m_objectIdFilterRepresentationController;

protected:
	I_MULTIATTR(QByteArray, m_replaceableFieldsAttrPtr);
	I_MULTIATTR(QByteArray, m_replacementFieldsAttrPtr);
	I_REF(imtbase::IObjectCollection, m_objectCollectionCompPtr);
	I_REF(imtcol::ICollectionHeadersProvider, m_headersProviderCompPtr);
	I_REF(imtbase::IOperationContextController, m_operationContextControllerCompPtr);
	I_REF(imtauth::IUserActionManager, m_userActionManagerCompPtr);
	I_ATTR(bool, m_tenantFilterEnabledAttrPtr);

	I_MULTIATTR(QByteArray, m_objectTypeIdAttrPtr);
	I_MULTIATTR(QByteArray, m_objectIconPathsAttrPtr);
	I_MULTIFACT(istd::IChangeable, m_objectFactCompPtr);

	I_MULTIATTR(QString, m_mimeTypeAttrPtr);
	I_MULTIFACT(istd::IChangeable, m_importExportObjectFactCompPtr);
	I_MULTIREF(ifile::IFilePersistence, m_filePersistenceCompPtr);
	I_REF(iser::IVersionInfo, m_versionInfoCompPtr);
};


} // namespace imtservergql
