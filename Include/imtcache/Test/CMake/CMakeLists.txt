project(imtcacheTest)


include(${ACFDIR}/Config/CMake/ApplicationConfig.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)
include(${IMTCOREDIR}/Config/CMake/DuckDb.cmake)
include(${ACFDIR}/Config/CMake/DeployQt.cmake)

target_link_libraries(${PROJECT_NAME} PRIVATE
	imtcache
	imtduckdb
	imtdb
	imtcol
	imtbase
	Acf::itest
	Acf::icomp
	Acf::ilog
	Acf::iprm
	Acf::istd
	Qt${QT_VERSION_MAJOR}::Test
	Qt${QT_VERSION_MAJOR}::Sql
	Qt${QT_VERSION_MAJOR}::Concurrent
)

deploy_qt(TARGET ${PROJECT_NAME})

