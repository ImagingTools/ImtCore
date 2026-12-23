cmake_minimum_required(VERSION 3.26)

project(ImtCore)


# Enable modern target-based architecture:
# find_package(IAcf) provides Acf::/AcfSln::/IAcf:: imported targets
set(ACF_MODERN_CMAKE ON)

if(NOT DEFINED IMTCOREDIR)
	get_filename_component(IMTCOREDIR "../.." ABSOLUTE BASE_DIR ${CMAKE_CURRENT_LIST_DIR})
endif()

include(${IMTCOREDIR}/Config/CMake/ImtCoreEnv.cmake)

message(VERBOSE "ImtCore ACFDIR_BUILD ${ACFDIR_BUILD}")

option(AUTOMATIC_DB_BACKUPS "Enable automatic database backups" ON)
option(BUILD_TESTING "Configures projects for testing" OFF)
option(IMT_BUILD_SDL_INTEGRATION_TESTS "Build the SDL generator integration tests (require BUILD_TESTING, USE_QTDB and IMT_BUILD_TOOLS_ONLY=OFF)" OFF)
option(USE_MDBX "Use 3rdParty/libmdbx" OFF)
option(USE_DUCK_DB "Use 3rdParty/libduckdb" OFF)

# Collect ImtCore libraries in their own export set so they are published as the
# ImtCore:: package. Read by StaticConfig.cmake / acf_register_library().
set(ACF_PACKAGE_NAME "ImtCore")

if(NOT DEFINED USE_GEO)
	set(USE_GEO ON)
endif()

if(NOT DEFINED USE_QTQML)
	set(USE_QTQML ON)
endif()

if(NOT DEFINED USE_QT3D)
	set(USE_QT3D ON)
endif()

if(NOT DEFINED USE_QTDB)
	set(USE_QTDB ON)
endif()

if(NOT DEFINED USE_EJ)
	set(USE_EJ ON)
endif()

if(NOT DEFINED USE_JQML_HOST)
	set(USE_JQML_HOST ON)
endif()

if(NOT DEFINED USE_MONGODB)
	set(USE_MONGODB OFF)
endif()

find_package("Qt${QT_VERSION_MAJOR}" COMPONENTS Core Concurrent Gui Network PrintSupport Sql Svg Xml WebSockets Widgets REQUIRED)
if(QT_VERSION_MAJOR EQUAL 6)
	find_package("Qt${QT_VERSION_MAJOR}" COMPONENTS Core5Compat REQUIRED)
endif()

if(USE_GEO)
	find_package("Qt${QT_VERSION_MAJOR}" COMPONENTS Positioning REQUIRED)

	if(QT_VERSION_MAJOR EQUAL 5)
		find_package("Qt${QT_VERSION_MAJOR}" COMPONENTS Location REQUIRED)
	endif()
endif()

if(USE_QTQML)
	find_package("Qt${QT_VERSION_MAJOR}" COMPONENTS Qml QuickControls2 QuickWidgets REQUIRED)
endif()

if(USE_QT3D)
	find_package("Qt${QT_VERSION_MAJOR}" COMPONENTS OpenGL OpenGLWidgets REQUIRED)
endif()

if(BUILD_TESTING)
	find_package("Qt${QT_VERSION_MAJOR}" COMPONENTS Test REQUIRED)
endif()

if(UNIX AND NOT APPLE AND (NOT CMAKE_SHARED_LINKER_FLAGS MATCHES "-Wl,--no-undefined"))
	set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -Wl,--no-undefined")
endif()

set(INCLUDE_DIR "${IMTCOREDIR}/Include")
set(IMPL_DIR	"${IMTCOREDIR}/Impl")
set(QML_DIR		"${IMTCOREDIR}/Qml")
set(SDL_DIR		"${IMTCOREDIR}/Sdl")
set(TESTS_DIR	"${IMTCOREDIR}/Tests")
set(AUX_INCLUDE_DIR "${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles")

#------ Required libs ------
add_subdirectory("${INCLUDE_DIR}/imtcore/CMake" "${AUX_INCLUDE_DIR}/imtcore")
add_subdirectory("${INCLUDE_DIR}/imtbase/CMake" "${AUX_INCLUDE_DIR}/imtbase")

add_subdirectory("${INCLUDE_DIR}/imtdesign/CMake" "${AUX_INCLUDE_DIR}/imtdesign")
add_subdirectory("${IMPL_DIR}/ImtDesignPck/CMake" "${AUX_INCLUDE_DIR}/ImtDesignPck")
add_dependencies(ImtDesignPck imtdesign)

add_subdirectory("${INCLUDE_DIR}/imtfile/CMake" "${AUX_INCLUDE_DIR}/imtfile")

add_subdirectory("${INCLUDE_DIR}/imtddl/CMake" "${AUX_INCLUDE_DIR}/imtddl")
add_subdirectory("${IMPL_DIR}/ImtDdlPck/CMake" "${AUX_INCLUDE_DIR}/ImtDdlPck")
add_dependencies(ImtDdlPck imtddl)

#------ DesignToken ------
add_subdirectory("${IMPL_DIR}/DesignTokenCreatorExe/CMake" "${AUX_INCLUDE_DIR}/DesignTokenCreator")
add_dependencies(DesignTokenCreator imtdesign ImtDesignPck)
imt_chain_windeploy_target(DesignTokenCreator)

#------ DDLCodeCreator ------
add_subdirectory("${IMPL_DIR}/DdlCodeCreatorExe/CMake" "${AUX_INCLUDE_DIR}/DdlCodeCreator")
add_dependencies(DdlCodeCreator imtddl ImtDdlPck)
imt_chain_windeploy_target(DdlCodeCreator)

#------ Secret store tool ------
add_subdirectory("${IMPL_DIR}/SecretStoreToolExe/CMake" "${AUX_INCLUDE_DIR}/SecretStoreTool")
add_dependencies(SecretStoreTool imtcrypt ImtCryptPck)
imt_chain_windeploy_target(SecretStoreTool)

#------ SDL tool ------
add_subdirectory("${INCLUDE_DIR}/imtsdl/CMake" "${AUX_INCLUDE_DIR}/imtsdl")
add_subdirectory("${IMPL_DIR}/ImtSdlPck/CMake" "${AUX_INCLUDE_DIR}/ImtSdlPck")
add_dependencies(ImtSdlPck imtsdl imtfile imtbase)

add_subdirectory("${INCLUDE_DIR}/imtsdlgenqml/CMake" "${AUX_INCLUDE_DIR}/imtsdlgenqml")
add_subdirectory("${IMPL_DIR}/ImtSdlGenQmlPck/CMake" "${AUX_INCLUDE_DIR}/ImtSdlGenQmlPck")
add_dependencies(ImtSdlGenQmlPck imtsdlgenqml imtsdl imtfile imtbase)

add_subdirectory("${INCLUDE_DIR}/imtsdlgencpp/CMake" "${AUX_INCLUDE_DIR}/imtsdlgencpp")
add_subdirectory("${IMPL_DIR}/ImtSdlGenCppPck/CMake" "${AUX_INCLUDE_DIR}/ImtSdlGenCppPck")
add_dependencies(ImtSdlGenCppPck imtsdl imtsdlgencpp imtsdlgenqml imtfile imtbase)

add_subdirectory("${IMPL_DIR}/ImtCorePck/CMake" "${AUX_INCLUDE_DIR}/ImtCorePck")
add_dependencies(ImtCorePck imtbase imtfile)

