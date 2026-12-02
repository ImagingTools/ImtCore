project(imtdeskgqlTest)


# The repository that the tests check is the composition Partitura/TaskSyncTest.acc: the class of it
# (CTaskSyncTest) is generated here by ARXC, the packages of the composition are searched in the directories of the configuration
set(ARXC_CONFIG "${PROJECT_SOURCE_DIR}/../../../../Config/ImtCore.awc")
set(ARXC_FILES "${PROJECT_SOURCE_DIR}/../Partitura/TaskSyncTest.acc")
set(ARXC_OUTDIR "${AUX_INCLUDE_DIR}")

# The dependencies of the composition and the generated files are written here, the directory of the target is another one
file(MAKE_DIRECTORY "${AUX_INCLUDE_DIR}/${PROJECT_NAME}")

include(${ACFDIR}/Config/CMake/CustomBuild.cmake)
include(${ACFDIR}/Config/CMake/ApplicationConfig.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)
include(${ACFDIR}/Config/CMake/DeployQt.cmake)

target_link_libraries(${PROJECT_NAME} PRIVATE
	imtdesk
	imtdeskdb
	imtdeskgql
	imtdesksdl
	imtauth
	imtdb
	Acf::ifile
	Acf::itest
	Qt${QT_VERSION_MAJOR}::Test
	Qt${QT_VERSION_MAJOR}::Sql
)

deploy_qt(TARGET ${PROJECT_NAME})
