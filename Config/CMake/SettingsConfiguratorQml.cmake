# ---------------------------------------------------------------------------
# imt_add_settings_configurator_qml(
#     TARGET <target>
#     SETTINGS_ACC <acc> SETTINGS_ELEMENT <element id>
#     APPLICATION_ACC <acc> APPLICATION_ELEMENT <element id>
#     [SETTINGS_INSTANCE_ELEMENT <element id>]
#     [RESOURCE_PATH <path in the resources>]
#     [OUTPUT_DIR <dir>])
#
# Generates SettingsConfigurator.qml at build time - the location of the settings file
# taken from the ACC files plus functions to get the path, read and write the
# file (see GenerateSettingsConfiguratorQml.cmake for the ACC attributes) - and compiles
# it into the resources of TARGET as qrc:/qml/<RESOURCE_PATH>.
#
# The file is regenerated when one of the ACC files, the template or the
# generator changes. The generated .qrc is <TARGET>Generated.qrc: a static
# TARGET registers it with Q_INIT_RESOURCE(<TARGET>Generated).
#
# Usage in an application:
#   - call it after ${ACFDIR}/Config/CMake/ApplicationConfig.cmake (TARGET and
#     acf_wrap_resources() must exist), for example:
#
#       include(${IMTCOREDIR}/Config/CMake/SettingsConfiguratorQml.cmake)
#       imt_add_settings_configurator_qml(
#           TARGET ${PROJECT_NAME}
#           SETTINGS_ACC "<...>/MySettings.acc"
#           SETTINGS_ELEMENT FileAutoPersistence
#           APPLICATION_ACC "${PROJECT_SOURCE_DIR}/../${PROJECT_NAME}.acc"
#           APPLICATION_ELEMENT Application
#           RESOURCE_PATH "MyApp/SettingsConfigurator.qml")
#
#   - set QML_XHR_ALLOW_FILE_READ=1 and QML_XHR_ALLOW_FILE_WRITE=1 (qputenv() in
#     main() before the QML engine is created): SettingsConfigurator.qml reads and
#     writes the file over XMLHttpRequest, Qt blocks it on local files otherwise.
#   - the ACC files must set DefaultPath and LocationType of SETTINGS_ELEMENT and,
#     for LocationType 104 and 105, CompanyName of APPLICATION_ELEMENT.
# ---------------------------------------------------------------------------

set(IMT_SETTINGS_CONFIGURATOR_QML_DIR "${CMAKE_CURRENT_LIST_DIR}")

function(imt_add_settings_configurator_qml)
	cmake_parse_arguments(ARG
		""
		"TARGET;SETTINGS_ACC;SETTINGS_ELEMENT;APPLICATION_ACC;APPLICATION_ELEMENT;SETTINGS_INSTANCE_ELEMENT;RESOURCE_PATH;OUTPUT_DIR"
		""
		${ARGN})

	foreach(requiredArg TARGET SETTINGS_ACC SETTINGS_ELEMENT APPLICATION_ACC APPLICATION_ELEMENT)
		if(NOT ARG_${requiredArg})
			message(FATAL_ERROR "imt_add_settings_configurator_qml: ${requiredArg} is required")
		endif()
	endforeach()

	if(NOT ARG_RESOURCE_PATH)
		set(ARG_RESOURCE_PATH "${ARG_TARGET}/SettingsConfigurator.qml")
	endif()

	if(NOT ARG_OUTPUT_DIR)
		set(ARG_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/SettingsConfigurator")
	endif()

	get_filename_component(settingsAcc "${ARG_SETTINGS_ACC}" ABSOLUTE)
	get_filename_component(applicationAcc "${ARG_APPLICATION_ACC}" ABSOLUTE)

	set(template "${IMT_SETTINGS_CONFIGURATOR_QML_DIR}/SettingsConfigurator.qml.in")
	set(generator "${IMT_SETTINGS_CONFIGURATOR_QML_DIR}/GenerateSettingsConfiguratorQml.cmake")
	set(outputQml "${ARG_OUTPUT_DIR}/SettingsConfigurator.qml")
	set(outputQrc "${ARG_OUTPUT_DIR}/${ARG_TARGET}Generated.qrc")

	add_custom_command(
		OUTPUT "${outputQml}"
		COMMAND "${CMAKE_COMMAND}"
			"-DSETTINGS_ACC=${settingsAcc}"
			"-DSETTINGS_ELEMENT=${ARG_SETTINGS_ELEMENT}"
			"-DAPPLICATION_ACC=${applicationAcc}"
			"-DAPPLICATION_ELEMENT=${ARG_APPLICATION_ELEMENT}"
			"-DSETTINGS_INSTANCE_ELEMENT=${ARG_SETTINGS_INSTANCE_ELEMENT}"
			"-DTEMPLATE=${template}"
			"-DOUTPUT=${outputQml}"
			-P "${generator}"
		DEPENDS "${settingsAcc}" "${applicationAcc}" "${template}" "${generator}"
		COMMENT "Generating SettingsConfigurator.qml for ${ARG_TARGET}"
		VERBATIM)

	# The .qrc only names the generated file: rcc depends on it, so it is generated before the resources are compiled.
	file(CONFIGURE OUTPUT "${outputQrc}" CONTENT
"<RCC>
	<qresource prefix=\"/qml\">
		<file alias=\"${ARG_RESOURCE_PATH}\">SettingsConfigurator.qml</file>
	</qresource>
</RCC>
")

	acf_wrap_resources(configuratorResources "${outputQrc}")
	target_sources(${ARG_TARGET} PRIVATE ${configuratorResources})
endfunction()
