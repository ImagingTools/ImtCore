project(imtauthsdl LANGUAGES CXX)


include(${ACFDIR}/Config/CMake/StaticConfig.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCoreSdlCustomConfig.cmake)

add_custom_target(${PROJECT_NAME}-SDL-related-files SOURCES
			${CMAKE_CURRENT_LIST_DIR}/../1.0/Roles.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/Users.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/Groups.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/Authorization.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/Profile.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/Sessions.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/UserActions.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/PersonalAccessTokens.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/ServerTokens.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/ProductPermissionCatalog.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/ConnectedProducts.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/ConnectedProductCollectionDocumentService.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/Tenants.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/TenantCollectionDocumentService.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/Contracts.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/ContractCatalogs.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/TenantDirectory.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/UserConnections.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/ContractProposals.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/TenantMemberships.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/RoleCollectionDocumentService.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/GroupCollectionDocumentService.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/UserCollectionDocumentService.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/Permissions.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/Assignments.sdl
			)

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/Permissions.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/Assignments.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/Roles.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/Users.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/Groups.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/Authorization.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/Profile.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/Sessions.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/UserActions.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/ConnectedProducts.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/ConnectedProductCollectionDocumentService.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/ProductPermissionCatalog.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/ServerTokens.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/PersonalAccessTokens.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/Tenants.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/TenantCollectionDocumentService.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/Contracts.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/ContractCatalogs.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/TenantDirectory.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/UserConnections.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/ContractProposals.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/TenantMemberships.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/RoleCollectionDocumentService.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/GroupCollectionDocumentService.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/UserCollectionDocumentService.sdl"
			VERSION		"1.0")

