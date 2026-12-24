
# ---------------------------------------------------------------------------
# imt_add_settings_resources(
#     TARGET <target>
#     SETTINGS_ACC <acc> SETTINGS_ELEMENT <element id>
#     APPLICATION_ACC <acc> APPLICATION_ELEMENT <element id>
#     [SETTINGS_INSTANCE_ELEMENT <element id or path of element ids>]
#     [CONNECTIONS_ELEMENT <element id>] [PARTITURA_DIRS <dir>...]
#     [SERVICE_VERSION <version>]
#     [VIEW_QML <qml file>]
#     [SETTINGS_SCHEMA <json file> [SETTINGS_DEFAULTS <path>=<JSON value>...]]
#     [OUTPUT_DIR <dir>]
#     [INSTALL_DESTINATION <dir> [INSTALL_COMPONENT <component>]])
#
# Creates the settings resources of an application at build time: the zip archive
# <binary name>.settingsResources.zip next to the binary of TARGET (the binary name
# without .exe, e.g. PumaServerPg.settingsResources.zip), holding
#
#   SettingsConfigurator.qml - generated from the ACC files: the location of the
#       settings file plus functions to get the path, read and write the file (see
#       GenerateSettingsConfiguratorQml.cmake for the ACC attributes);
#   settingsViewMain.qml - a copy of VIEW_QML, the main QML of the GUI of the
#       settings (the imtgui Configurator of the configurator of the application).
#   settings/schema.json, settings/SettingsModel.js - with SETTINGS_SCHEMA: settings
#       described by a schema instead of ACC files, read and written by
#       SettingsModel.js of ImtCore (Include/imtsettings/Js) by the application
#       (imtsettings), its configurator and Agentino alike. SETTINGS_DEFAULTS
#       gives the defaults of this application where they differ from the schema,
#       e.g. "Database/DatabaseName=\"puma_test\"" (see SetSettingsSchemaDefaults.cmake):
#       the schema in the archive has them, so the application and Agentino agree.
#       The files of the schema in the archive are those of the application: where
#       the settings file of SettingsConfigurator.qml (DefaultPath of SETTINGS_ELEMENT)
#       is not legacyFile of the schema, e.g. for a test server, legacyFile is that
#       file and file is the file of the same name with the extension .json, as the
#       application takes them with LegacyFilePath of ScriptedSettings.
#
# The files are not compiled into the binary: Agentino reads them from the archive
# without unpacking it, so the binary may be packed or encrypted.
#
# With CONNECTIONS_ELEMENT (the ConnectionCollection of the settings ACC)
# SettingsConfigurator.qml also describes the connections and the tracing level of
# a service and gets and sets them in the settings file: Agentino gets the settings
# of the service from it. The references of the connections into composites of
# other packages are looked up in PARTITURA_DIRS (default: the Partitura of
# SETTINGS_ACC and of ImtCore).
#
# The schema of the application is checked when the archive is created, by describe() of
# SettingsModel.js run with Node.js (CheckSettingsSchema.js): an error in it stops the build,
# as it would stop the application when it loads its settings. Node.js is NODE_EXE, else
# 3rdParty/nodejs/node.exe of ImtCore on Windows, else node on the PATH; without it the schema
# is not checked (a warning at the configuration).
#
# The archive is created again when one of the ACC files (also of the composites
# read from PARTITURA_DIRS), VIEW_QML, SETTINGS_SCHEMA, SettingsModel.js, the
# template or the generator changes. With INSTALL_DESTINATION
# it is installed there next to the binary (named after OUTPUT_NAME of TARGET, else
# after TARGET).
#
# Usage in an application:
#   - call it after ${ACFDIR}/Config/CMake/ApplicationConfig.cmake (TARGET and its
#     output directory must exist), for example:
#
#       include(${IMTCOREDIR}/Config/CMake/SettingsResources.cmake)
#       imt_add_settings_resources(
#           TARGET ${PROJECT_NAME}
#           SETTINGS_ACC "<...>/MySettings.acc"
#           SETTINGS_ELEMENT FileAutoPersistence
#           APPLICATION_ACC "${PROJECT_SOURCE_DIR}/../${PROJECT_NAME}.acc"
#           APPLICATION_ELEMENT Application
#           CONNECTIONS_ELEMENT ConnectionCollection
#           VIEW_QML "<...>/MyServerConfigurator.qml")
#
#   - the ACC files must set DefaultPath and LocationType of SETTINGS_ELEMENT and,
#     for LocationType 104 and 105, CompanyName of APPLICATION_ELEMENT.
#   - deploy the archive with the binary (it is in the output directory of TARGET).
# ---------------------------------------------------------------------------