add_subdirectory("${IMPL_DIR}/SdlCodeGeneratorExe/CMake" "${AUX_INCLUDE_DIR}/SdlCodeGenerator")
add_dependencies(SdlCodeGenerator ImtCorePck ImtSdlPck ImtSdlGenCppPck ImtSdlGenQmlPck)
imt_chain_windeploy_target(SdlCodeGenerator)

#------ SDL tool tests ------
if(IMT_BUILD_SDL_INTEGRATION_TESTS AND NOT (BUILD_TESTING AND USE_QTDB AND NOT IMT_BUILD_TOOLS_ONLY))
	message(WARNING "IMT_BUILD_SDL_INTEGRATION_TESTS requires BUILD_TESTING=ON, USE_QTDB=ON and IMT_BUILD_TOOLS_ONLY=OFF. The SDL integration tests are skipped")
endif()

if (BUILD_TESTING)
	add_subdirectory("${INCLUDE_DIR}/imtsdlgencpp/Test/CMake" "${AUX_INCLUDE_DIR}/ImtSdlGenCppTest")
	imt_chain_windeploy_target(ImtSdlGenTest)
	add_subdirectory("${INCLUDE_DIR}/imtsdlgenqml/Test/CMake" "${AUX_INCLUDE_DIR}/ImtSdlGenQmlTest")
	imt_chain_windeploy_target(ImtSdlGenQmlTest)
endif()

#------ OpenAPI ------
add_subdirectory("${INCLUDE_DIR}/imtoas/CMake" "${AUX_INCLUDE_DIR}/imtoas")
add_subdirectory("${IMPL_DIR}/ImtOasPck/CMake" "${AUX_INCLUDE_DIR}/ImtOasPck")
add_subdirectory("${IMPL_DIR}/OasCodeGeneratorExe/CMake" "${AUX_INCLUDE_DIR}/OasCodeGeneratorExe")
imt_chain_windeploy_target(OasCodeGeneratorExe)

