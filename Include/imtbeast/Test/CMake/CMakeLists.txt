project(imtbeastTest)


# The composition Partitura/BeastServerComposition.acc: the class of it (CBeastServerComposition) is generated here by ARXC, the packages of
# the composition are searched in the directories of the configuration
set(ARXC_CONFIG "${PROJECT_SOURCE_DIR}/../../../../Config/ImtCore.awc")
set(ARXC_FILES "${PROJECT_SOURCE_DIR}/../Partitura/BeastServerComposition.acc")
set(ARXC_OUTDIR "${AUX_INCLUDE_DIR}")

# The dependencies of the composition and the generated files are written here, the directory of the target is another one
file(MAKE_DIRECTORY "${AUX_INCLUDE_DIR}/${PROJECT_NAME}")

include(${ACFDIR}/Config/CMake/CustomBuild.cmake)
include(${ACFDIR}/Config/CMake/ApplicationConfig.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)
include(${IMTCOREDIR}/Config/CMake/OpenSSL.cmake)
include(${ACFDIR}/Config/CMake/DeployQt.cmake)

target_link_libraries(${PROJECT_NAME} PRIVATE
	imtbeast
	imtclientgql
	imtservergql
	imtrest
	Acf::itest
	Qt${QT_VERSION_MAJOR}::Test
)

# For the test clients with compression and with TLS sessions
target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE "${IMTCOREDIR}/3rdParty/boost/1.75.0/include")
target_compile_definitions(${PROJECT_NAME} PRIVATE BOOST_ALL_NO_LIB)

if(WIN32)
	target_compile_definitions(${PROJECT_NAME} PRIVATE _WIN32_WINNT=0x0A00 WIN32_LEAN_AND_MEAN NOMINMAX)
endif()

if(MSVC)
	# See the CMakeLists.txt of imtbeast
	foreach(ASIO_FILE CompressingTestClient TlsTestClient)
		set_source_files_properties("${IMTCOREDIR}/Include/imtbeast/Test/${ASIO_FILE}.cpp" PROPERTIES COMPILE_OPTIONS "/Zc:threadSafeInit;/bigobj")
	endforeach()
endif()

deploy_qt(TARGET ${PROJECT_NAME})
