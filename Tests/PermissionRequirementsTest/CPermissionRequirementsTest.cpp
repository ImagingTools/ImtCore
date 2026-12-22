// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CPermissionRequirementsTest.h"


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/imtauth.h>
#include <imtauth/CUserInfo.h>
#include <imtauthgql/imtauthgql.h>
#include <imtauthgql/ISpaceAccessProvider.h>
#include <imtauthgql/CRemoteAuthorizationControllerComp.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/imtgql.h>
#include <imtlic/CFeatureInfo.h>
#include <imtlic/CProductInfo.h>
#include <imtlicgql/imtlicgql.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Authorization.h>


namespace
{


typedef QHash<QByteArray, QByteArrayList> Requirements;


const QByteArray s_viewAdministration = "/Administration/ViewAdministration";
const QByteArray s_viewUsers = "/Administration/ViewAdministration/ViewUsers";
const QByteArray s_viewRoles = "/Administration/ViewAdministration/ViewRoles";
const QByteArray s_editAdministration = "/Administration/EditAdministration";
const QByteArray s_editUser = "/Administration/EditAdministration/EditUser";
const QByteArray s_changeUser = "/Administration/EditAdministration/EditUser/ChangeUser";
const QByteArray s_removeUser = "/Administration/EditAdministration/EditUser/RemoveUser";
const QByteArray s_changeRole = "/Administration/EditAdministration/EditRole/ChangeRole";
const QByteArray s_revisionManagement = "/RevisionManagement";
const QByteArray s_viewRevisions = "/RevisionManagement/ViewRevisions";
const QByteArray s_exportRevision = "/RevisionManagement/ExportRevision";
const QByteArray s_reportsViewUsers = "/Reports/ViewUsers";


void FillFeature(imtlic::CFeatureInfo& featureInfo, const QByteArray& path, const Requirements& requirements)
{
	featureInfo.SetFeatureId(path.mid(path.lastIndexOf('/') + 1));
	featureInfo.SetIsPermission(true);
	featureInfo.SetRequirements(requirements.value(path));
}


imtlic::IFeatureInfo::FeatureInfoPtr CreateFeature(const QByteArray& path, const Requirements& requirements, const QByteArrayList& subPaths = QByteArrayList())
{
	imtlic::CFeatureInfo* featureInfoPtr = new imtlic::CFeatureInfo();
	FillFeature(*featureInfoPtr, path, requirements);

	for (const QByteArray& subPath : subPaths){
		featureInfoPtr->InsertSubFeature(CreateFeature(subPath, requirements));
	}

	return imtlic::IFeatureInfo::FeatureInfoPtr(featureInfoPtr);
}


/**
	Product the requirements of a test are declared in:

	/Administration
	  ViewAdministration: ViewUsers, ViewRoles
	  EditAdministration
	    EditUser: ChangeUser, RemoveUser
	    EditRole: ChangeRole
	/RevisionManagement: ViewRevisions, ExportRevision
	/Reports: ViewUsers
*/
void SetupProduct(imtlic::CProductInfo& productInfo, const Requirements& requirements)
{
	imtlic::IFeatureInfo::FeatureInfoPtr editUserPtr = CreateFeature(s_editUser, requirements, {s_changeUser, s_removeUser});
	imtlic::IFeatureInfo::FeatureInfoPtr editRolePtr = CreateFeature("/Administration/EditAdministration/EditRole", requirements, {s_changeRole});
	imtlic::IFeatureInfo::FeatureInfoPtr editAdministrationPtr = CreateFeature(s_editAdministration, requirements);
	editAdministrationPtr->InsertSubFeature(editUserPtr);
	editAdministrationPtr->InsertSubFeature(editRolePtr);

	imtlic::CIdentifiableFeatureInfo administration;
	FillFeature(administration, "/Administration", requirements);
	administration.InsertSubFeature(CreateFeature(s_viewAdministration, requirements, {s_viewUsers, s_viewRoles}));
	administration.InsertSubFeature(editAdministrationPtr);

	imtlic::CIdentifiableFeatureInfo revisions;
	FillFeature(revisions, s_revisionManagement, requirements);
	revisions.InsertSubFeature(CreateFeature(s_viewRevisions, requirements));
	revisions.InsertSubFeature(CreateFeature(s_exportRevision, requirements));

	imtlic::CIdentifiableFeatureInfo reports;
	FillFeature(reports, "/Reports", requirements);
	reports.InsertSubFeature(CreateFeature(s_reportsViewUsers, requirements));

	QVERIFY(productInfo.AddFeature("Administration", administration));
	QVERIFY(productInfo.AddFeature("RevisionManagement", revisions));
	QVERIFY(productInfo.AddFeature("Reports", reports));
}


QByteArrayList Sorted(QByteArrayList permissions)
{
	std::sort(permissions.begin(), permissions.end());

	return permissions;
}


QByteArrayList CollectImplied(const Requirements& requirements, const QByteArrayList& permissions)
{
	imtlic::CProductInfo productInfo;
	SetupProduct(productInfo, requirements);

	return Sorted(imtlic::CollectImpliedPermissions(productInfo, permissions));
}


class CTestRemoteAuthorizationControllerComp: public imtauthgql::CRemoteAuthorizationControllerComp
{
public:
	void SetResponse(const sdl::V1_0::imtauth::CSpaceAccessPayload& response)
	{
		m_response = response;
	}

protected:
	virtual sdl::V1_0::imtauth::CSpaceAccessPayload OnGetSpaceAccess(
				const sdl::V1_0::imtauth::CGetSpaceAccessGqlRequest&,
				const imtgql::CGqlRequest&,
				QString&) const override
	{
		return m_response;
	}

private:
	sdl::V1_0::imtauth::CSpaceAccessPayload m_response;
};


} // anonymous namespace


