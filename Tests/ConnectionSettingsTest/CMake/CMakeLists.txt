project(ConnectionSettingsTest)


include(${ACFDIR}/Config/CMake/ApplicationConfig.cmake)
include(${ACFDIR}/Config/CMake/DeployQt.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)

# The adapters of the connections in the settings described by a schema
target_link_libraries(${PROJECT_NAME} PRIVATE
	imtcom
	imtdb
	imtsettings
	Acf::itest
	Qt${QT_VERSION_MAJOR}::Test
)

deploy_qt(TARGET ${PROJECT_NAME})
