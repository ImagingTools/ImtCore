project(ControlsGallery LANGUAGES CXX)


set(ARXC_CONFIG "${PROJECT_SOURCE_DIR}/../../../Config/ControlsGallery.awc")
set(ARXC_FILES "${PROJECT_SOURCE_DIR}/../${PROJECT_NAME}.acc")
set(ARXC_OUTDIR "${AUX_INCLUDE_DIR}")

if(WIN32)
#	set(CMAKE_WIN32_EXECUTABLE "on")
	set(ACF_CONVERT_FILES "${PROJECT_SOURCE_DIR}/../VC/ControlsGallery.rc.xtracf")
	set(ACF_CONVERT_REGISTRY "${PROJECT_SOURCE_DIR}/../VC/FileSubstitCopyApp.acc")
	set(ACF_CONVERT_CONFIG "${PROJECT_SOURCE_DIR}/../../../Config/BaseOnly.awc")
	set(RC_FILE "${AUX_INCLUDE_DIR}/${PROJECT_NAME}/ControlsGallery.rc")
endif()

include(${ACFDIR}/Config/CMake/CustomBuild.cmake)
include(${ACFDIR}/Config/CMake/ApplicationConfig.cmake)
include(${IMTCOREDIR}/Config/CMake/Quazip.cmake)
include(${IMTCOREDIR}/Config/CMake/OpenSSL.cmake)
include(${IACFDIR}/Config/CMake/zlib.cmake)
include(${ACFDIR}/Config/CMake/DeployQt.cmake)

if(DEFINED WEB_COMPILE AND WEB_COMPILE)
	add_compile_definitions(WEB_COMPILE)
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE
	ImtCoreLoc
	controlsgallerygql
	controlsgalleryqml
	imt2dsdl
	imttagsdl
	imtauthdb
	imtchatdb
	imtdeskdb
	imttagdb
	imttaggql
	imtcontrolsqml
	imtstylecontrolsqml
	imtguiqml
	imtcolguiqml
	imtdocguiqml
	imtguigqlqml
	imtauthguiqml
	imtlicguiqml
	imtassist
	imtassistgql
	imtassistguiqml
)

set(DEPLOY_QT_QML_DIRS "${IMTCOREDIR}/Qml")
deploy_qt(TARGET ${PROJECT_NAME})


if(WIN32 AND NOT USE_FIND_PACKAGE)
	file(GLOB OPENSSL_DLLS
		${OPENSSLDIR}/lib/x64/libcrypto-*.dll
		${OPENSSLDIR}/lib/x64/libssl-*.dll
	)
	file(COPY ${OPENSSL_DLLS} DESTINATION ${IMTCOREDIR}/Bin/${CMAKE_BUILD_TYPE}_${TARGETNAME})
endif()