void CPermissionRequirementsTest::testLeafIncludesLeaf()
{
	const Requirements requirements{{s_changeUser, {s_viewUsers}}};

	QCOMPARE(CollectImplied(requirements, {s_changeUser}), QByteArrayList{s_viewUsers});
}


void CPermissionRequirementsTest::testIncludedPermissionDoesNotIncludeItsSource()
{
	const Requirements requirements{{s_changeUser, {s_viewUsers}}};

	QVERIFY(CollectImplied(requirements, {s_viewUsers}).isEmpty());
}


void CPermissionRequirementsTest::testInclusionIsTransitive()
{
	const Requirements requirements{
				{s_changeUser, {s_viewUsers}},
				{s_viewUsers, {s_viewRevisions}}};

	QCOMPARE(CollectImplied(requirements, {s_changeUser}), Sorted({s_viewUsers, s_viewRevisions}));
}


void CPermissionRequirementsTest::testRequirementCycleTerminates()
{
	const Requirements requirements{
				{s_changeUser, {s_viewUsers}},
				{s_viewUsers, {s_changeUser}}};

	QCOMPARE(CollectImplied(requirements, {s_changeUser}), QByteArrayList{s_viewUsers});
}


void CPermissionRequirementsTest::testGroupRequirementAppliesToItsLeaves()
{
	const Requirements requirements{{s_editUser, {s_viewUsers}}};

	QCOMPARE(CollectImplied(requirements, {s_removeUser}), QByteArrayList{s_viewUsers});
	QVERIFY(CollectImplied(requirements, {s_changeRole}).isEmpty());
}


void CPermissionRequirementsTest::testRequiredGroupGrantsAllItsLeaves()
{
	const Requirements requirements{{s_changeUser, {s_viewAdministration}}};

	QCOMPARE(CollectImplied(requirements, {s_changeUser}), Sorted({s_viewUsers, s_viewRoles}));
	QVERIFY(CollectImplied(requirements, {s_viewRoles}).isEmpty());
}


void CPermissionRequirementsTest::testGroupRequiringGroup()
{
	const Requirements requirements{{s_editAdministration, {s_viewAdministration}}};

	QCOMPARE(CollectImplied(requirements, {s_changeRole}), Sorted({s_viewUsers, s_viewRoles}));
	QVERIFY(CollectImplied(requirements, {s_viewUsers}).isEmpty());
}


