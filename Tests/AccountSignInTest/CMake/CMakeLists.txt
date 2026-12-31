project(AccountSignInTest)


include(${ACFDIR}/Config/CMake/ApplicationConfig.cmake)
include(${ACFDIR}/Config/CMake/DeployQt.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)

target_link_libraries(${PROJECT_NAME} PRIVATE
	imtauthgql imtauthsdl imtservergql imtclientgql imtgql imtsdl imtrest imthttp imtcom imtauth imtcrypt imtlic imtbase imtaccount
	Acf::itest
	Qt${QT_VERSION_MAJOR}::Test
	Qt${QT_VERSION_MAJOR}::Network
)

deploy_qt(TARGET ${PROJECT_NAME})
