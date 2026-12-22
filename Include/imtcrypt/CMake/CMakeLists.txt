project(imtcrypt)


include(${ACFDIR}/Config/CMake/StaticConfig.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)
include(${IMTCOREDIR}/Config/CMake/OpenSSL.cmake)


# Master key of the secret store: DPAPI on Windows, Keychain on macOS and iOS
if(WIN32)
	target_link_libraries(${PROJECT_NAME} PUBLIC crypt32 ncrypt)
elseif(APPLE)
	target_link_libraries(${PROJECT_NAME} PUBLIC "-framework Security" "-framework CoreFoundation")
endif()
