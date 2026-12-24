project(ScriptedSettingsTest)


include(${ACFDIR}/Config/CMake/ApplicationConfig.cmake)
include(${ACFDIR}/Config/CMake/DeployQt.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)
# The test writes settings resources (zip archives) with QuaZip
include(${IMTCOREDIR}/Config/CMake/Quazip.cmake)

target_link_libraries(${PROJECT_NAME} PRIVATE
	imtsettings
	imtbase
	imtapp
	Acf::itest
	Qt${QT_VERSION_MAJOR}::Test
)

# The model of the settings run by the test as the hosts run it
file(TO_CMAKE_PATH "${IMTCOREDIR}" SETTINGS_TEST_IMTCOREDIR)
target_compile_definitions(${PROJECT_NAME} PRIVATE SETTINGS_MODEL_SCRIPT_PATH="${SETTINGS_TEST_IMTCOREDIR}/Include/imtsettings/Js/SettingsModel.js")

if (WIN32)
	# The test uses Qt QML without Qt GUI, but the QML debugging plugins need Qt GUI: without --gui
	# windeployqt fails with "Unable to find the platform plugin", unless QML modules of another
	# application are already in the common output directory
	deploy_qt(TARGET ${PROJECT_NAME} OPTIONS --gui)
else()
	deploy_qt(TARGET ${PROJECT_NAME})
endif()
