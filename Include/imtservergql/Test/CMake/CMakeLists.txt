project(imtservergqlTest)


include(${ACFDIR}/Config/CMake/ApplicationConfig.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)
include(${ACFDIR}/Config/CMake/DeployQt.cmake)

target_link_libraries(${PROJECT_NAME} PRIVATE
	imtauthgql
	imtauthsdl
	imtclientgql
	imtserverapp
	imtservergql
	imtcol
	imtauth
	imtsdl
	imtcrypt
	imtaccount
	imtfile
	imtgql
	imtdoc
	imtrest
	imtbase
	imtbasesdl
	Acf::itest
	Acf::istd
	Acf::ilog
	Acf::icomp
	AcfSln::imeas
	Qt${QT_VERSION_MAJOR}::Test
)

deploy_qt(TARGET ${PROJECT_NAME})
