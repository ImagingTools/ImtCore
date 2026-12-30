// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QSet>

// ImtCore includes
#include <imtauth/IContractDocumentFilter.h>
#include <imtauth/IContractDocumentJournal.h>
#include <imtauth/IDocumentShareManager.h>
#include <imtauth/ITenantFilterParam.h>
#include <imtbase/IObjectCollection.h>
#include <imtbase/IOperationContext.h>
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ImtCollection_fwd.h>


namespace imtservergql
{


/**
	HTTP header selecting the documents of a list with respect to sharing: Own, All (default), Incoming or Outgoing.
*/
static const QByteArray s_sharingScopeHeaderId = QByteArrayLiteral("sharingScope");

/**
	HTTP header selecting the documents of a list by the contracts they are shared under:
	WithContract, WithoutContract, or the ids of the contracts separated by commas.
*/
static const QByteArray s_contractFilterHeaderId = QByteArrayLiteral("contractFilter");

/**
	List item field of the collections with document sharing: access level of the requesting organization (Owner, Edit or View).
	Who the document is shared with is part of the element meta info.
*/
static const QByteArray s_sharingAccessFieldId = QByteArrayLiteral("sharingAccess");

/**
	List item fields of the collections with document sharing: the contracts the document is shared under as the requesting
	organization sees them (its own shares, or the ones giving it access), and the organization that shared a received document.
*/
static const QByteArray s_sharingContractsFieldId = QByteArrayLiteral("sharingContractIds");
static const QByteArray s_sharingOwnerFieldId = QByteArrayLiteral("sharingOwnerName");

/**
	List item field of the collections whose documents can be transferred: the document is a system document
	(imtbase::TT_SYSTEM), which only the superuser changes.
*/
static const QByteArray s_systemDocumentFieldId = QByteArrayLiteral("isSystem");


/**
	String values of the document sharing enums used in the GraphQL API.
*/
QString DocumentAccessLevelToString(imtauth::IDocumentShareInfo::AccessLevel accessLevel);
imtauth::IDocumentShareInfo::AccessLevel DocumentAccessLevelFromString(const QString& accessLevel);
QString DocumentShareStatusToString(imtauth::IDocumentShareInfo::ShareStatus status);
/**
	The contract filter of a mode (Any, WithContract or WithoutContract) and the contracts of Any.
	\return Nothing for an empty mode without contracts.
*/
imtauth::IContractDocumentFilterUniquePtr CreateContractDocumentFilter(const QString& mode, const QByteArrayList& contractIds);
/**
	The contract filter of the value of s_contractFilterHeaderId, nothing for an empty value.
*/
imtauth::IContractDocumentFilterUniquePtr CreateContractDocumentFilter(const QByteArray& headerValue);
QString DocumentDistributionModeToString(imtauth::IDocumentShareInfo::DistributionMode mode);
/**
	\return False for an unknown name.
*/
bool DocumentDistributionModeFromString(const QString& name, imtauth::IDocumentShareInfo::DistributionMode& mode);
imtauth::SharingScope SharingScopeFromString(const QString& sharingScope);

/**
	The share as the organization of \a tenantId sees it: the distribution is told to the target organization only.
	\param shareManagerPtr [optional] Tells whether the share gives access now.
*/
sdl::V1_0::imtbase::CDocumentShare CreateDocumentShareRepresentation(
			const imtauth::IDocumentShareInfo& shareInfo,
			const imtauth::IDocumentShareManager* shareManagerPtr,
			const QByteArray& tenantId,
			imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION);

/**
	Restrict the received documents of the filter to the shares effective now: the pairs of an owner organization and a contract
	whose link with the organization of the filter is in force and allows to share documents.
	Nothing changes for a filter of no organization.
	\param shareManagerPtr Document shares; without it no shared document is admitted.
*/
void SetEffectiveShares(imtauth::ITenantFilterParam& tenantFilter, const imtauth::IDocumentShareManager* shareManagerPtr);

/**
	Tell the journal of the contracts what the organization of the request did to the shares: one event for the shares
	of a contract between the same two organizations, naming their documents. Shares without a contract are not told.
	\param journalPtr [optional] Without it nothing is told.
	\param isByTarget The target organization acted (refused the documents or took them again), otherwise the owner.
*/
void RecordShareEvents(
			imtauth::IContractDocumentJournal* journalPtr,
			const imtgql::CGqlRequest& gqlRequest,
			imtauth::IContractEventInfo::EventType eventType,
			const imtauth::DocumentShares& shares,
			bool isByTarget);

/**
	Check whether the request bypasses the organization access checks: only a superuser outside of any organization.
	Inside an organization the superuser is bound by the same document shares as its members.
*/
bool IsAccessCheckBypassed(const imtgql::CGqlRequest& gqlRequest);

/**
	The owner of the documents the request gives: the organization of the session, otherwise the user in its personal space
	(\see imtgql::GetDataTenantId), who gives them to the organizations whose contracts with people bind it.
	Empty for the superuser outside of organizations, who sees every personal space, and without a user.
*/
QByteArray GetShareOwnerId(const imtgql::CGqlRequest& gqlRequest, imtbase::TenantType& tenantType);

/**
	Select the objects the tenant filter gives with the given sharing scope and access level, by one query.
	\param tenantFilter Tenant filter of the request; its scope and access level are replaced.
	\param isReadPtr [optional] Cleared when the objects could not be read, so a missing one says nothing; never set.
*/
QSet<QByteArray> SelectObjectsInSharingScope(
			const imtbase::IObjectCollection& collection,
			const imtauth::ITenantFilterParam& tenantFilter,
			const QByteArrayList& objectIds,
			imtauth::SharingScope sharingScope,
			imtauth::IDocumentShareInfo::AccessLevel accessLevel,
			bool* isReadPtr = nullptr);

/**
	Check that all objects are selected by the tenant filter with the given sharing scope and access level.
	\param tenantFilter Tenant filter of the request; its scope and access level are replaced.
*/
bool AreObjectsInSharingScope(
			const imtbase::IObjectCollection& collection,
			const imtauth::ITenantFilterParam& tenantFilter,
			const QByteArrayList& objectIds,
			imtauth::SharingScope sharingScope,
			imtauth::IDocumentShareInfo::AccessLevel accessLevel);

/**
	Select the system documents (imtbase::TT_SYSTEM) among the objects, also the removed ones, which stay system documents.
	A collection that knows no spaces has none.
	\return False if the collection could not be read: which of the objects are system documents is not known then.
*/
bool SelectSystemDocuments(
			const imtbase::IObjectCollection& collection,
			const QByteArrayList& objectIds,
			QByteArrayList& systemObjectIds);

/**
	Create the context of an operation of the request: the initiating user and the tenant that owns the documents it creates.
	Returns nullptr when the request has no context. The returned pointer is owned by the caller.
*/
imtbase::IOperationContext* CreateRequestOperationContext(const imtgql::CGqlRequest& gqlRequest);

/**
	Check that the organization of the request may access all objects of the collection at the given level:
	its own objects, the objects of no organization and the objects an organization it is related to shares with it.
	\c DAL_OWNER admits the own objects only. The superuser outside of any organization is not restricted.
	\param shareManagerPtr Document shares; without it no shared object is admitted.
*/
bool HasObjectAccess(
			const imtbase::IObjectCollection& collection,
			const imtauth::IDocumentShareManager* shareManagerPtr,
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArrayList& objectIds,
			imtauth::IDocumentShareInfo::AccessLevel accessLevel);


} // namespace imtservergql


