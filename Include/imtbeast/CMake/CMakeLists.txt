project(imtbeast LANGUAGES CXX)


include(${ACFDIR}/Config/CMake/StaticConfig.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)
include(${IMTCOREDIR}/Config/CMake/OpenSSL.cmake)

# Boost.Asio and Boost.Beast are header-only
target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE "${IMTCOREDIR}/3rdParty/boost/1.75.0/include")
target_compile_definitions(${PROJECT_NAME} PRIVATE BOOST_ALL_NO_LIB)

if(WIN32)
	target_compile_definitions(${PROJECT_NAME} PRIVATE _WIN32_WINNT=0x0A00 WIN32_LEAN_AND_MEAN NOMINMAX)
	target_link_libraries(${PROJECT_NAME} PUBLIC ws2_32 mswsock crypt32)
endif()

if(MSVC)
	# ACF switches the thread-safe initialization of local statics off (/Zc:threadSafeInit-), Asio needs it. Only for the files with Asio:
	# the inline functions of the headers of ACF must not be compiled in two ways in one program
	foreach(ASIO_FILE CConnectionListener CConnectionRegistration CNetworkContext CNetworkServer)
		set_source_files_properties("${IMTCOREDIR}/Include/imtbeast/${ASIO_FILE}.cpp" PROPERTIES COMPILE_OPTIONS "/Zc:threadSafeInit;/bigobj")
	endforeach()
endif()