# The paths of the DEPFILE below, whatever the version of the application asks for
cmake_policy(SET CMP0116 NEW)

set(IMT_SETTINGS_RESOURCES_DIR "${CMAKE_CURRENT_LIST_DIR}")

# Node.js for the check of the schemas (CheckSettingsSchema.js): IMT_SETTINGS_SCHEMA_NODE, empty if there is none
function(imt_find_settings_schema_node)
	if(IMT_SETTINGS_SCHEMA_NODE AND EXISTS "${IMT_SETTINGS_SCHEMA_NODE}")
		return()
	endif()

	set(candidates)
	if(NODE_EXE)
		list(APPEND candidates "${NODE_EXE}")
	endif()
	if(WIN32)
		get_filename_component(bundledNode "${IMT_SETTINGS_RESOURCES_DIR}/../../3rdParty/nodejs/node.exe" ABSOLUTE)
		list(APPEND candidates "${bundledNode}")
	endif()
	find_program(IMT_SETTINGS_SCHEMA_NODE_ON_PATH NAMES node)
	if(IMT_SETTINGS_SCHEMA_NODE_ON_PATH)
		list(APPEND candidates "${IMT_SETTINGS_SCHEMA_NODE_ON_PATH}")
	endif()

	# A Git LFS pointer instead of node.exe does not run
	foreach(candidate ${candidates})
		execute_process(COMMAND "${candidate}" --version RESULT_VARIABLE result OUTPUT_QUIET ERROR_QUIET)
		if(result EQUAL 0)
			set(IMT_SETTINGS_SCHEMA_NODE "${candidate}" CACHE INTERNAL "Node.js checking the settings schemas")
			return()
		endif()
	endforeach()

	get_property(isWarned GLOBAL PROPERTY IMT_SETTINGS_SCHEMA_NODE_WARNED)
	if(NOT isWarned)
		set_property(GLOBAL PROPERTY IMT_SETTINGS_SCHEMA_NODE_WARNED TRUE)
		message(WARNING "imt_add_settings_resources: Node.js was not found (NODE_EXE, 3rdParty/nodejs of ImtCore, node on the PATH): "
			"the settings schemas are not checked when the settings resources are built")
	endif()
endfunction()

