// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iqt/ITranslationManager.h>

// ImtCore includes
#include <imtbase/TenantType.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/IGqlContext.h>


namespace imtgql
{


/**
	Collect the permissions implied by the given ones in the product of the context,
	limited to the permissions available to its organization.
	\see imtlic::CollectImpliedPermissions
*/
imtauth::IUserInfo::FeatureIds CollectImpliedPermissions(const IGqlContext& gqlContext, const imtauth::IUserInfo::FeatureIds& permissions);

/**
	Every permission of the product of the context if the caller owns the organization of the context, otherwise none.
	The owner of an organization holds its whole permission scope, whatever the roles.
	\see imtlic::CollectProductPermissions
*/
imtauth::IUserInfo::FeatureIds CollectTenantOwnerPermissions(const IGqlContext& gqlContext);

/**
	Get the product whose server sends the request on its own behalf: it is a user without a login there.
	Empty for a request of a user, sent directly or forwarded by a server, and for an anonymous request a server forwards.
*/
QByteArray GetSenderServerProductId(const IGqlContext& gqlContext);

/**
	Get the tenant that owns the data of the context: the organization of the session, otherwise the user itself.
	A context of a server or of an anonymous caller outside of any organization has no tenant.
*/
QByteArray GetDataTenantId(const IGqlContext& gqlContext, imtbase::TenantType& tenantType);

/**
	The given permissions limited to the permission scope of the organization of the context.
	The organization access permissions (\see imtauth::GetOrganizationAccessPermissions) are kept: they open the organizations whatever the scope.
	Outside of any organization the permissions are returned unchanged.
*/
imtauth::IUserInfo::FeatureIds CollectTenantScopedPermissions(const IGqlContext& gqlContext, const imtauth::IUserInfo::FeatureIds& permissions);

/**
	The organization access permissions (\see imtauth::GetOrganizationAccessPermissions) the context grants to the given user.
*/
imtauth::IUserInfo::FeatureIds CollectOrganizationAccessPermissions(const IGqlContext& gqlContext, const QByteArray& userId);

/**
	The product the request is served for, empty for a request without a context.
*/
QByteArray GetRequestProductId(const CGqlRequest& gqlRequest);

/**
	The language of the request, empty for a request without a context.
*/
QByteArray GetRequestLanguageId(const CGqlRequest& gqlRequest);

QByteArray GetLanguageIdFromRequest(const QList<CGqlParamObject>& inputParams);
QByteArray GetDesignSchemeIdFromRequest(const QList<CGqlParamObject>& inputParams);
QByteArray GetTranslation(
			const iqt::ITranslationManager* translationManagerPtr,
			const CGqlRequest& gqlRequest,
			const QByteArray& phrase,
			const QByteArray& context);

/**
	Translate a text into the language of the context, for handlers that get no request, only its context.
	Without a context the text is returned as it is.
*/
QByteArray GetTranslation(
			const iqt::ITranslationManager* translationManagerPtr,
			const IGqlContext* gqlContextPtr,
			const QByteArray& phrase,
			const QByteArray& context);

/**
	Make a request this server sends on its own behalf: it gets a context of its own, so the credentials of a request
	being served do not travel along.
	\param serverToken	[optional] The token of this server, sent as the authentication of the request.
*/
void SetServerRequestContext(CGqlRequest& gqlRequest, const QByteArray& serverToken = QByteArray());

/**
	Headers of a client request without the headers only the server itself may set (imtbase::s_documentActionHeaderId);
	the names are compared without case.
*/
IGqlContext::Headers RemoveServerHeaders(const IGqlContext::Headers& headers);


} // namespace imtgql

