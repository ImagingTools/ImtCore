project(ExternalLoginTest)


include(${ACFDIR}/Config/CMake/ApplicationConfig.cmake)
include(${ACFDIR}/Config/CMake/DeployQt.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)
# The tests use OpenSSL directly (keys and signatures of the test provider)
include(${IMTCOREDIR}/Config/CMake/OpenSSL.cmake)

target_link_libraries(${PROJECT_NAME} PRIVATE
	imtauth imtaccount imtcrypt
	Acf::ipackage
	Acf::itest
	Qt${QT_VERSION_MAJOR}::Test
	Qt${QT_VERSION_MAJOR}::Network
)

deploy_qt(TARGET ${PROJECT_NAME})
