#pragma once


// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtservergql/CSimpleGqlContextCreatorComp.h>


namespace controlsgallerygql
{


/**
	User of the gallery: an administrator, as the gallery has no authorization.
*/
class CGalleryAdminUserInfo: public imtauth::CIdentifiableUserInfo
{
public:
	typedef imtauth::CIdentifiableUserInfo BaseClass;

	// reimplemented (imtauth::IUserInfo)
	virtual bool IsAdmin() const override;

	// reimplemented (istd::IChangeable)
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
};


/**
	GraphQL context creator of the gallery.

	The gallery has no authorization, but the tag management needs a user to check the permissions
	against, so every request is made on behalf of the built-in administrator.
*/
class CGalleryGqlContextCreatorComp: public imtservergql::CSimpleGqlContextCreatorComp
{
public:
	typedef imtservergql::CSimpleGqlContextCreatorComp BaseClass;

	I_BEGIN_COMPONENT(CGalleryGqlContextCreatorComp);
	I_END_COMPONENT;

	// reimplemented (imtgql::IGqlContextCreator)
	virtual imtgql::IGqlContextUniquePtr CreateGqlContext(
				const imtgql::IGqlContext::Headers& headers,
				imtgql::IGqlContextCreator::ContextCreationError& error) const override;
};


} // namespace controlsgallerygql


