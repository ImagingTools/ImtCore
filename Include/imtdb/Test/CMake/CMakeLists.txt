project(imtdbTest)


# The engines that the tests check are the components of the composition Partitura/DatabaseEnginesTest.acc, the settings are the ones of
# Partitura/SettingsPersistenceTest.acc: the classes of them (CDatabaseEnginesTest, CSettingsPersistenceTest) are generated here by ARXC,
# the packages of the compositions are searched in the directories of the configuration
set(ARXC_CONFIG "${PROJECT_SOURCE_DIR}/../../../../Config/ImtCore.awc")
set(ARXC_OUTDIR "${AUX_INCLUDE_DIR}")

set(ACC_FILES
	"${PROJECT_SOURCE_DIR}/../Partitura/DatabaseEnginesTest.acc"
	"${PROJECT_SOURCE_DIR}/../Partitura/SettingsPersistenceTest.acc"
)

# The dependencies of the compositions and the generated files are written here, the directory of the target is another one
file(MAKE_DIRECTORY "${AUX_INCLUDE_DIR}/${PROJECT_NAME}")

include(${ACFDIR}/Config/CMake/ApplicationConfig.cmake)

# CustomBuild.cmake compiles one composition
foreach(ACC_FILE ${ACC_FILES})
	set(ARXC_FILES "${ACC_FILE}")
	include(${ACFDIR}/Config/CMake/CustomBuild.cmake)

	target_sources(${PROJECT_NAME} PRIVATE "${SOURCES_FILE_AUX}" "${HEADER_FILE_AUX}")
endforeach()

include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)
include(${ACFDIR}/Config/CMake/DeployQt.cmake)

target_link_libraries(${PROJECT_NAME} PRIVATE
	imtdb
	imttagdb
	imtcol
	imtbase
	Acf::ifile
	Acf::itest
	Qt${QT_VERSION_MAJOR}::Test
	Qt${QT_VERSION_MAJOR}::Sql
)

deploy_qt(TARGET ${PROJECT_NAME})