function(imt_add_settings_resources)
	cmake_parse_arguments(ARG
		""
		"TARGET;SETTINGS_ACC;SETTINGS_ELEMENT;APPLICATION_ACC;APPLICATION_ELEMENT;SETTINGS_INSTANCE_ELEMENT;CONNECTIONS_ELEMENT;SERVICE_VERSION;VIEW_QML;SETTINGS_SCHEMA;OUTPUT_DIR;INSTALL_DESTINATION;INSTALL_COMPONENT"
		"PARTITURA_DIRS;SETTINGS_DEFAULTS"
		${ARGN})

	foreach(requiredArg TARGET SETTINGS_ACC SETTINGS_ELEMENT APPLICATION_ACC APPLICATION_ELEMENT)
		if(NOT ARG_${requiredArg})
			message(FATAL_ERROR "imt_add_settings_resources: ${requiredArg} is required")
		endif()
	endforeach()

	if(NOT TARGET ${ARG_TARGET})
		message(FATAL_ERROR "imt_add_settings_resources: TARGET ${ARG_TARGET} does not exist yet")
	endif()

	if(ARG_UNPARSED_ARGUMENTS)
		message(FATAL_ERROR "imt_add_settings_resources: unknown arguments ${ARG_UNPARSED_ARGUMENTS}")
	endif()

	if(NOT ARG_OUTPUT_DIR)
		set(ARG_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/SettingsResources")
	endif()

	get_filename_component(settingsAcc "${ARG_SETTINGS_ACC}" ABSOLUTE)
	get_filename_component(applicationAcc "${ARG_APPLICATION_ACC}" ABSOLUTE)
	foreach(accFile "${settingsAcc}" "${applicationAcc}")
		if(NOT EXISTS "${accFile}")
			message(FATAL_ERROR "imt_add_settings_resources: '${accFile}' does not exist")
		endif()
	endforeach()

	if(NOT ARG_PARTITURA_DIRS)
		get_filename_component(settingsPackageDir "${settingsAcc}" DIRECTORY)
		get_filename_component(settingsPartituraDir "${settingsPackageDir}" DIRECTORY)
		set(ARG_PARTITURA_DIRS "${settingsPartituraDir}")
		if(DEFINED IMTCOREDIR)
			list(APPEND ARG_PARTITURA_DIRS "${IMTCOREDIR}/Partitura")
		endif()
	endif()

	# A list in an argument of the command would be split: the generator splits it at "|"
	list(JOIN ARG_PARTITURA_DIRS "|" partituraDirs)

	set(template "${IMT_SETTINGS_RESOURCES_DIR}/SettingsConfigurator.qml.in")
	set(generator "${IMT_SETTINGS_RESOURCES_DIR}/GenerateSettingsConfiguratorQml.cmake")

	# The files of the archive are gathered under their names in the archive
	set(contentDir "${ARG_OUTPUT_DIR}/Content")
	set(configuratorQml "${contentDir}/SettingsConfigurator.qml")
	set(configuratorDepFile "${ARG_OUTPUT_DIR}/SettingsConfigurator.qml.d")

	add_custom_command(
		OUTPUT "${configuratorQml}"
		COMMAND "${CMAKE_COMMAND}"
			"-DSETTINGS_ACC=${settingsAcc}"
			"-DSETTINGS_ELEMENT=${ARG_SETTINGS_ELEMENT}"
			"-DAPPLICATION_ACC=${applicationAcc}"
			"-DAPPLICATION_ELEMENT=${ARG_APPLICATION_ELEMENT}"
			"-DSETTINGS_INSTANCE_ELEMENT=${ARG_SETTINGS_INSTANCE_ELEMENT}"
			"-DCONNECTIONS_ELEMENT=${ARG_CONNECTIONS_ELEMENT}"
			"-DPARTITURA_DIRS=${partituraDirs}"
			"-DSERVICE_VERSION=${ARG_SERVICE_VERSION}"
			"-DTEMPLATE=${template}"
			"-DOUTPUT=${configuratorQml}"
			"-DDEPFILE=${configuratorDepFile}"
			-P "${generator}"
		DEPENDS "${settingsAcc}" "${applicationAcc}" "${template}" "${generator}"
		DEPFILE "${configuratorDepFile}"
		COMMENT "Generating SettingsConfigurator.qml for ${ARG_TARGET}"
		VERBATIM)

	set(archiveFiles "SettingsConfigurator.qml")
	set(archiveDepends "${configuratorQml}")
	set(copyViewCommand "")
	if(ARG_VIEW_QML)
		get_filename_component(viewQml "${ARG_VIEW_QML}" ABSOLUTE)
		if(NOT EXISTS "${viewQml}")
			message(FATAL_ERROR "imt_add_settings_resources: VIEW_QML '${viewQml}' does not exist")
		endif()

		list(APPEND archiveFiles "settingsViewMain.qml")
		list(APPEND archiveDepends "${viewQml}")
		set(copyViewCommand COMMAND "${CMAKE_COMMAND}" -E copy "${viewQml}" "${contentDir}/settingsViewMain.qml")
	endif()

	set(copySchemaCommand "")
	if(ARG_SETTINGS_SCHEMA)
		get_filename_component(settingsSchema "${ARG_SETTINGS_SCHEMA}" ABSOLUTE)
		if(NOT EXISTS "${settingsSchema}")
			message(FATAL_ERROR "imt_add_settings_resources: SETTINGS_SCHEMA '${settingsSchema}' does not exist")
		endif()

		set(settingsModel "${IMT_SETTINGS_RESOURCES_DIR}/../../Include/imtsettings/Js/SettingsModel.js")
		get_filename_component(settingsModel "${settingsModel}" ABSOLUTE)

		list(APPEND archiveFiles "settings/schema.json" "settings/SettingsModel.js")
		list(APPEND archiveDepends "${settingsSchema}" "${settingsModel}")

		# The schema of this application: its settings files (from SettingsConfigurator.qml) and its defaults
		set(defaultsScript "${IMT_SETTINGS_RESOURCES_DIR}/SetSettingsSchemaDefaults.cmake")
		list(APPEND archiveDepends "${defaultsScript}")
		set(defaultsArgument "")
		if(ARG_SETTINGS_DEFAULTS)
			# The defaults of this application in a file (a list in an argument of the command would be split);
			# written only when they change, so the archive is not created again at every configuration
			set(defaultsFile "${ARG_OUTPUT_DIR}/SettingsDefaults.txt")
			list(JOIN ARG_SETTINGS_DEFAULTS "\n" defaultsContent)
			file(CONFIGURE OUTPUT "${defaultsFile}" CONTENT "${defaultsContent}\n" @ONLY)
			list(APPEND archiveDepends "${defaultsFile}")
			set(defaultsArgument "-DDEFAULTS_FILE=${defaultsFile}")
		endif()

		set(copySchemaFileCommand
			COMMAND "${CMAKE_COMMAND}" "-DSCHEMA=${settingsSchema}" ${defaultsArgument}
					"-DCONFIGURATOR_QML=${configuratorQml}"
					"-DOUTPUT=${contentDir}/settings/schema.json" -P "${defaultsScript}")

		# The schema of the application, with its defaults, as the application will load it
		set(checkSchemaCommand "")
		imt_find_settings_schema_node()
		if(IMT_SETTINGS_SCHEMA_NODE)
			set(checkScript "${IMT_SETTINGS_RESOURCES_DIR}/CheckSettingsSchema.js")
			list(APPEND archiveDepends "${checkScript}")
			set(checkSchemaCommand
				COMMAND "${IMT_SETTINGS_SCHEMA_NODE}" "${checkScript}" "${settingsModel}" "${contentDir}/settings/schema.json"
						"${settingsSchema}" "${ARG_TARGET}")
		endif()

		set(copySchemaCommand
			COMMAND "${CMAKE_COMMAND}" -E make_directory "${contentDir}/settings"
			${copySchemaFileCommand}
			${checkSchemaCommand}
			COMMAND "${CMAKE_COMMAND}" -E copy "${settingsModel}" "${contentDir}/settings/SettingsModel.js")
	elseif(ARG_SETTINGS_DEFAULTS)
		message(FATAL_ERROR "imt_add_settings_resources: SETTINGS_DEFAULTS needs SETTINGS_SCHEMA")
	endif()

	# Name of the binary without .exe (the postfixes of the configurations are not used by ACF)
	get_target_property(binaryName ${ARG_TARGET} OUTPUT_NAME)
	if(NOT binaryName)
		set(binaryName "${ARG_TARGET}")
	endif()
	set(archiveName "${binaryName}.settingsResources.zip")

	# ACF builds one configuration per build directory: the archive is created right in the output directory of
	# the binary, so it is up to date also when only the ACC files or the QML changed (the binary is not linked then).
	# Otherwise it is created in OUTPUT_DIR and copied next to the binary after the binary is built.
	get_target_property(binaryDir ${ARG_TARGET} RUNTIME_OUTPUT_DIRECTORY)
	get_property(isMultiConfig GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
	if(binaryDir AND NOT isMultiConfig AND NOT binaryDir MATCHES "\\$<")
		get_filename_component(binaryDir "${binaryDir}" ABSOLUTE)
		set(archive "${binaryDir}/${archiveName}")
	else()
		set(binaryDir "")
		set(archive "${ARG_OUTPUT_DIR}/${archiveName}")
	endif()

	get_filename_component(archiveDir "${archive}" DIRECTORY)
	add_custom_command(
		OUTPUT "${archive}"
		${copyViewCommand}
		${copySchemaCommand}
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${archiveDir}"
		COMMAND "${CMAKE_COMMAND}" -E rm -f "${archive}"
		COMMAND "${CMAKE_COMMAND}" -E tar cf "${archive}" --format=zip -- ${archiveFiles}
		WORKING_DIRECTORY "${contentDir}"
		DEPENDS ${archiveDepends}
		COMMENT "Creating ${archiveName}"
		VERBATIM)

	add_custom_target(${ARG_TARGET}SettingsResources DEPENDS "${archive}")
	add_dependencies(${ARG_TARGET} ${ARG_TARGET}SettingsResources)

	if(NOT binaryDir)
		add_custom_command(TARGET ${ARG_TARGET} POST_BUILD
			COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${archive}" "$<TARGET_FILE_DIR:${ARG_TARGET}>/$<TARGET_FILE_BASE_NAME:${ARG_TARGET}>.settingsResources.zip"
			VERBATIM)
	endif()

	if(ARG_INSTALL_DESTINATION)
		if(ARG_INSTALL_COMPONENT)
			install(FILES "${archive}" DESTINATION "${ARG_INSTALL_DESTINATION}" COMPONENT ${ARG_INSTALL_COMPONENT} RENAME "${archiveName}")
		else()
			install(FILES "${archive}" DESTINATION "${ARG_INSTALL_DESTINATION}" RENAME "${archiveName}")
		endif()
	endif()
endfunction()