if(NOT IMT_BUILD_TOOLS_ONLY)
	#-------- SDL generated libraries --------
	add_subdirectory("${SDL_DIR}/imtbase/CMake" "${AUX_INCLUDE_DIR}/imtbasesdl")
	add_dependencies(imtbasesdl SdlCodeGenerator)

	add_subdirectory("${SDL_DIR}/imt2d/CMake" "${AUX_INCLUDE_DIR}/imt2dsdl")
	add_dependencies(imt2dsdl imtcolorsdl)

	add_subdirectory("${SDL_DIR}/imtcolor/CMake" "${AUX_INCLUDE_DIR}/imtcolorsdl")
	add_dependencies(imtcolorsdl imtbasesdl)

	add_subdirectory("${SDL_DIR}/imtauth/CMake" "${AUX_INCLUDE_DIR}/imtauthsdl")
	add_dependencies(imtauthsdl imtbasesdl)

	add_subdirectory("${SDL_DIR}/imtlic/CMake" "${AUX_INCLUDE_DIR}/imtlicsdl")
	add_dependencies(imtlicsdl imtbasesdl)

	add_subdirectory("${SDL_DIR}/imtapp/CMake" "${AUX_INCLUDE_DIR}/imtappsdl")
	add_dependencies(imtappsdl imtbasesdl)

	add_subdirectory("${SDL_DIR}/imtpay/CMake" "${AUX_INCLUDE_DIR}/imtpaysdl")
	add_dependencies(imtpaysdl imtbasesdl)

	add_subdirectory("${SDL_DIR}/imtchat/CMake" "${AUX_INCLUDE_DIR}/imtchatsdl")
	add_dependencies(imtchatsdl imtbasesdl)

	add_subdirectory("${SDL_DIR}/imttag/CMake" "${AUX_INCLUDE_DIR}/imttagsdl")
	add_dependencies(imttagsdl imtbasesdl)

	if(USE_QTDB)
		add_subdirectory("${SDL_DIR}/imtdesk/CMake" "${AUX_INCLUDE_DIR}/imtdesksdl")
		add_dependencies(imtdesksdl imtbasesdl)

		add_subdirectory("${SDL_DIR}/imtnotify/CMake" "${AUX_INCLUDE_DIR}/imtnotifysdl")
		add_dependencies(imtnotifysdl imtbasesdl)
	endif()

	#-------- Libraries --------
	add_subdirectory("${INCLUDE_DIR}/imtaccount/CMake"		"${AUX_INCLUDE_DIR}/imtaccount")
	add_subdirectory("${INCLUDE_DIR}/imtauth/CMake"			"${AUX_INCLUDE_DIR}/imtauth")
	add_subdirectory("${INCLUDE_DIR}/imtapp/CMake"			"${AUX_INCLUDE_DIR}/imtapp")
	add_subdirectory("${INCLUDE_DIR}/imtcrypt/CMake"		"${AUX_INCLUDE_DIR}/imtcrypt")
	add_subdirectory("${INCLUDE_DIR}/imtsettings/CMake"	"${AUX_INCLUDE_DIR}/imtsettings")
	add_subdirectory("${INCLUDE_DIR}/imtdesk/CMake"			"${AUX_INCLUDE_DIR}/imtdesk")
	add_subdirectory("${INCLUDE_DIR}/imttag/CMake"			"${AUX_INCLUDE_DIR}/imttag")
	add_subdirectory("${INCLUDE_DIR}/imtdev/CMake"			"${AUX_INCLUDE_DIR}/imtdev")
	add_subdirectory("${INCLUDE_DIR}/imtdevgui/CMake"		"${AUX_INCLUDE_DIR}/imtdevgui")
	add_subdirectory("${INCLUDE_DIR}/imtdoc/CMake"			"${AUX_INCLUDE_DIR}/imtdoc")
	add_subdirectory("${INCLUDE_DIR}/imthype/CMake"			"${AUX_INCLUDE_DIR}/imthype")
	add_subdirectory("${INCLUDE_DIR}/imthypegui/CMake"		"${AUX_INCLUDE_DIR}/imthypegui")
	add_subdirectory("${INCLUDE_DIR}/imtlic/CMake"			"${AUX_INCLUDE_DIR}/imtlic")
	add_subdirectory("${INCLUDE_DIR}/imtlog/CMake"			"${AUX_INCLUDE_DIR}/imtlog")
	add_subdirectory("${INCLUDE_DIR}/imtloggui/CMake"		"${AUX_INCLUDE_DIR}/imtloggui")
	add_subdirectory("${INCLUDE_DIR}/imtmail/CMake"			"${AUX_INCLUDE_DIR}/imtmail")
	add_subdirectory("${INCLUDE_DIR}/imtrepo/CMake"			"${AUX_INCLUDE_DIR}/imtrepo")
	add_subdirectory("${INCLUDE_DIR}/imtreport/CMake"		"${AUX_INCLUDE_DIR}/imtreport")
	add_subdirectory("${INCLUDE_DIR}/imtreportgui/CMake"	"${AUX_INCLUDE_DIR}/imtreportgui")
	add_subdirectory("${INCLUDE_DIR}/imtwidgets/CMake"		"${AUX_INCLUDE_DIR}/imtwidgets")
	add_subdirectory("${INCLUDE_DIR}/imtzip/CMake"			"${AUX_INCLUDE_DIR}/imtzip")

	add_subdirectory("${INCLUDE_DIR}/imtclientgql/CMake" "${AUX_INCLUDE_DIR}/imtclientgql")
	add_dependencies(imtclientgql imtbasesdl imtappsdl)

	add_subdirectory("${INCLUDE_DIR}/imtcol/CMake" "${AUX_INCLUDE_DIR}/imtcol")
	add_dependencies(imtcol imtbasesdl)

	add_subdirectory("${INCLUDE_DIR}/imtgui/CMake" "${AUX_INCLUDE_DIR}/imtgui")
	add_dependencies(imtgui DesignTokenCreator)

	add_subdirectory("${INCLUDE_DIR}/imtlicgui/CMake" "${AUX_INCLUDE_DIR}/imtlicgui")
	add_dependencies(imtlicgui DesignTokenCreator)

	add_subdirectory("${INCLUDE_DIR}/imtlicgql/CMake" "${AUX_INCLUDE_DIR}/imtlicgql")
	add_dependencies(imtlicgql imtlicsdl)

	add_subdirectory("${INCLUDE_DIR}/imtstyle/CMake" "${AUX_INCLUDE_DIR}/imtstyle")
	add_dependencies(imtstyle DesignTokenCreator)

	if(USE_MONGODB)
		add_subdirectory("${INCLUDE_DIR}/imtmongo/CMake" "${AUX_INCLUDE_DIR}/imtmongo")
	endif()

	if(USE_EJ)
		add_subdirectory("${INCLUDE_DIR}/imtej/CMake" "${AUX_INCLUDE_DIR}/imtej")
	endif()

	if(USE_QT3D)
		add_subdirectory("${INCLUDE_DIR}/imt3d/CMake" "${AUX_INCLUDE_DIR}/imt3d")
		add_subdirectory("${INCLUDE_DIR}/imt3dview/CMake" "${AUX_INCLUDE_DIR}/imt3dview")

		add_subdirectory("${INCLUDE_DIR}/imt3dgui/CMake" "${AUX_INCLUDE_DIR}/imt3dgui")
		add_dependencies(imt3dgui DesignTokenCreator)

		if(BUILD_TESTING)
			add_subdirectory("${INCLUDE_DIR}/imt3d/Test/CMake" "${AUX_INCLUDE_DIR}/imt3d/Test")
		endif()
	endif()

	if(USE_QTDB)
		add_subdirectory("${INCLUDE_DIR}/imtauthdb/CMake"	"${AUX_INCLUDE_DIR}/imtauthdb")
		add_subdirectory("${INCLUDE_DIR}/imtassistdb/CMake"	"${AUX_INCLUDE_DIR}/imtassistdb")
		add_subdirectory("${INCLUDE_DIR}/imtchat/CMake"		"${AUX_INCLUDE_DIR}/imtchat")
		add_subdirectory("${INCLUDE_DIR}/imtchatdb/CMake"	"${AUX_INCLUDE_DIR}/imtchatdb")
		add_subdirectory("${INCLUDE_DIR}/imtcom/CMake"		"${AUX_INCLUDE_DIR}/imtcom")
		add_subdirectory("${INCLUDE_DIR}/imtdb/CMake"		"${AUX_INCLUDE_DIR}/imtdb")
		add_subdirectory("${INCLUDE_DIR}/imtdbgql/CMake"	"${AUX_INCLUDE_DIR}/imtdbgql")
		add_subdirectory("${INCLUDE_DIR}/imtdeskdb/CMake"	"${AUX_INCLUDE_DIR}/imtdeskdb")
		add_subdirectory("${INCLUDE_DIR}/imttagdb/CMake"	"${AUX_INCLUDE_DIR}/imttagdb")
		add_subdirectory("${INCLUDE_DIR}/imtnotify/CMake"	"${AUX_INCLUDE_DIR}/imtnotify")
		add_subdirectory("${INCLUDE_DIR}/imtnotifydb/CMake"	"${AUX_INCLUDE_DIR}/imtnotifydb")
		add_subdirectory("${INCLUDE_DIR}/imthttp/CMake"		"${AUX_INCLUDE_DIR}/imthttp")
		add_subdirectory("${INCLUDE_DIR}/imtgql/CMake"		"${AUX_INCLUDE_DIR}/imtgql")
		add_subdirectory("${INCLUDE_DIR}/imthypedb/CMake"	"${AUX_INCLUDE_DIR}/imthypedb")
		add_subdirectory("${INCLUDE_DIR}/imtrest/CMake"		"${AUX_INCLUDE_DIR}/imtrest")
		add_subdirectory("${INCLUDE_DIR}/imtassist/CMake"		"${AUX_INCLUDE_DIR}/imtassist")

		add_subdirectory("${INCLUDE_DIR}/imtauthgql/CMake" "${AUX_INCLUDE_DIR}/imtauthgql")
		add_dependencies(imtauthgql imtauthsdl imtlicsdl)

		add_subdirectory("${INCLUDE_DIR}/imtdbgui/CMake" "${AUX_INCLUDE_DIR}/imtdbgui")
		add_dependencies(imtdbgui DesignTokenCreator)

		add_subdirectory("${INCLUDE_DIR}/imtguigql/CMake" "${AUX_INCLUDE_DIR}/imtguigql")
		add_dependencies(imtguigql DesignTokenCreator)

		add_subdirectory("${INCLUDE_DIR}/imtserverapp/CMake" "${AUX_INCLUDE_DIR}/imtserverapp")
		add_dependencies(imtserverapp imtbasesdl)

		add_subdirectory("${INCLUDE_DIR}/imtservergql/CMake" "${AUX_INCLUDE_DIR}/imtservergql")
		add_dependencies(imtservergql imtappsdl)

		if(BUILD_TESTING AND IMT_BUILD_SDL_INTEGRATION_TESTS)
			add_subdirectory("${INCLUDE_DIR}/imtsdlgencpp/Test/Integration/CMake" "${AUX_INCLUDE_DIR}/ImtSdlGenIntegrationTest")
			imt_chain_windeploy_target(ImtSdlGenIntegrationTest)
		endif()

		if(USE_DUCK_DB)
			add_subdirectory("${INCLUDE_DIR}/imtduckdb/CMake"	"${AUX_INCLUDE_DIR}/imtduckdb")
			add_subdirectory("${INCLUDE_DIR}/imtcache/CMake"	"${AUX_INCLUDE_DIR}/imtcache")
		endif()

		if(USE_GEO)
			add_subdirectory("${INCLUDE_DIR}/imtgeo/CMake" "${AUX_INCLUDE_DIR}/imtgeo")
		endif()
	endif()

	add_subdirectory("${INCLUDE_DIR}/imt2d/CMake" "${AUX_INCLUDE_DIR}/imt2d")
	add_dependencies(imt2d imt2dsdl)

	if(BUILD_TESTING)
		add_subdirectory("${INCLUDE_DIR}/imt2d/Test/CMake" "${AUX_INCLUDE_DIR}/imt2d/Test")
	endif()

	if(USE_QTDB)
		add_subdirectory("${INCLUDE_DIR}/imtservice/CMake" "${AUX_INCLUDE_DIR}/imtservice")
	endif()

	if(USE_MDBX)
		add_subdirectory("${INCLUDE_DIR}/imtmdbx/CMake" "${AUX_INCLUDE_DIR}/imtmdbx")
	endif()

	#-------- Qml --------
	if(USE_QTQML)
		if(USE_QTDB)
			add_subdirectory("${INCLUDE_DIR}/imtauthgui/CMake" "${AUX_INCLUDE_DIR}/imtauthgui")
			add_dependencies(imtauthgui DesignTokenCreator)
		endif()

		add_subdirectory("${INCLUDE_DIR}/imtchatgql/CMake" "${AUX_INCLUDE_DIR}/imtchatgql")
		add_dependencies(imtchatgql imtchatsdl)

		if(USE_QTDB)
			add_subdirectory("${INCLUDE_DIR}/imtassistgql/CMake" "${AUX_INCLUDE_DIR}/imtassistgql")
			add_dependencies(imtassistgql imtassist imtbasesdl)
		endif()

		if(USE_QTDB)
			add_subdirectory("${INCLUDE_DIR}/imtdeskgql/CMake" "${AUX_INCLUDE_DIR}/imtdeskgql")
			add_dependencies(imtdeskgql imtdesksdl)

			add_subdirectory("${INCLUDE_DIR}/imttaggql/CMake" "${AUX_INCLUDE_DIR}/imttaggql")
			add_dependencies(imttaggql imttagsdl)

			add_subdirectory("${INCLUDE_DIR}/imtnotifygql/CMake" "${AUX_INCLUDE_DIR}/imtnotifygql")
			add_dependencies(imtnotifygql imtnotifysdl)

			add_subdirectory("${INCLUDE_DIR}/imt2dgql/CMake" "${AUX_INCLUDE_DIR}/imt2dgql")
			add_dependencies(imt2dgql imt2d imt2dsdl)
		endif()

		add_subdirectory("${INCLUDE_DIR}/imtqml/CMake" "${AUX_INCLUDE_DIR}/imtqml")
		add_dependencies(imtqml imtbasesdl)

		add_subdirectory("${INCLUDE_DIR}/imtstylecontrolsqml/CMake" "${AUX_INCLUDE_DIR}/imtstylecontrolsqml")

		# QML libraries
		add_subdirectory("${QML_DIR}/imtauthgui/CMake"		"${AUX_INCLUDE_DIR}/imtauthguiqml")
		add_subdirectory("${QML_DIR}/imtchatgui/CMake"		"${AUX_INCLUDE_DIR}/imtchatguiqml")
		add_subdirectory("${QML_DIR}/imtassistgui/CMake"	"${AUX_INCLUDE_DIR}/imtassistguiqml")
		add_subdirectory("${QML_DIR}/imtcolgui/CMake"		"${AUX_INCLUDE_DIR}/imtcolguiqml")
		add_subdirectory("${QML_DIR}/imtcontrols/CMake"		"${AUX_INCLUDE_DIR}/imtcontrolsqml")
		add_subdirectory("${QML_DIR}/imtdeskgui/CMake"		"${AUX_INCLUDE_DIR}/imtdeskguiqml")
		add_subdirectory("${QML_DIR}/imttaggui/CMake"		"${AUX_INCLUDE_DIR}/imttagguiqml")
		add_subdirectory("${QML_DIR}/imtnotifygui/CMake"	"${AUX_INCLUDE_DIR}/imtnotifyguiqml")
		add_subdirectory("${QML_DIR}/imtdocgui/CMake"		"${AUX_INCLUDE_DIR}/imtdocguiqml")
		add_subdirectory("${QML_DIR}/imtgeogui/CMake"		"${AUX_INCLUDE_DIR}/imtgeoguiqml")
		add_subdirectory("${QML_DIR}/imtgui/CMake"			"${AUX_INCLUDE_DIR}/imtguiqml")
		add_subdirectory("${QML_DIR}/imtguigql/CMake"		"${AUX_INCLUDE_DIR}/imtguigqlqml")
		add_subdirectory("${QML_DIR}/imtlicgui/CMake"		"${AUX_INCLUDE_DIR}/imtlicguiqml")
	endif()

	#-------- Packages --------
	if(NOT ANDROID)
		add_subdirectory("${IMPL_DIR}/ImtAppPck/CMake" "${AUX_INCLUDE_DIR}/ImtAppPck")
		add_dependencies(ImtAppPck imtapp)

		add_subdirectory("${IMPL_DIR}/ImtMailPck/CMake" "${AUX_INCLUDE_DIR}/ImtMailPck")
		add_dependencies(ImtMailPck imtmail)

		add_subdirectory("${IMPL_DIR}/ImtDevPck/CMake" "${AUX_INCLUDE_DIR}/ImtDevPck")
		add_dependencies(ImtDevPck imtbase imtdev)

		add_subdirectory("${IMPL_DIR}/ImtDevGuiPck/CMake" "${AUX_INCLUDE_DIR}/ImtDevGuiPck")
		add_dependencies(ImtDevGuiPck imtbase imtdevgui)

		add_subdirectory("${IMPL_DIR}/ImtDocPck/CMake" "${AUX_INCLUDE_DIR}/ImtDocPck")
		add_dependencies(ImtDocPck imtdoc)

		add_subdirectory("${IMPL_DIR}/ImtStylePck/CMake" "${AUX_INCLUDE_DIR}/ImtStylePck")
		add_dependencies(ImtStylePck imtstyle DesignTokenCreator)

		add_subdirectory("${IMPL_DIR}/ImtAccountPck/CMake" "${AUX_INCLUDE_DIR}/ImtAccountPck")
		add_dependencies(ImtAccountPck imtbase imtaccount)

		add_subdirectory("${IMPL_DIR}/ImtAuthPck/CMake" "${AUX_INCLUDE_DIR}/ImtAuthPck")
		add_dependencies(ImtAuthPck imtbase imtauth)

		add_subdirectory("${IMPL_DIR}/ImtDeskPck/CMake" "${AUX_INCLUDE_DIR}/ImtDeskPck")
		add_dependencies(ImtDeskPck imtbase imtdesk)

		add_subdirectory("${IMPL_DIR}/ImtTagPck/CMake" "${AUX_INCLUDE_DIR}/ImtTagPck")
		add_dependencies(ImtTagPck imtbase imttag)

		if(USE_QTQML AND USE_QTDB)
			add_subdirectory("${IMPL_DIR}/ImtAuthGuiPck/CMake" "${AUX_INCLUDE_DIR}/ImtAuthGuiPck")
			add_dependencies(ImtAuthGuiPck imtbase imtaccount imtauth imtauthgui imtgui)
		endif()

		if(USE_MDBX)
			add_subdirectory("${IMPL_DIR}/ImtMdbxPck/CMake" "${AUX_INCLUDE_DIR}/ImtMdbxPck")
			add_dependencies(ImtMdbxPck imtmdbx)
		endif()

		add_subdirectory("${IMPL_DIR}/ImtLicensePck/CMake" "${AUX_INCLUDE_DIR}/ImtLicensePck")
		add_dependencies(ImtLicensePck imtbase imtlic)

		add_subdirectory("${IMPL_DIR}/ImtLicenseGuiPck/CMake" "${AUX_INCLUDE_DIR}/ImtLicenseGuiPck")
		add_dependencies(ImtLicenseGuiPck imtbase imtlic imtlicgui)

		add_subdirectory("${IMPL_DIR}/ImtCryptPck/CMake" "${AUX_INCLUDE_DIR}/ImtCryptPck")
		add_dependencies(ImtCryptPck imtbase imtcrypt)

		add_subdirectory("${IMPL_DIR}/ImtSettingsPck/CMake" "${AUX_INCLUDE_DIR}/ImtSettingsPck")
		add_dependencies(ImtSettingsPck imtsettings)

		add_subdirectory("${IMPL_DIR}/ImtReportGuiPck/CMake" "${AUX_INCLUDE_DIR}/ImtReportGuiPck")
		add_dependencies(ImtReportGuiPck imtreport imtreportgui)

		add_subdirectory("${IMPL_DIR}/ImtRepoPck/CMake" "${AUX_INCLUDE_DIR}/ImtRepoPck")
		add_dependencies(ImtRepoPck imtbase imtrepo)

		add_subdirectory("${IMPL_DIR}/ImtReportPck/CMake" "${AUX_INCLUDE_DIR}/ImtReportPck")
		add_dependencies(ImtReportPck imtbase imtreport)

		add_subdirectory("${IMPL_DIR}/ImtCoreLoc/CMake" "${AUX_INCLUDE_DIR}/ImtCoreLoc")

		add_subdirectory("${IMPL_DIR}/ImtLogPck/CMake" "${AUX_INCLUDE_DIR}/ImtLogPck")
		add_dependencies(ImtLogPck imtbase imtlog)

		add_subdirectory("${IMPL_DIR}/ImtZipPck/CMake" "${AUX_INCLUDE_DIR}/ImtZipPck")
		add_dependencies(ImtZipPck imtzip)
		imt_chain_windeploy_target(ImtZipPck)

		add_subdirectory("${IMPL_DIR}/ImtFilePck/CMake" "${AUX_INCLUDE_DIR}/ImtFilePck")
		add_dependencies(ImtFilePck imtbase imtfile)

		add_subdirectory("${IMPL_DIR}/ImtColPck/CMake" "${AUX_INCLUDE_DIR}/ImtColPck")
		add_dependencies(ImtColPck imtbase imtcol)

		add_subdirectory("${IMPL_DIR}/ImtHypePck/CMake" "${AUX_INCLUDE_DIR}/ImtHypePck")
		add_dependencies(ImtHypePck imtbase imthype)

		add_subdirectory("${IMPL_DIR}/ImtHypeGuiPck/CMake" "${AUX_INCLUDE_DIR}/ImtHypeGuiPck")
		add_dependencies(ImtHypeGuiPck imtwidgets imtgui imthype imthypegui)

		if(USE_MONGODB AND USE_QTDB)
			add_subdirectory("${IMPL_DIR}/ImtMongoPck/CMake" "${AUX_INCLUDE_DIR}/ImtMongoPck")
			add_dependencies(ImtMongoPck imtmongo imtdb)
			imt_chain_windeploy_target(ImtMongoPck)
		endif()

		if(USE_EJ)
			add_subdirectory("${IMPL_DIR}/ImtEjPck/CMake" "${AUX_INCLUDE_DIR}/ImtEjPck")
			add_dependencies(ImtEjPck imtej)
		endif()

		if(USE_QTDB)
			add_subdirectory("${IMPL_DIR}/ImtAuthDbPck/CMake" "${AUX_INCLUDE_DIR}/ImtAuthDbPck")
			add_dependencies(ImtAuthDbPck imtbase imtdb imtauth imtaccount imtlic imtauthdb)

			add_subdirectory("${IMPL_DIR}/ImtChatPck/CMake" "${AUX_INCLUDE_DIR}/ImtChatPck")
			add_dependencies(ImtChatPck imtbase imtchat)

			add_subdirectory("${IMPL_DIR}/ImtAssistPck/CMake" "${AUX_INCLUDE_DIR}/ImtAssistPck")
			add_dependencies(ImtAssistPck imtassist imtrest)

			add_subdirectory("${IMPL_DIR}/ImtDatabasePck/CMake" "${AUX_INCLUDE_DIR}/ImtDatabasePck")
			add_dependencies(ImtDatabasePck imtbase imtauth imtaccount imtcol imtdb)
			imt_chain_windeploy_target(ImtDatabasePck)

			if(USE_DUCK_DB)
				add_subdirectory("${IMPL_DIR}/ImtDuckDbPck/CMake" "${AUX_INCLUDE_DIR}/ImtDuckDbPck")
				add_dependencies(ImtDuckDbPck imtduckdb)
				imt_chain_windeploy_target(ImtDuckDbPck)

				add_subdirectory("${IMPL_DIR}/ImtCachePck/CMake" "${AUX_INCLUDE_DIR}/ImtCachePck")
				add_dependencies(ImtCachePck imtcache)
				imt_chain_windeploy_target(ImtCachePck)
			endif()

			add_subdirectory("${IMPL_DIR}/ImtClientGqlPck/CMake" "${AUX_INCLUDE_DIR}/ImtClientGqlPck")
			add_dependencies(ImtClientGqlPck imtbasesdl imtrest imtcom imtservergql imtclientgql)

			add_subdirectory("${IMPL_DIR}/ImtComPck/CMake" "${AUX_INCLUDE_DIR}/ImtComPck")
			add_dependencies(ImtComPck imtbase imtcom)
			imt_chain_windeploy_target(ImtComPck)

			add_subdirectory("${IMPL_DIR}/ImtHttpPck/CMake" "${AUX_INCLUDE_DIR}/ImtHttpPck")
			add_dependencies(ImtHttpPck imthttp)
			imt_chain_windeploy_target(ImtHttpPck)

			add_subdirectory("${IMPL_DIR}/ImtGqlPck/CMake" "${AUX_INCLUDE_DIR}/ImtGqlPck")
			add_dependencies(ImtGqlPck imtbase imtrest imtgql)

			add_subdirectory("${IMPL_DIR}/ImtLicenseGqlPck/CMake" "${AUX_INCLUDE_DIR}/ImtLicenseGqlPck")
			add_dependencies(ImtLicenseGqlPck imtbase imtlic imtdb imtlicgql)

			add_subdirectory("${IMPL_DIR}/ImtDatabaseGqlPck/CMake" "${AUX_INCLUDE_DIR}/ImtDatabaseGqlPck")
			add_dependencies(ImtDatabaseGqlPck imtbase imtdb imtgql imtservergql imtdbgql)

			add_subdirectory("${IMPL_DIR}/ImtHypeDbPck/CMake" "${AUX_INCLUDE_DIR}/ImtHypeDbPck")
			add_dependencies(ImtHypeDbPck imtbase imtdb imthype imthypedb)

			add_subdirectory("${IMPL_DIR}/ImtChatDbPck/CMake" "${AUX_INCLUDE_DIR}/ImtChatDbPck")
			add_dependencies(ImtChatDbPck imtbase imtdb imtchat imtchatdb)

			add_subdirectory("${IMPL_DIR}/ImtDeskDbPck/CMake" "${AUX_INCLUDE_DIR}/ImtDeskDbPck")
			add_dependencies(ImtDeskDbPck imtbase imtdb imtdesk imtdeskdb)

			add_subdirectory("${IMPL_DIR}/ImtTagDbPck/CMake" "${AUX_INCLUDE_DIR}/ImtTagDbPck")
			add_dependencies(ImtTagDbPck imtbase imtdb imttag imttagdb)

			add_subdirectory("${IMPL_DIR}/ImtNotifyDbPck/CMake" "${AUX_INCLUDE_DIR}/ImtNotifyDbPck")
			add_dependencies(ImtNotifyDbPck imtbase imtdb imtnotify imtnotifydb)

			add_subdirectory("${IMPL_DIR}/ImtGuiGqlPck/CMake" "${AUX_INCLUDE_DIR}/ImtGuiGqlPck")
			add_dependencies(ImtGuiGqlPck imtgui imtgql imtdb imtservergql imtguigql)

			add_subdirectory("${IMPL_DIR}/ImtRestPck/CMake" "${AUX_INCLUDE_DIR}/ImtRestPck")
			add_dependencies(ImtRestPck imtbase imtrest)
			imt_chain_windeploy_target(ImtRestPck)

			add_subdirectory("${IMPL_DIR}/ImtServerAppPck/CMake" "${AUX_INCLUDE_DIR}/ImtServerAppPck")
			add_dependencies(ImtServerAppPck imtdb imtgql imtserverapp)

			add_subdirectory("${IMPL_DIR}/ImtServicePck/CMake" "${AUX_INCLUDE_DIR}/ImtServicePck")
			add_dependencies(ImtServicePck imtbase imtcom imtservice)

			add_subdirectory("${IMPL_DIR}/ImtServerGqlPck/CMake" "${AUX_INCLUDE_DIR}/ImtServerGqlPck")
			add_dependencies(ImtServerGqlPck imtbasesdl imtcom imtauth imtaccount imtrest imtserverapp imtdoc imthype imtservergql)

			if(USE_GEO AND USE_QTDB)
				add_subdirectory("${IMPL_DIR}/ImtGeoPck/CMake" "${AUX_INCLUDE_DIR}/ImtGeoPck")
				add_dependencies(ImtGeoPck imtdb imtservergql imtgeo)
				imt_chain_windeploy_target(ImtGeoPck)
			endif()

			if(WIN32 AND USE_JQML_HOST)
				add_subdirectory("${IMPL_DIR}/JQMLHost/CMake" "${AUX_INCLUDE_DIR}/JQMLHost")
				add_dependencies(JQMLHost
					imtbasesdl imtappsdl imtauthsdl imtlicsdl imtcolorsdl imt2dsdl imtchatsdl imtdesksdl imttagsdl imtnotifysdl imtpaysdl
					imtcontrolsqml imtstylecontrolsqml imtguiqml imtguigqlqml imtcolguiqml imtdocguiqml imtauthguiqml imtlicguiqml imtchatguiqml imtdeskguiqml imtnotifyguiqml
					imtqml imtgui imtguigql imtauth imtauthgui imtstyle imtbase
				)
				imt_chain_windeploy_target(JQMLHost)
			endif()
		endif()

		if(USE_QT3D)
			add_subdirectory("${IMPL_DIR}/Imt3dPck/CMake" "${AUX_INCLUDE_DIR}/Imt3dPck")
			add_dependencies(Imt3dPck imt3d)

			add_subdirectory("${IMPL_DIR}/ImtGuiPck/CMake" "${AUX_INCLUDE_DIR}/ImtGuiPck")
			add_dependencies(ImtGuiPck imt3d imtgui)

			add_subdirectory("${IMPL_DIR}/ImtLogGuiPck/CMake" "${AUX_INCLUDE_DIR}/ImtLogGuiPck")
			add_dependencies(ImtLogGuiPck imtgui imtlog imtloggui)

			add_subdirectory("${IMPL_DIR}/Imt3dViewPck/CMake" "${AUX_INCLUDE_DIR}/Imt3dViewPck")
			add_dependencies(Imt3dViewPck imt3d imt3dview)

			add_subdirectory("${IMPL_DIR}/Imt3dGuiPck/CMake" "${AUX_INCLUDE_DIR}/Imt3dGuiPck")
			add_dependencies(Imt3dGuiPck imt3d imt3dview imt3dgui)
			imt_chain_windeploy_target(Imt3dGuiPck)

			add_subdirectory("${IMPL_DIR}/Imt3dDemo/CMake" "${AUX_INCLUDE_DIR}/Imt3dDemo")
			add_dependencies(Imt3dDemo imt3dgui imt3dview imt3d)
			imt_chain_windeploy_target(Imt3dDemo)
		endif()

		if(USE_QTQML AND USE_QTDB)
			add_subdirectory("${IMPL_DIR}/ImtQmlPck/CMake" "${AUX_INCLUDE_DIR}/ImtQmlPck")
			add_dependencies(ImtQmlPck imtgui imtgql imtcom imtqml)
			imt_chain_windeploy_target(ImtQmlPck)

			add_subdirectory("${IMPL_DIR}/ImtAuthGqlPck/CMake" "${AUX_INCLUDE_DIR}/ImtAuthGqlPck")
			add_dependencies(ImtAuthGqlPck imtqml imtlic imtservergql imtserverapp imtclientgql imtdb imtdoc imtauthgql)

			add_subdirectory("${IMPL_DIR}/ImtChatGqlPck/CMake" "${AUX_INCLUDE_DIR}/ImtChatGqlPck")
			add_dependencies(ImtChatGqlPck imtchat imtchatsdl imtchatgql)

			add_subdirectory("${IMPL_DIR}/ImtAssistGqlPck/CMake" "${AUX_INCLUDE_DIR}/ImtAssistGqlPck")
			add_dependencies(ImtAssistGqlPck imtassist imtassistdb imtassistgql)

			add_subdirectory("${IMPL_DIR}/Imt2dGqlPck/CMake" "${AUX_INCLUDE_DIR}/Imt2dGqlPck")
			add_dependencies(Imt2dGqlPck imt2d imt2dsdl imtservergql imt2dgql)

			add_subdirectory("${IMPL_DIR}/ImtDeskGqlPck/CMake" "${AUX_INCLUDE_DIR}/ImtDeskGqlPck")
			add_dependencies(ImtDeskGqlPck imtdb imtdesk imtdesksdl imtservergql imtdoc imtdeskgql)

			add_subdirectory("${IMPL_DIR}/ImtTagGqlPck/CMake" "${AUX_INCLUDE_DIR}/ImtTagGqlPck")
			add_dependencies(ImtTagGqlPck imtdb imttag imttagsdl imtservergql imttaggql)

			add_subdirectory("${IMPL_DIR}/ImtNotifyGqlPck/CMake" "${AUX_INCLUDE_DIR}/ImtNotifyGqlPck")
			add_dependencies(ImtNotifyGqlPck imtnotify imtnotifysdl imtservergql imtclientgql imtnotifygql)

			if (IMT_BUILD_CONTROLS_GALLERY)
				add_subdirectory("${IMPL_DIR}/ImtControlsGallery/Build/CMake" "${AUX_INCLUDE_DIR}/ImtControlsGallery")
				add_dependencies(ControlsGallery imtgui imtauthsdl imtlicsdl imttagsdl)
			endif() # IMT_BUILD_CONTROLS_GALLERY
		endif()
	endif()

	#-------- Tests --------
	if (BUILD_TESTING)
		enable_testing()
		include(${IMTCOREDIR}/Config/CMake/ImtCoreTestRegistration.cmake)

		add_subdirectory("${INCLUDE_DIR}/imtbase/Test/CMake" "${AUX_INCLUDE_DIR}/imtbase/Test")
		add_dependencies(imtbaseTest imtbase imtcol)
		imt_chain_windeploy_target(imtbaseTest)
		add_subdirectory("${INCLUDE_DIR}/imtfile/Test/CMake" "${AUX_INCLUDE_DIR}/imtfile/Test")
		imt_chain_windeploy_target(imtfileTest)
		add_subdirectory("${INCLUDE_DIR}/imtservergql/Test/CMake" "${AUX_INCLUDE_DIR}/imtservergql/Test")
		add_dependencies(imtservergqlTest imtservergql imtfile imtdoc imtrest imtbase imtbasesdl imtcol)
		imt_chain_windeploy_target(imtservergqlTest)
		add_subdirectory("${INCLUDE_DIR}/imttest/CMake" "${AUX_INCLUDE_DIR}/imttest")

		if(USE_QTDB)
			add_subdirectory("${IMPL_DIR}/ImtTestPck/CMake" "${AUX_INCLUDE_DIR}/ImtTestPck")
			add_dependencies(ImtTestPck imtbase imtdb imttest)

			add_subdirectory("${TESTS_DIR}/ObjectCollectionTest/CMake" "${AUX_INCLUDE_DIR}/ObjectCollectionTest")
			# The packages its registries load at run time are built with it
			add_dependencies(ImtCoreObjectCollectionTest imtbase imtaccount imtauth imtdb imttest ImtCorePck ImtAccountPck ImtDatabasePck ImtRepoPck ImtTestPck ImtZipPck)

			add_subdirectory("${INCLUDE_DIR}/imthttp/Test/CMake" "${AUX_INCLUDE_DIR}/imthttp/Test")
			add_dependencies(imthttpTest imthttp)
			imt_chain_windeploy_target(imthttpTest)

			add_subdirectory("${INCLUDE_DIR}/imtrest/Test/CMake" "${AUX_INCLUDE_DIR}/imtrest/Test")
			add_dependencies(imtrestTest imtrest)
			imt_chain_windeploy_target(imtrestTest)

			add_subdirectory("${INCLUDE_DIR}/imtauthdb/Test/CMake" "${AUX_INCLUDE_DIR}/imtauthdb/Test")
			add_dependencies(imtauthdbTest imtbase imtcol imtauth imtlic imtaccount imtdb imtauthdb)
			imt_chain_windeploy_target(imtauthdbTest)

			if(USE_DUCK_DB)
				add_subdirectory("${INCLUDE_DIR}/imtduckdb/Test/CMake" "${AUX_INCLUDE_DIR}/imtduckdb/Test")
				imt_chain_windeploy_target(imtduckdbTest)

				add_subdirectory("${INCLUDE_DIR}/imtcache/Test/CMake" "${AUX_INCLUDE_DIR}/imtcache/Test")
				add_dependencies(imtcacheTest imtcache imtduckdb imtdb imtcol imtbase)
				imt_chain_windeploy_target(imtcacheTest)
				add_tests(LABEL unit TARGETS imtcacheTest)
			endif()

			# The composition of the test is compiled by ARXC from Include/imtdb/Test/Partitura/DatabaseEnginesTest.acc,
			# so the packages of the composition must be built before. ImtDatabasePck is not created on Android.
			if(NOT ANDROID)
				add_subdirectory("${INCLUDE_DIR}/imtdb/Test/CMake" "${AUX_INCLUDE_DIR}/imtdb/Test")
				add_dependencies(imtdbTest imtdb imttagdb imtcol ImtDatabasePck)
				imt_chain_windeploy_target(imtdbTest)

				# The composition of the test (Include/imtdeskdb/Test/Partitura/TaskRepositoryTest.acc) uses the task repository of ImtDeskVoce
				add_subdirectory("${INCLUDE_DIR}/imtdeskdb/Test/CMake" "${AUX_INCLUDE_DIR}/imtdeskdb/Test")
				add_dependencies(imtdeskdbTest imtdb imtdesk imtdeskdb ImtDatabasePck ImtDeskPck ImtDeskDbPck)
				imt_chain_windeploy_target(imtdeskdbTest)

				# The rules between tickets and tasks on the same task repository
				add_subdirectory("${INCLUDE_DIR}/imtdeskgql/Test/CMake" "${AUX_INCLUDE_DIR}/imtdeskgql/Test")
				add_dependencies(imtdeskgqlTest imtdb imtdesk imtdeskdb imtdeskgql imtdesksdl ImtDatabasePck ImtDeskPck ImtDeskDbPck)
				imt_chain_windeploy_target(imtdeskgqlTest)
			endif()
		endif()

		if(USE_MDBX)
			add_subdirectory("${INCLUDE_DIR}/imtmdbx/Test/CMake" "${AUX_INCLUDE_DIR}/imtmdbx/Test")
			imt_chain_windeploy_target(imtmdbxTest)
		endif()

		add_subdirectory("${INCLUDE_DIR}/imtgql/Test/CMake" "${AUX_INCLUDE_DIR}/imtgql/Test")
		add_dependencies(imtGqlTest imtbase imtgql imtbasesdl)
		imt_chain_windeploy_target(imtGqlTest)

		add_subdirectory("${INCLUDE_DIR}/imtgqltest/CMake" "${AUX_INCLUDE_DIR}/imtgqltest")
		add_dependencies(imtgqltest imtcom imtrest imtbase)

		add_subdirectory("${INCLUDE_DIR}/imtpermtest/CMake" "${AUX_INCLUDE_DIR}/imtpermtest")
		add_dependencies(imtpermtest imtlic)

		add_subdirectory("${TESTS_DIR}/FileCollectionTest/CMake" "${AUX_INCLUDE_DIR}/FileCollectionTest")
		add_dependencies(ImtCoreFileCollectionTest imtbase imtaccount imtauth imtrepo ImtCorePck ImtAccountPck ImtRepoPck ImtZipPck)

		add_subdirectory("${TESTS_DIR}/RevisionControllerTest/CMake" "${AUX_INCLUDE_DIR}/RevisionControllerTest")
		add_dependencies(ImtCoreRevisionControllerTest imtaccount imtauth imtbase ImtCorePck ImtAccountPck ImtRepoPck ImtZipPck)

		add_subdirectory("${TESTS_DIR}/PersonalAccessTokenTest/CMake" "${AUX_INCLUDE_DIR}/PersonalAccessTokenTest")
		# A package left from an older build does not match the objects of the test (#1365)
		add_dependencies(PersonalAccessTokenTest imtbase imtauth imtaccount ImtCorePck ImtAuthPck)

		add_subdirectory("${TESTS_DIR}/OAuthTest/CMake" "${AUX_INCLUDE_DIR}/OAuthTest")
		add_dependencies(OAuthTest imtbase imtauth imtcrypt)

		add_subdirectory("${TESTS_DIR}/ExternalLoginTest/CMake" "${AUX_INCLUDE_DIR}/ExternalLoginTest")
		add_dependencies(ExternalLoginTest imtbase imtauth imtaccount imtcrypt ImtCorePck ImtAuthPck)

		add_subdirectory("${TESTS_DIR}/DocumentShareTest/CMake" "${AUX_INCLUDE_DIR}/DocumentShareTest")
		add_dependencies(DocumentShareTest imtbase imtauth imtaccount)

		add_subdirectory("${TESTS_DIR}/OrganizationLookupTest/CMake" "${AUX_INCLUDE_DIR}/OrganizationLookupTest")
		add_dependencies(OrganizationLookupTest imtbase imtauth imtaccount)

		add_subdirectory("${TESTS_DIR}/DocumentShareSqlTest/CMake" "${AUX_INCLUDE_DIR}/DocumentShareSqlTest")
		add_dependencies(DocumentShareSqlTest imtbase imtauth imtaccount imtcol imtdb imtauthdb)

		add_subdirectory("${TESTS_DIR}/ContractTest/CMake" "${AUX_INCLUDE_DIR}/ContractTest")
		add_dependencies(ContractTest imtbase imtauth)

		add_subdirectory("${TESTS_DIR}/ContractSqlTest/CMake" "${AUX_INCLUDE_DIR}/ContractSqlTest")
		add_dependencies(ContractSqlTest imtbase imtauth imtaccount imtcol imtdb imtauthdb)

		add_subdirectory("${TESTS_DIR}/TenantManagerTest/CMake" "${AUX_INCLUDE_DIR}/TenantManagerTest")
		add_dependencies(TenantManagerTest imtbase imtauth imtaccount)

		add_subdirectory("${TESTS_DIR}/ContractNotificationTest/CMake" "${AUX_INCLUDE_DIR}/ContractNotificationTest")
		add_dependencies(ContractNotificationTest imtbase imtauth imtauthgql)

		add_subdirectory("${TESTS_DIR}/UserControllerTest/CMake" "${AUX_INCLUDE_DIR}/UserControllerTest")
		add_dependencies(UserControllerTest imtbase imtauth imtaccount imtcrypt imtlic imtgql imtservergql imtauthsdl imtauthgql)

		add_subdirectory("${TESTS_DIR}/PasswordPolicyTest/CMake" "${AUX_INCLUDE_DIR}/PasswordPolicyTest")
		add_dependencies(PasswordPolicyTest imtbase imtauth imtcrypt ImtAuthPck ImtCryptPck)

		add_subdirectory("${TESTS_DIR}/PasswordHasherTest/CMake" "${AUX_INCLUDE_DIR}/PasswordHasherTest")
		add_dependencies(PasswordHasherTest imtbase imtcrypt)

		add_subdirectory("${TESTS_DIR}/SqlLogRedactionTest/CMake" "${AUX_INCLUDE_DIR}/SqlLogRedactionTest")
		add_dependencies(SqlLogRedactionTest imtbase imtdb)

		add_subdirectory("${TESTS_DIR}/LogCleanupTest/CMake" "${AUX_INCLUDE_DIR}/LogCleanupTest")
		add_dependencies(LogCleanupTest imtbase imtdb)

		if(USE_QTDB)
			add_subdirectory("${TESTS_DIR}/SqlTextPlaceholderTest/CMake" "${AUX_INCLUDE_DIR}/SqlTextPlaceholderTest")
			add_dependencies(SqlTextPlaceholderTest imtbase imtdb imtauth imtauthdb imtchat imtchatdb imtdesk imtdeskdb imthype imthypedb)
		endif()

		add_subdirectory("${TESTS_DIR}/MfaTest/CMake" "${AUX_INCLUDE_DIR}/MfaTest")
		add_dependencies(MfaTest imtbase imtauth imtcrypt)

		add_subdirectory("${TESTS_DIR}/JsonWebSignatureTest/CMake" "${AUX_INCLUDE_DIR}/JsonWebSignatureTest")
		add_dependencies(JsonWebSignatureTest imtbase imtcrypt)

		add_subdirectory("${TESTS_DIR}/RateLimitTest/CMake" "${AUX_INCLUDE_DIR}/RateLimitTest")
		add_dependencies(RateLimitTest imtbase imtrest)

		add_subdirectory("${TESTS_DIR}/SecurityAuditTest/CMake" "${AUX_INCLUDE_DIR}/SecurityAuditTest")
		add_dependencies(SecurityAuditTest imtbase imtauth)

		add_subdirectory("${TESTS_DIR}/ServerSettingsTest/CMake" "${AUX_INCLUDE_DIR}/ServerSettingsTest")
		add_dependencies(ServerSettingsTest imtbase imtauth imtcrypt imtserverapp imtservergql)

		add_subdirectory("${TESTS_DIR}/SmtpClientTest/CMake" "${AUX_INCLUDE_DIR}/SmtpClientTest")
		add_dependencies(SmtpClientTest imtbase imtmail)

		add_subdirectory("${TESTS_DIR}/IdentifierManagementTest/CMake" "${AUX_INCLUDE_DIR}/IdentifierManagementTest")
		add_dependencies(IdentifierManagementTest imtbase imtauth)

		if(USE_QTDB AND USE_QTQML)
			add_subdirectory("${TESTS_DIR}/AssistantTest/CMake" "${AUX_INCLUDE_DIR}/AssistantTest")
			add_dependencies(AssistantTest imtassist imtassistgql imtrest imtcrypt)
		endif()

		add_subdirectory("${TESTS_DIR}/UserAccountStateTest/CMake" "${AUX_INCLUDE_DIR}/UserAccountStateTest")
		add_dependencies(UserAccountStateTest imtbase imtauth)

		add_subdirectory("${TESTS_DIR}/PermissionRequirementsTest/CMake" "${AUX_INCLUDE_DIR}/PermissionRequirementsTest")
		add_dependencies(PermissionRequirementsTest imtbase imtauth imtgql imtlic imtservergql imtauthsdl imtauthgql)

		add_subdirectory("${TESTS_DIR}/PermissionCheckTest/CMake" "${AUX_INCLUDE_DIR}/PermissionCheckTest")
		add_dependencies(PermissionCheckTest imtbase imtauth imtgql imtlic)

		add_subdirectory("${TESTS_DIR}/ProductFeaturesFileTest/CMake" "${AUX_INCLUDE_DIR}/ProductFeaturesFileTest")
		add_dependencies(ProductFeaturesFileTest imtbase imtlic imtlicgql)

		add_subdirectory("${TESTS_DIR}/SecretStoreTest/CMake" "${AUX_INCLUDE_DIR}/SecretStoreTest")
		add_dependencies(SecretStoreTest imtbase imtcrypt)

		add_subdirectory("${TESTS_DIR}/ScriptedSettingsTest/CMake" "${AUX_INCLUDE_DIR}/ScriptedSettingsTest")
		add_dependencies(ScriptedSettingsTest imtbase imtsettings)

		add_subdirectory("${TESTS_DIR}/ConnectionSettingsTest/CMake" "${AUX_INCLUDE_DIR}/ConnectionSettingsTest")
		add_dependencies(ConnectionSettingsTest imtcom imtdb imtsettings)

		add_subdirectory("${TESTS_DIR}/SmtpClientTest/CMake" "${AUX_INCLUDE_DIR}/SmtpClientTest")
		add_dependencies(SmtpClientTest imtbase imtmail)

		add_subdirectory("${TESTS_DIR}/CollectionDocumentServiceTest/CMake" "${AUX_INCLUDE_DIR}/CollectionDocumentServiceTest")
		add_dependencies(CollectionDocumentServiceTest imtbase imtdoc)

		add_subdirectory("${TESTS_DIR}/DocumentServiceIntegrationTest/DocumentServiceIntegrationTestPck/CMake" "${AUX_INCLUDE_DIR}/DocumentServiceIntegrationTestPck")
		add_dependencies(DocumentServiceIntegrationTestPck imtdoc)

		add_subdirectory("${TESTS_DIR}/DocumentServiceIntegrationTest/CMake" "${AUX_INCLUDE_DIR}/DocumentServiceIntegrationTest")
		add_dependencies(DocumentServiceIntegrationTest imtbase imtdoc ImtCorePck ImtDocPck DocumentServiceIntegrationTestPck)

		add_subdirectory("${TESTS_DIR}/FileBasedUndoManagerTest/CMake" "${AUX_INCLUDE_DIR}/FileBasedUndoManagerTest")
		add_dependencies(FileBasedUndoManagerTest imtdoc ImtDocPck)

		if(USE_QTQML)
			add_subdirectory("${TESTS_DIR}/QmlTest/CMake" "${AUX_INCLUDE_DIR}/QmlTest")
			add_dependencies(ImtCoreQmlTest
				imtbasesdl imtappsdl imtauthsdl imtcolorsdl imt2dsdl imttagsdl imtnotifysdl
				imtstylecontrolsqml imtcontrolsqml imtguiqml imtguigqlqml imtcolguiqml imtdocguiqml imtauthguiqml imtlicguiqml imtnotifyguiqml imtassistguiqml
				imtstyle imtqml imtgql
			)
			imt_chain_windeploy_target(ImtCoreQmlTest)
		endif()

		file(COPY ${TESTS_DIR}/Migrations DESTINATION ${TESTS_DIR}/../Bin/${CMAKE_BUILD_TYPE}_${TARGETNAME})
	endif() # BUILD_TESTING
endif() # NOT IMT_BUILD_TOOLS_ONLY

# Declare target-based deps so include paths/link order propagate transitively across ImtCore
# libraries and onto the underlying Acf::/AcfSln::/IAcf:: libraries. Guarded on the modern
# packaging machinery (acf_register_library from Acf) so the file no-ops under the legacy shim.
include("${IMTCOREDIR}/Config/CMake/ImtCoreLibraryDependencies.cmake")

# Export ImtCore libraries as a find_package(ImtCore) package (build + install tree) so
# downstream modules consume them via ImtCore::<lib> targets instead of env vars/manual paths.
include("${IMTCOREDIR}/Config/CMake/ImtCorePackageExport.cmake")
