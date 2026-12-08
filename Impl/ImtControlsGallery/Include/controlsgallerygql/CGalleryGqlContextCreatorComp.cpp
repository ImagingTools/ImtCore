#include <controlsgallerygql/CGalleryGqlContextCreatorComp.h>


namespace controlsgallerygql
{


// public methods of CGalleryAdminUserInfo

// reimplemented (imtauth::IUserInfo)

bool CGalleryAdminUserInfo::IsAdmin() const
{
	return true;
}


// reimplemented (istd::IChangeable)

istd::IChangeableUniquePtr CGalleryAdminUserInfo::CloneMe(CompatibilityMode mode) const
{
	istd::IChangeableUniquePtr clonePtr(new CGalleryAdminUserInfo);
	if (clonePtr->CopyFrom(*this, mode)){
		return clonePtr;
	}

	return nullptr;
}


// public methods of CGalleryGqlContextCreatorComp

// reimplemented (imtgql::IGqlContextCreator)

imtgql::IGqlContextUniquePtr CGalleryGqlContextCreatorComp::CreateGqlContext(
			const imtgql::IGqlContext::Headers& headers,
			imtgql::IGqlContextCreator::ContextCreationError& error) const
{
	imtgql::IGqlContextUniquePtr gqlContextPtr = BaseClass::CreateGqlContext(headers, error);
	if (!gqlContextPtr.IsValid()){
		return gqlContextPtr;
	}

	CGalleryAdminUserInfo adminUserInfo;
	adminUserInfo.SetId(QByteArrayLiteral("admin"));
	adminUserInfo.SetName(QStringLiteral("admin"));

	// The context keeps its own copy of the user
	gqlContextPtr->SetUserInfo(&adminUserInfo);
	gqlContextPtr->SetUserId(adminUserInfo.GetId());

	return gqlContextPtr;
}


} // namespace controlsgallerygql