void CPermissionRequirementsTest::testIncludedLeafBringsRequirementsOfItsGroup()
{
	const Requirements requirements{
				{s_editAdministration, {s_viewAdministration}},
				{s_viewAdministration, {s_viewRevisions}}};

	QCOMPARE(CollectImplied(requirements, {s_changeUser}), Sorted({s_viewUsers, s_viewRoles, s_viewRevisions}));
}


void CPermissionRequirementsTest::testRequirementOnOwnBranchIsIgnored()
{
	const Requirements requirements{
				{s_changeUser, {s_changeUser, s_editUser, "/Administration"}},
				{s_editUser, {s_changeUser}},
				{s_editAdministration, {s_editUser}}};

	QVERIFY(CollectImplied(requirements, {s_changeUser}).isEmpty());
	QVERIFY(CollectImplied(requirements, {s_removeUser}).isEmpty());
	QVERIFY(CollectImplied(requirements, {s_changeRole}).isEmpty());
}


void CPermissionRequirementsTest::testUnknownRequirementTargetIsIgnored()
{
	const Requirements requirements{{s_changeUser, {"/Administration/NoSuchPermission", "ViewUsers"}}};

	QVERIFY(CollectImplied(requirements, {s_changeUser}).isEmpty());
}


void CPermissionRequirementsTest::testUnknownPathIsNotResolvedByItsLastSegment()
{
	const Requirements requirements{{s_changeUser, {s_viewUsers}}};

	// "ChangeUser" exists, but not under "/Other": a path says which parent it belongs to.
	QVERIFY(CollectImplied(requirements, {"/Other/ChangeUser"}).isEmpty());
}


void CPermissionRequirementsTest::testNoPermissions()
{
	const Requirements requirements{{s_changeUser, {s_viewUsers}}};

	QVERIFY(CollectImplied(requirements, QByteArrayList()).isEmpty());
}


void CPermissionRequirementsTest::testRequirementsListDirectLeaves()
{
	const Requirements requirements{
				{s_editUser, {s_viewRevisions}},
				{s_changeUser, {s_viewAdministration}}};

	imtlic::CProductInfo productInfo;
	SetupProduct(productInfo, requirements);
	const imtlic::PermissionRequirements collected = imtlic::CollectPermissionRequirements(productInfo);

	QCOMPARE(Sorted(collected.value(s_changeUser)), Sorted({s_viewRevisions, s_viewUsers, s_viewRoles}));
	QCOMPARE(collected.value(s_removeUser), QByteArrayList{s_viewRevisions});
	QVERIFY(!collected.contains(s_changeRole));
}


void CPermissionRequirementsTest::testRequirementsListIsNotTransitive()
{
	const Requirements requirements{
				{s_changeUser, {s_viewUsers}},
				{s_viewUsers, {s_viewRevisions}}};

	imtlic::CProductInfo productInfo;
	SetupProduct(productInfo, requirements);
	const imtlic::PermissionRequirements collected = imtlic::CollectPermissionRequirements(productInfo);

	QCOMPARE(collected.value(s_changeUser), QByteArrayList{s_viewUsers});
	QCOMPARE(Sorted(imtlic::CollectImpliedPermissions(collected, {s_changeUser})), Sorted({s_viewUsers, s_viewRevisions}));
}


