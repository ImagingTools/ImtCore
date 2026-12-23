# ---------------------------------------------------------------------------
# cmake -DSCHEMA=<schema.json> [-DDEFAULTS_FILE=<file>] [-DCONFIGURATOR_QML=<SettingsConfigurator.qml>]
#       -DOUTPUT=<schema.json> -P SetSettingsSchemaDefaults.cmake
#
# Writes the schema of the settings of one application (imt_add_settings_resources).
#
# DEFAULTS_FILE: the defaults of the application (SETTINGS_DEFAULTS), one "<path>=<JSON value>" per line, the
# path of the IDs of the groups and of the parameter, e.g. Database/DatabaseName="puma_test". The value replaces
# "default" of the node; SettingsModel.js checks it as any default when the schema is loaded. A path not in the
# schema stops the build. A value must not hold ";".
#
# CONFIGURATOR_QML: the settings file of the application (settingsRelativePath of its SettingsConfigurator.qml).
# If it is not legacyFile of the schema (e.g. a test server with its own file), legacyFile becomes that file and
# file the file of the same name with the extension .json, as the application takes them with LegacyFilePath of
# ScriptedSettings. Agentino finds the location of the settings of a service by legacyFile.
# ---------------------------------------------------------------------------

foreach(requiredVariable SCHEMA OUTPUT)
	if(NOT DEFINED ${requiredVariable})
		message(FATAL_ERROR "SetSettingsSchemaDefaults: ${requiredVariable} is required")
	endif()
endforeach()

file(READ "${SCHEMA}" schema)

set(defaults "")
if(DEFINED DEFAULTS_FILE)
	# Without the encoding a line ends at its first character that is not ASCII
	file(STRINGS "${DEFAULTS_FILE}" defaults ENCODING UTF-8)
endif()

if(DEFINED CONFIGURATOR_QML)
	file(STRINGS "${CONFIGURATOR_QML}" relativePathLines REGEX "settingsRelativePath:" ENCODING UTF-8)
	string(REGEX MATCH "settingsRelativePath: \"([^\"]*)\"" relativePathLine "${relativePathLines}")
	if(relativePathLine STREQUAL "")
		# The schema would silently keep the settings files of another application
		message(FATAL_ERROR "SetSettingsSchemaDefaults: there is no settingsRelativePath in '${CONFIGURATOR_QML}'")
	endif()

	set(applicationLegacyFile "${CMAKE_MATCH_1}")

	string(JSON schemaLegacyFile ERROR_VARIABLE error GET "${schema}" legacyFile)
	if(error)
		set(schemaLegacyFile "")
	endif()

	if(NOT applicationLegacyFile STREQUAL "" AND NOT schemaLegacyFile STREQUAL "" AND NOT applicationLegacyFile STREQUAL schemaLegacyFile)
		get_filename_component(legacyDirectory "${applicationLegacyFile}" DIRECTORY)
		get_filename_component(legacyName "${applicationLegacyFile}" NAME_WLE)
		if(legacyDirectory STREQUAL "")
			set(applicationFile "${legacyName}.json")
		else()
			set(applicationFile "${legacyDirectory}/${legacyName}.json")
		endif()

		string(JSON schema SET "${schema}" legacyFile "\"${applicationLegacyFile}\"")
		string(JSON schema SET "${schema}" file "\"${applicationFile}\"")
	endif()
endif()

foreach(entry IN LISTS defaults)
	string(STRIP "${entry}" entry)
	if(entry STREQUAL "")
		continue()
	endif()

	string(FIND "${entry}" "=" separator)
	if(separator LESS 1)
		message(FATAL_ERROR "SetSettingsSchemaDefaults: '${entry}' is not <path>=<JSON value>")
	endif()

	string(SUBSTRING "${entry}" 0 ${separator} path)
	math(EXPR valueStart "${separator} + 1")
	string(SUBSTRING "${entry}" ${valueStart} -1 value)
	string(REPLACE "/" ";" ids "${path}")

	# The members of the node: parameters <index> parameters <index> ...
	set(members "")
	foreach(id IN LISTS ids)
		string(JSON count ERROR_VARIABLE error LENGTH "${schema}" ${members} parameters)
		if(error)
			message(FATAL_ERROR "SetSettingsSchemaDefaults: there is no group with the parameter '${path}' in '${SCHEMA}'")
		endif()

		set(found -1)
		if(count GREATER 0)
			math(EXPR lastIndex "${count} - 1")
			foreach(index RANGE ${lastIndex})
				string(JSON nodeId ERROR_VARIABLE error GET "${schema}" ${members} parameters ${index} id)
				if(NOT error AND nodeId STREQUAL id)
					set(found ${index})
					break()
				endif()
			endforeach()
		endif()

		if(found EQUAL -1)
			message(FATAL_ERROR "SetSettingsSchemaDefaults: there is no parameter '${path}' in '${SCHEMA}'")
		endif()

		list(APPEND members parameters ${found})
	endforeach()

	string(JSON nodeType ERROR_VARIABLE error GET "${schema}" ${members} type)
	if(nodeType STREQUAL "group")
		message(FATAL_ERROR "SetSettingsSchemaDefaults: '${path}' is a group, it has no default")
	endif()

	string(JSON schema ERROR_VARIABLE error SET "${schema}" ${members} default "${value}")
	if(error)
		message(FATAL_ERROR "SetSettingsSchemaDefaults: the default of '${path}' is not a JSON value: ${value}")
	endif()
endforeach()

file(WRITE "${OUTPUT}" "${schema}\n")
