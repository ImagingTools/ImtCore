project(controlsgalleryqml LANGUAGES CXX)

include(${IMTCOREDIR}/Config/CMake/WebCompiler.cmake)
include(${ACFDIR}/Config/CMake/StaticConfig.cmake)

if(QT_VERSION_MAJOR EQUAL 6)
	target_link_libraries(${PROJECT_NAME} PRIVATE Qt${QT_VERSION_MAJOR}::Core5Compat)
endif()

set(buildwebdir ${GALLERYDIR_BUILD}/Bin/web)

if(DEFINED WEB_COMPILE AND WEB_COMPILE)
	add_compile_definitions(WEB_COMPILE)
	# jq_compile_web derives the Qt resource name from resname, and Q_INIT_RESOURCE
	# in the application expects ${PROJECT_NAME}Web.
	set(resname "${PROJECT_NAME}")
	set(inputjs "${IMTCOREDIR}/Impl/ImtControlsGallery/Qml/controlsgalleryqml/gallery.json")
	set(appicon "../Icons/GalleryIcon.svg")
	set(dataroot "/ControlsGallery/Views/")
	set(startqml "${IMTCOREDIR}/Impl/ImtControlsGallery/Qml/controlsgalleryqml/ImtControlsGalleryWeb.qml")
	list(APPEND envvar "IMTCOREDIR_BUILD=${IMTCOREDIR_BUILD}")
	list(APPEND envvar "IMTCOREDIR=${IMTCOREDIR}")

	jq_compile_web()
endif()