void CPermissionRequirementsTest::testMergedRootKeepsOwnSubFeatures()
{
	const QByteArray customersView = "/Administration/Directory/Customers/View";
	const QByteArray customersEdit = "/Administration/Directory/Customers/Edit";
	const QByteArray customersAdd = "/Administration/Directory/Customers/Edit/Add";
	const QByteArray usersView = "/Administration/Users/View";
	const QByteArray usersOwn = "/Administration/Users/Own";

	// The product declares Administration with its own directory and a leaf in the users of the authorization server.
	const Requirements requirements = {{customersEdit, {customersView}}};
	imtlic::IFeatureInfo::FeatureInfoPtr customersEditPtr = CreateFeature(customersEdit, requirements, {customersAdd});
	imtlic::IFeatureInfo::FeatureInfoPtr customersPtr = CreateFeature("/Administration/Directory/Customers", requirements, {customersView});
	customersPtr->InsertSubFeature(customersEditPtr);
	imtlic::IFeatureInfo::FeatureInfoPtr directoryPtr = CreateFeature("/Administration/Directory", requirements);
	directoryPtr->InsertSubFeature(customersPtr);

	imtlic::CIdentifiableFeatureInfo ownAdministration;
	FillFeature(ownAdministration, "/Administration", requirements);
	ownAdministration.InsertSubFeature(directoryPtr);
	ownAdministration.InsertSubFeature(CreateFeature("/Administration/Users", requirements, {usersOwn}));

	// The authorization server declares the same root with the users.
	imtlic::CIdentifiableFeatureInfo serverAdministration;
	FillFeature(serverAdministration, "/Administration", Requirements());
	serverAdministration.InsertSubFeature(CreateFeature("/Administration/Users", Requirements(), {usersView}));

	imtlic::MergeSubFeatures(ownAdministration, serverAdministration);

	imtlic::CProductInfo product;
	QVERIFY(product.AddFeature("Administration", serverAdministration));

	QCOMPARE(Sorted(imtlic::CollectProductPermissions(product)), Sorted({customersAdd, customersView, usersOwn, usersView}));
	QCOMPARE(imtlic::CollectImpliedPermissions(product, {customersAdd}), QByteArrayList({customersView}));
}


void CPermissionRequirementsTest::testProductTakesRequiredGroup()
{
	imtlic::CProductInfo catalog;
	SetupProduct(catalog, {
				{s_changeUser, {s_revisionManagement, "/Administration"}},
				{s_reportsViewUsers, {s_viewUsers}}});

	// Export is an optional part of the revisions feature.
	imtlic::CFeatureInfo* exportRevisionPtr = new imtlic::CFeatureInfo();
	FillFeature(*exportRevisionPtr, s_exportRevision, Requirements());
	exportRevisionPtr->SetOptional(true);

	imtlic::CIdentifiableFeatureInfo revisions;
	FillFeature(revisions, s_revisionManagement, Requirements());
	revisions.InsertSubFeature(CreateFeature(s_viewRevisions, Requirements()));
	revisions.InsertSubFeature(imtlic::IFeatureInfo::FeatureInfoPtr(exportRevisionPtr));

	imtbase::IObjectCollection* catalogPtr = catalog.GetFeatures();
	QVERIFY(catalogPtr->SetObjectData("RevisionManagement", revisions));

	const imtlicgql::ProductFeatureClosure closure = imtlicgql::CompleteProductFeatures(
				*catalogPtr,
				{"Administration"},
				imtlic::IProductInfo::OptionalFeatureInfos());

	QCOMPARE(closure.featureIds, QByteArrayList({"Administration", "RevisionManagement"}));
	QVERIFY(closure.unresolvedRequirements.isEmpty());
	QCOMPARE(closure.optionalFeatures.count(), 1);
	QCOMPARE(closure.optionalFeatures.first().featureId, QByteArrayLiteral("RevisionManagement"));
	QCOMPARE(closure.optionalFeatures.first().subFeatureIds, QByteArrayList{"ExportRevision"});
}


void CPermissionRequirementsTest::testImpliedPermissionsAreLimitedByTenant()
{
	imtlic::CProductInfo productInfo;
	SetupProduct(productInfo, {{s_changeUser, {s_viewAdministration}}});

	imtauth::CUserInfo userInfo;
	userInfo.SetLocalPermissions("Lisa", {s_changeUser});

	imtgql::CGqlContext gqlContext;
	gqlContext.SetProductId("Lisa");
	gqlContext.SetProductInfo(&productInfo);
	gqlContext.SetUserInfo(&userInfo);
	QCOMPARE(Sorted(gqlContext.GetImpliedPermissions()), Sorted({s_viewUsers, s_viewRoles}));

	gqlContext.SetTenantId("TenantA");
	gqlContext.SetTenantPermissions({s_changeUser, s_viewUsers});
	QCOMPARE(gqlContext.GetImpliedPermissions(), QByteArrayList{s_viewUsers});

	// An empty scope of an organization grants nothing
	gqlContext.SetTenantPermissions(QByteArrayList());
	QCOMPARE(gqlContext.GetImpliedPermissions(), QByteArrayList());
}


