project(ClientLanguageTest)


include(${ACFDIR}/Config/CMake/ApplicationConfig.cmake)
include(${ACFDIR}/Config/CMake/DeployQt.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)

# The translations of the library itself are switched
target_compile_definitions(${PROJECT_NAME} PRIVATE IMTCORE_TRANSLATIONS_DIR="${IMTCOREDIR}/Impl/ImtCoreLoc/Translations")

target_link_libraries(${PROJECT_NAME} PRIVATE
	imtqml
	imtgql
	imtbase
	Acf::itest
	Acf::iqt
	Qt${QT_VERSION_MAJOR}::Test
	Qt${QT_VERSION_MAJOR}::Quick
)

if (APPLE)
	deploy_qt(TARGET ${PROJECT_NAME})
else()
	deploy_qt(TARGET ${PROJECT_NAME} OPTIONS --include-plugins qoffscreen)
endif()

