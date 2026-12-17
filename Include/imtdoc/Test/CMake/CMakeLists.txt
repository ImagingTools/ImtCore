project(imtdocTest)


include(${ACFDIR}/Config/CMake/ApplicationConfig.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)
include(${ACFDIR}/Config/CMake/DeployQt.cmake)

target_link_libraries(${PROJECT_NAME} PRIVATE
	imtdoc
	imtbase
	Acf::itest
	Acf::idoc
	Acf::ifile
	Acf::imod
	Acf::iser
	Acf::istd
	Acf::ilog
	Acf::icomp
	Qt${QT_VERSION_MAJOR}::Test
)

deploy_qt(TARGET ${PROJECT_NAME})