void CPermissionRequirementsTest::testImpliedPermissionsComeFromProductOfRequest()
{
	imtlic::CProductInfo productInfo;
	SetupProduct(productInfo, {{s_changeUser, {s_viewUsers}}});

	imtauth::CUserInfo userInfo;
	userInfo.SetLocalPermissions("OtherProduct", {s_changeUser});

	imtgql::CGqlContext gqlContext;
	gqlContext.SetProductId("Lisa");
	gqlContext.SetProductInfo(&productInfo);
	gqlContext.SetUserInfo(&userInfo);
	QVERIFY(gqlContext.GetImpliedPermissions().isEmpty());

	gqlContext.SetProductId("OtherProduct");
	QCOMPARE(gqlContext.GetImpliedPermissions(), QByteArrayList{s_viewUsers});
}


void CPermissionRequirementsTest::testBareIdIsNeverHeld()
{
	const QByteArrayList userPermissions{"ChangeUser"};

	QVERIFY(!imtauth::HasPermission(userPermissions, s_changeUser));
	QVERIFY(!imtauth::HasPermission(userPermissions, s_editUser));
	QVERIFY(!imtauth::HasPermission(userPermissions, QByteArrayLiteral("ChangeUser")));
}


void CPermissionRequirementsTest::testRequirementsBeforeTokenIntersection()
{
	imtlic::CProductInfo productInfo;
	SetupProduct(productInfo, {{s_changeUser, {s_viewUsers}}, {s_viewUsers, {s_viewRevisions}}});
	imtauth::CIdentifiableUserInfo user;
	user.SetLocalPermissions("Lisa", {s_changeUser});
	user.SetLocalPermissions("Other", {s_changeRole});
	imtgql::CGqlContext context;
	context.SetProductId("Lisa");
	context.SetProductInfo(&productInfo);
	context.SetUserInfo(&user);
	QVERIFY(imtauthgql::RestrictUserPermissions(context, {s_viewUsers}));
	QCOMPARE(context.GetUserInfo()->GetPermissions("Lisa"), QByteArrayList{s_viewUsers});
	QVERIFY(context.GetUserInfo()->GetPermissions("Other").isEmpty());
	QVERIFY(context.GetImpliedPermissions().isEmpty());
	QCOMPARE(context.GetPrincipalKind(), imtgql::IGqlContext::PK_USER);
}


void CPermissionRequirementsTest::testTokenBoundaryCannotExpand()
{
	imtlic::CProductInfo productInfo;
	SetupProduct(productInfo, {{s_changeUser, {s_viewUsers}}, {s_viewUsers, {s_viewRevisions}}});
	imtauth::CIdentifiableUserInfo user;
	user.SetLocalPermissions("Lisa", {s_changeUser});
	imtgql::CGqlContext context;
	context.SetProductId("Lisa");
	context.SetProductInfo(&productInfo);
	context.SetUserInfo(&user);
	QVERIFY(imtauthgql::RestrictUserPermissions(context, {s_viewUsers, s_viewRevisions}));
	QVERIFY(imtauthgql::RestrictUserPermissions(context, {s_changeUser, s_viewUsers}));
	QCOMPARE(context.GetUserInfo()->GetPermissions("Lisa"), QByteArrayList{s_viewUsers});
	QVERIFY(context.GetImpliedPermissions().isEmpty());
	QCOMPARE(context.GetPermissionBoundary(), QByteArrayList{s_viewUsers});
	QVERIFY(imtauthgql::RestrictUserPermissions(context, {}));
	QVERIFY(context.HasPermissionBoundary());
	QVERIFY(context.GetUserInfo()->GetPermissions("Lisa").isEmpty());
	QVERIFY(context.GetImpliedPermissions().isEmpty());
	QVERIFY(imtauthgql::RestrictUserPermissions(context, {s_changeUser}));
	QVERIFY(context.GetUserInfo()->GetPermissions("Lisa").isEmpty());
}


