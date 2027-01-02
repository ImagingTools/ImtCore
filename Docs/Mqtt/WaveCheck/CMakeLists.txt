# Standalone build check of imtmqtt: compiles the library and its tests against the installed ACF,
# without configuring the whole ImtCore. Used by the implementers of the cards of Docs/Mqtt/AgentCards.md.
cmake_minimum_required(VERSION 3.21)
project(ImtMqttWaveCheck LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

function(mqtt_check_warnings target)
	if(MSVC)
		target_compile_options(${target} PRIVATE /W4 /permissive- /Zc:__cplusplus)
	else()
		target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
	endif()
endfunction()

# ImtCore of this check: the repository (or worktree) that contains this folder.
get_filename_component(IMTCORE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

if(DEFINED ENV{ACFDIR})
	set(ACF_FOLDER_DEFAULT "$ENV{ACFDIR}")
else()
	set(ACF_FOLDER_DEFAULT "C:/AcfPublic/Acf")
endif()
set(ACF_FOLDER "${ACF_FOLDER_DEFAULT}" CACHE PATH "ACF folder")
set(ACF_LIB_CONFIG "Debug_Qt6_VC17_x64" CACHE STRING "Folder of the ACF libraries under Lib")

# IotPlatform headers of the MQTT integration are checked if the folder exists.
set(IOTPLATFORM_ROOT "${IMTCORE_ROOT}/../IotPlatform" CACHE PATH "IotPlatform folder, optional")

find_package(Qt6 REQUIRED COMPONENTS Core Network Sql Test)
find_package(Acf CONFIG REQUIRED PATHS "${ACF_FOLDER}/Lib/${ACF_LIB_CONFIG}/cmake" NO_DEFAULT_PATH)

file(GLOB MQTT_SOURCES "${IMTCORE_ROOT}/Include/imtmqtt/*.cpp")
file(GLOB MQTT_HEADERS "${IMTCORE_ROOT}/Include/imtmqtt/*.h")

# All headers in one translation unit: each frozen header must compile, also together with the others.
set(HEADER_CHECK_TEXT "")
foreach(header ${MQTT_HEADERS})
	get_filename_component(name ${header} NAME)
	string(APPEND HEADER_CHECK_TEXT "#include <imtmqtt/${name}>\n")
endforeach()
file(WRITE "${CMAKE_BINARY_DIR}/HeaderCheck.cpp" "${HEADER_CHECK_TEXT}")

add_library(imtmqtt STATIC ${MQTT_SOURCES} ${MQTT_HEADERS} "${CMAKE_BINARY_DIR}/HeaderCheck.cpp")
target_include_directories(imtmqtt PUBLIC "${IMTCORE_ROOT}/Include")
target_link_libraries(imtmqtt PUBLIC Qt6::Core Qt6::Network Qt6::Sql Acf::istd Acf::ilog Acf::icomp Acf::iprm Acf::ibase)
mqtt_check_warnings(imtmqtt)

file(GLOB TEST_SOURCES "${IMTCORE_ROOT}/Include/imtmqtt/Test/*.cpp" "${IMTCORE_ROOT}/Include/imtmqtt/Test/*.h")
add_executable(imtmqttTest ${TEST_SOURCES})
target_link_libraries(imtmqttTest PRIVATE imtmqtt Acf::itest Qt6::Test)
mqtt_check_warnings(imtmqttTest)

enable_testing()
add_test(NAME imtmqttTest COMMAND imtmqttTest)

if(EXISTS "${IOTPLATFORM_ROOT}/Include/iotmqtt")
	file(GLOB IOT_MQTT_HEADERS "${IOTPLATFORM_ROOT}/Include/iotmqtt/*.h")
	set(IOT_HEADER_CHECK_TEXT "#include <iotrest/IDevicePackageProcessor.h>\n")
	foreach(header ${IOT_MQTT_HEADERS})
		get_filename_component(name ${header} NAME)
		string(APPEND IOT_HEADER_CHECK_TEXT "#include <iotmqtt/${name}>\n")
	endforeach()
	file(WRITE "${CMAKE_BINARY_DIR}/IotHeaderCheck.cpp" "${IOT_HEADER_CHECK_TEXT}")

	add_library(iotmqttHeaderCheck STATIC "${CMAKE_BINARY_DIR}/IotHeaderCheck.cpp")
	target_include_directories(iotmqttHeaderCheck PRIVATE "${IOTPLATFORM_ROOT}/Include")
	target_link_libraries(iotmqttHeaderCheck PRIVATE imtmqtt)
	mqtt_check_warnings(iotmqttHeaderCheck)
endif()

