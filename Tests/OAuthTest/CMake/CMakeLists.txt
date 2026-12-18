project(OAuthTest)


include(${ACFDIR}/Config/CMake/ApplicationConfig.cmake)
include(${ACFDIR}/Config/CMake/DeployQt.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)
# A short RSA key is made with OpenSSL directly (CJsonWebSignature makes none)
include(${IMTCOREDIR}/Config/CMake/OpenSSL.cmake)

target_link_libraries(${PROJECT_NAME} PRIVATE
	imtauth imtaccount imtbase imtcrypt
	Acf::ipackage
	Acf::itest
	Qt${QT_VERSION_MAJOR}::Test
	Qt${QT_VERSION_MAJOR}::Network
)

deploy_qt(TARGET ${PROJECT_NAME})