void CPermissionRequirementsTest::testSpaceAccessPermissionBoundariesApplyAfterExpansion()
{
	imtlic::CProductInfo productInfo;
	SetupProduct(productInfo, {{s_changeUser, {s_viewUsers}}});

	imtauthgql::ISpaceAccessProvider::SpaceAccess access;
	access.permissions = {s_changeUser};
	const QByteArrayList impliedPermissions = imtlic::CollectImpliedPermissions(productInfo, access.permissions);
	access.permissions += impliedPermissions;
	access.hasPermissionBoundary = true;
	access.permissionBoundary = {s_viewUsers};

	imtgql::CGqlContext context;
	context.SetPermissionBoundary({s_viewUsers});

	QCOMPARE(
				imtauthgql::CollectBoundedHeldPermissions(access, {s_viewUsers}, &context),
				QByteArrayList{s_viewUsers});

	access.permissionBoundary.clear();
	QVERIFY(imtauthgql::CollectBoundedHeldPermissions(access, {s_viewUsers}, &context).isEmpty());

	access.hasPermissionBoundary = false;
	context.SetPermissionBoundary({});
	QVERIFY(imtauthgql::CollectBoundedHeldPermissions(access, {s_viewUsers}, &context).isEmpty());
}


void CPermissionRequirementsTest::testSpaceAccessPermissionBoundariesIntersectForOrganizationUmbrella()
{
	imtauthgql::ISpaceAccessProvider::SpaceAccess access;
	access.organizationPermissions = {imtauth::s_organizationManagementPermission};
	access.hasPermissionBoundary = true;
	access.permissionBoundary = {imtauthgql::s_transferDocumentsPermission};

	imtgql::CGqlContext context;
	context.SetPermissionBoundary({imtauthgql::s_transferDocumentsPermission});

	QCOMPARE(
				imtauthgql::CollectBoundedHeldPermissions(access, {imtauthgql::s_transferDocumentsPermission}, &context),
				QByteArrayList{imtauthgql::s_transferDocumentsPermission});

	context.SetPermissionBoundary({imtauth::s_organizationManagementPermission});
	QVERIFY(imtauthgql::CollectBoundedHeldPermissions(access, {imtauthgql::s_transferDocumentsPermission}, &context).isEmpty());

	context.SetPermissionBoundary({imtauthgql::s_transferDocumentsPermission});
	access.permissionBoundary = {imtauth::s_organizationManagementPermission};
	QVERIFY(imtauthgql::CollectBoundedHeldPermissions(access, {imtauthgql::s_transferDocumentsPermission}, &context).isEmpty());

	access.hasPermissionBoundary = false;
	QCOMPARE(
				imtauthgql::CollectBoundedHeldPermissions(access, {imtauthgql::s_transferDocumentsPermission}, &context),
				QByteArrayList{imtauthgql::s_transferDocumentsPermission});

	imtgql::CGqlContext unboundedContext;
	QCOMPARE(
				imtauthgql::CollectBoundedHeldPermissions(access, {imtauthgql::s_transferDocumentsPermission}, &unboundedContext),
				QByteArrayList{imtauthgql::s_transferDocumentsPermission});
}


void CPermissionRequirementsTest::testRemoteSpaceAccessAppliesRequestBoundary()
{
	imtgql::CGqlContext* contextPtr = new imtgql::CGqlContext;
	imtgql::IGqlContextUniquePtr contextOwnerPtr(contextPtr);

	imtgql::CGqlRequest request;
	request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextOwnerPtr)));

	CTestRemoteAuthorizationControllerComp controller;
	sdl::V1_0::imtauth::CSpaceAccessPayload response;
	response.hasAccess = true;
	response.permissions.Emplace().FromList(QByteArrayList{s_changeUser, s_viewUsers});
	controller.SetResponse(response);

	imtauthgql::ISpaceAccessProvider::SpaceAccess access;
	access.hasPermissionBoundary = true;
	access.permissionBoundary = {s_viewUsers};
	QVERIFY(controller.GetSpaceAccess(request, "tenant", imtbase::TT_ORGANIZATION, access));
	QVERIFY(access.hasAccess);
	QVERIFY(!access.hasPermissionBoundary);
	QCOMPARE(access.permissions, (QByteArrayList{s_changeUser, s_viewUsers}));
	QCOMPARE(
				imtauthgql::CollectBoundedHeldPermissions(access, {}, request.GetRequestContext()),
				(QByteArrayList{s_changeUser, s_viewUsers}));
	QVERIFY(!request.GetRequestContext()->HasPermissionBoundary());

	contextPtr->SetPermissionBoundary({});
	QVERIFY(controller.GetSpaceAccess(request, "tenant", imtbase::TT_ORGANIZATION, access));
	QVERIFY(!access.hasPermissionBoundary);
	QVERIFY(imtauthgql::CollectBoundedHeldPermissions(access, {}, request.GetRequestContext()).isEmpty());
	QVERIFY(request.GetRequestContext()->HasPermissionBoundary());
	QVERIFY(request.GetRequestContext()->GetPermissionBoundary().isEmpty());

	contextPtr->SetPermissionBoundary({s_viewUsers});
	QVERIFY(controller.GetSpaceAccess(request, "tenant", imtbase::TT_ORGANIZATION, access));
	QVERIFY(!access.hasPermissionBoundary);
	QCOMPARE(
				imtauthgql::CollectBoundedHeldPermissions(access, {}, request.GetRequestContext()),
				QByteArrayList{s_viewUsers});
	QCOMPARE(request.GetRequestContext()->GetPermissionBoundary(), QByteArrayList{s_viewUsers});
}


void CPermissionRequirementsTest::testPrincipalAndBoundaryCopyReset()
{
	imtauth::CIdentifiableUserInfo service;
	service.SetLocalPermissions("Lisa", {s_viewUsers});
	imtgql::CGqlContext context;
	context.SetUserInfo(&service);
	context.SetPrincipalKind(imtgql::IGqlContext::PK_SERVICE);
	context.SetServerProductId("Sender");
	context.SetPermissionBoundary({});
	imtgql::CGqlContext copy;
	QVERIFY(copy.CopyFrom(context));
	QCOMPARE(copy.GetPrincipalKind(), imtgql::IGqlContext::PK_SERVICE);
	QCOMPARE(imtgql::GetSenderServerProductId(copy), QByteArray("Sender"));
	QVERIFY(copy.HasPermissionBoundary());
	QVERIFY(copy.GetPermissionBoundary().isEmpty());
	QVERIFY(copy.ResetData());
	QCOMPARE(copy.GetPrincipalKind(), imtgql::IGqlContext::PK_ANONYMOUS);
	QVERIFY(!copy.HasPermissionBoundary());
	QVERIFY(imtgql::GetSenderServerProductId(copy).isEmpty());
}


void CPermissionRequirementsTest::testOnlySessionTokenOpensSessions()
{
	auto createSessionToken = [](const QByteArray& userId){
		QJsonObject payload;
		payload["userId"] = QString::fromUtf8(userId);
		payload["sessionId"] = QStringLiteral("session");
		payload["exp"] = 4102444800.0;

		return "e30." + QJsonDocument(payload).toJson(QJsonDocument::Compact).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals) + ".signature";
	};
	auto isSessionTokenRequest = [](const QByteArray& token, const QByteArray& userId){
		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetToken(token);
		contextPtr->SetUserId(userId);
		imtgql::CGqlRequest request(imtgql::IGqlRequest::RT_MUTATION, "SelectTenant");
		request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));

		return imtauthgql::IsSessionTokenRequest(request);
	};

	QVERIFY(isSessionTokenRequest(createSessionToken("user"), "user"));

	// Personal access tokens, OAuth access tokens and server tokens are bounded: they open no session
	QVERIFY(!isSessionTokenRequest("imt_pat_0123456789abcdef", "user"));
	QVERIFY(!isSessionTokenRequest(imtauth::s_serverTokenPrefix + "0123456789abcdef", "user"));
	// The session of another user, and a request without user or token
	QVERIFY(!isSessionTokenRequest(createSessionToken("other"), "user"));
	QVERIFY(!isSessionTokenRequest(createSessionToken("user"), QByteArray()));
	QVERIFY(!isSessionTokenRequest(QByteArray(), "user"));

	imtgql::CGqlRequest requestWithoutContext(imtgql::IGqlRequest::RT_MUTATION, "SelectTenant");
	QVERIFY(!imtauthgql::IsSessionTokenRequest(requestWithoutContext));
}


void CPermissionRequirementsTest::testBareIdIsNeverRequested()
{
	const QByteArrayList userPermissions{s_changeUser};

	QVERIFY(imtauth::HasPermission(userPermissions, s_changeUser));
	QVERIFY(!imtauth::HasPermission(userPermissions, QByteArrayLiteral("ChangeUser")));
	QVERIFY(!imtauth::HasPermission(userPermissions, QByteArrayLiteral("EditUser")));
}


void CPermissionRequirementsTest::testBareIdIncludesNothing()
{
	const Requirements requirements{
				{s_viewUsers, {s_viewRevisions}},
				{s_reportsViewUsers, {s_exportRevision}}};

	QVERIFY(CollectImplied(requirements, {"ViewUsers"}).isEmpty());
	QCOMPARE(CollectImplied(requirements, {s_viewUsers}), QByteArrayList{s_viewRevisions});
}


void CPermissionRequirementsTest::testSameFeatureIdUnderAnotherParentIsAnotherPermission()
{
	const QByteArrayList userPermissions{s_viewUsers};

	QVERIFY(!imtauth::HasPermission(userPermissions, s_reportsViewUsers));
}


void CPermissionRequirementsTest::testDescendantPathSatisfiesParentPathCheck()
{
	const QByteArrayList userPermissions{s_changeUser};

	QVERIFY(imtauth::HasPermission(userPermissions, s_editUser));
	QVERIFY(imtauth::HasPermission(userPermissions, QByteArrayLiteral("/Administration")));
	QVERIFY(!imtauth::HasPermission(QByteArrayList{s_editUser}, s_changeUser));
}


void CPermissionRequirementsTest::testDescendantPathDoesNotCrossBranches()
{
	const QByteArrayList userPermissions{s_changeUser};

	QVERIFY(!imtauth::HasPermission(userPermissions, s_removeUser));
	QVERIFY(!imtauth::HasPermission(userPermissions, s_viewAdministration));
	QVERIFY(!imtauth::HasPermission(userPermissions, QByteArrayLiteral("/Administration/EditAdministration/EditUs")));
}


void CPermissionRequirementsTest::testPermissionPathMustNotBeWiderThanDeclared()
{
	const QByteArrayList declaredPermissions{"/Devices/ViewDeviceTickets", "/Support/ViewTickets"};

	QVERIFY(imtauth::IsPermissionPathDeclared(declaredPermissions, "/Devices/ViewDeviceTickets"));
	QVERIFY(imtauth::IsPermissionPathDeclared(declaredPermissions, "/Devices/ViewDeviceTickets/Assigned"));
	QVERIFY(!imtauth::IsPermissionPathDeclared(declaredPermissions, "/Devices"));
	QVERIFY(!imtauth::IsPermissionPathDeclared(declaredPermissions, "/Devices/ViewDevices"));
	QVERIFY(!imtauth::IsPermissionPathDeclared(QByteArrayList{"ViewDeviceTickets"}, "/Devices/ViewDeviceTickets"));
}


void CPermissionRequirementsTest::testIsPermissionSurvivesCopy()
{
	imtlic::CFeatureInfo sellableFeature;
	sellableFeature.SetFeatureId("AdvancedAnalytics");
	sellableFeature.SetIsPermission(false);

	imtlic::CFeatureInfo copiedFeature;
	QVERIFY(copiedFeature.CopyFrom(sellableFeature));

	QCOMPARE(copiedFeature.IsPermission(), false);
	QVERIFY(copiedFeature.IsEqual(sellableFeature));
}


I_ADD_TEST(CPermissionRequirementsTest);

