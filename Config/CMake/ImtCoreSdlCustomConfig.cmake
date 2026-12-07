include (${CMAKE_CURRENT_LIST_DIR}/ImtSdlConfig.cmake)
set(IMT_CONFIG_CMAKE_PATH "${CMAKE_CURRENT_LIST_DIR}/..")

##< The suffix of the '<Schema>Objects' files (QObject based classes and QML types registration).
##< WARNING it MUST be equal to \c ISdlProcessArgumentsParser::s_objectsFileSuffix
set(IMT_SDL_OBJECTS_SUFFIX "Objects")


## DEPRECATED
## TODO remove it
## WARNING do not use it
macro(ImtCoreGetSdlDeps)
	set(booleanArgs)
	set(oneValueArgs INPUT OUT_DIR RESULT_VARIABLE)
	set(multiValueArgs MODIFICATORS)
	cmake_parse_arguments(ARG "${booleanArgs}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

	GetSdlGeneratorPath(SDL_GENERATOR_EXE_PATH)

	set (CUSTOM_PYTHON OFF)
	if (NOT PYTHONEXE)
		set (CUSTOM_PYTHON ON)
		set(PYTHONEXE "$ENV{PYTHONEXE}")
		
		if(PYTHONEXE STREQUAL "")
			if (WIN32 AND NOT ANDROID)
				set(PYTHONEXE python.exe)
			else()
				set(PYTHONEXE python3)
			endif()
		endif()
	endif()

	set(SDL_DEPS_GENERATION_COMMAND ${PYTHONEXE} ${IMT_CONFIG_CMAKE_PATH}/Python/SdlFileNameExtractor.py -S ${ARG_INPUT} -O ${ARG_OUT_DIR} ${ARG_MODIFICATORS})
	set(SDL_ERRORS_FILE_PATH "${ARG_OUT_DIR}/__SDL__DependsList_errors.txt")


	file(MAKE_DIRECTORY ${ARG_OUT_DIR})

	message(VERBOSE "EXEC: ${SDL_DEPS_GENERATION_COMMAND} --generator=CMake-pipe")

	execute_process(
		COMMAND
			${SDL_DEPS_GENERATION_COMMAND} --generator=CMake-pipe
		ERROR_FILE
			${SDL_ERRORS_FILE_PATH}
		RESULT_VARIABLE
			SDL_DEPS_GENERATION_RESULT_CODE
		OUTPUT_VARIABLE
			SDL_DEPS_VAR
	)

	# remove empty elements
	# join a|b|c
	list(JOIN SDL_DEPS_VAR "|" SDL_DEPS_VAR)
	# remove a||c -> a|c
	string(REGEX REPLACE "\\|\\|" "|" SDL_DEPS_VAR "${SDL_DEPS_VAR}")
	# remove last empty a|c| -> a|c
	string(REGEX REPLACE "\\|$" "" SDL_DEPS_VAR "${SDL_DEPS_VAR}")
	# transform into a list
	string(REPLACE "|" ";" SDL_DEPS_VAR "${SDL_DEPS_VAR}")

	if(NOT SDL_DEPS_GENERATION_RESULT_CODE EQUAL 0)
		message(WARNING "SDL Can't create dependency list")
		message(WARNING "${SDL_DEPS_VAR}")

		file(STRINGS ${SDL_ERRORS_FILE_PATH} ERRORS2_SDL_DEPS_LIST)
		message(WARNING "${ERRORS2_SDL_DEPS_LIST}")

		message(STATUS "EXEC: ${SDL_DEPS_GENERATION_COMMAND}")
		message(FATAL_ERROR "SDL finished unexpected. Error code: [${SDL_DEPS_GENERATION_RESULT_CODE}]")
	endif()

	set(${ARG_RESULT_VARIABLE} ${SDL_DEPS_VAR})

	# cleanup on success
	file(REMOVE ${SDL_ERRORS_FILE_PATH})
	if (CUSTOM_PYTHON)
		unset(PYTHONEXE)
	endif()
	unset(CUSTOM_PYTHON)

endmacro()


macro(ImtCoreGetStaticCppDeps)
	set(booleanArgs NO_OBJECTS)
	set(oneValueArgs INPUT OUT_DIR RESULT_VARIABLE)
	set(multiValueArgs)
	cmake_parse_arguments(ARG "${booleanArgs}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

	get_filename_component(SDL_SCHEMA_NAME ${ARG_INPUT} NAME_WE)
	set(SDL_DEPS_VAR)
	list(APPEND SDL_DEPS_VAR "${ARG_OUT_DIR}/${PROJECT_NAME}/SDL/${ARG_VERSION}/CPP/${SDL_SCHEMA_NAME}.h")
	list(APPEND SDL_DEPS_VAR "${ARG_OUT_DIR}/${PROJECT_NAME}/SDL/${ARG_VERSION}/CPP/${SDL_SCHEMA_NAME}_fwd.h")
	list(APPEND SDL_DEPS_VAR "${ARG_OUT_DIR}/${PROJECT_NAME}/SDL/${ARG_VERSION}/CPP/${SDL_SCHEMA_NAME}.cpp")
	if (NOT ARG_NO_OBJECTS)
		list(APPEND SDL_DEPS_VAR "${ARG_OUT_DIR}/${PROJECT_NAME}/SDL/${ARG_VERSION}/CPP/${SDL_SCHEMA_NAME}${IMT_SDL_OBJECTS_SUFFIX}.h")
	endif()

	set(${ARG_RESULT_VARIABLE} ${SDL_DEPS_VAR})
	message(VERBOSE "static CXX deps for schema: ${ARG_INPUT}: ${SDL_DEPS_VAR}")
endmacro()


macro(ImtCoreGetStaticQmlDeps)
	set(booleanArgs)
	set(oneValueArgs INPUT OUT_DIR RESULT_VARIABLE)
	set(multiValueArgs)
	cmake_parse_arguments(ARG "${booleanArgs}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

	get_filename_component(SDL_SCHEMA_NAME ${ARG_INPUT} NAME_WE)
	set(SDL_DEPS_VAR)
	# list(APPEND SDL_DEPS_VAR "${ARG_OUT_DIR}/${PROJECT_NAME}/SDL/${ARG_VERSION}/QML/${SDL_SCHEMA_NAME}Sdl.qrc")
	# BUG QML output dir calculates wrong TODO fix it
	string(LENGTH "${PROJECT_NAME}" PROJECT_NAME_LEN)
	math(EXPR PROJECT_NAME_LEN "${PROJECT_NAME_LEN} - 3")
	string(SUBSTRING "${PROJECT_NAME}" 0 ${PROJECT_NAME_LEN} SDL_TARGET_NAME)
	set(SDL_TARGET_NAME "${SDL_TARGET_NAME}${SDL_SCHEMA_NAME}Sdl")
	list(APPEND SDL_DEPS_VAR "${ARG_OUT_DIR}/${ARG_VERSION}/QML/${SDL_TARGET_NAME}/${SDL_TARGET_NAME}.qrc")

	set(${ARG_RESULT_VARIABLE} ${SDL_DEPS_VAR})
	message(VERBOSE "static QML deps for schema: ${ARG_INPUT}: ${SDL_DEPS_VAR}")
endmacro()




function(ImtCoreAddSdlHeaderIncludePath ARG_SDL_PATH)
	if (NOT GLOBAL_SDL_SEARCH_PATHS)
		set(GLOBAL_SDL_SEARCH_PATHS ${ARG_SDL_PATH}
			CACHE
			STRING "List of directories to search for generated header files, used by SDL code generator"
			FORCE
		)

	else()
		list(APPEND GLOBAL_SDL_SEARCH_PATHS ${ARG_SDL_PATH})
		list(REMOVE_DUPLICATES GLOBAL_SDL_SEARCH_PATHS)
		set(GLOBAL_SDL_SEARCH_PATHS ${GLOBAL_SDL_SEARCH_PATHS}
			CACHE
			STRING "List of directories to search for generated header files, used by SDL code generator"
			FORCE
		)
	endif()
endfunction()


function(ImtCoreAddSchemaSearchPath ARG_SDL_PATH)
	if (NOT GLOBAL_SDL_SCHEMA_SEARCH_PATHS)
		set(GLOBAL_SDL_SCHEMA_SEARCH_PATHS ${ARG_SDL_PATH}
			CACHE
			STRING "List of directories to search for schema files, used by SDL code generator"
			FORCE
		)

	else()
		list(APPEND GLOBAL_SDL_SCHEMA_SEARCH_PATHS ${ARG_SDL_PATH})
		list(REMOVE_DUPLICATES GLOBAL_SDL_SCHEMA_SEARCH_PATHS)
		set(GLOBAL_SDL_SCHEMA_SEARCH_PATHS ${GLOBAL_SDL_SCHEMA_SEARCH_PATHS}
			CACHE
			STRING "List of directories to search for schema files, used by SDL code generator"
			FORCE
		)
	endif()
endfunction()


macro (ImtCoreCustomConfigureSdlCpp)
	set(booleanArgs
				NO_OBJECTS)
	set(oneValueArgs
				SCHEMA_PATH
				VERSION
				SOURCE_NAME
				EXTRA_DEPS
				FOUND_DEPS
				CUSTOM_OUTPUT_ROOT_DIR_PATH)
	cmake_parse_arguments(ARG "${booleanArgs}" "${oneValueArgs}" "" ${ARGN})

	get_filename_component(SCHEMA_NAME "${ARG_SCHEMA_PATH}" NAME_WE)

	set (SDL_OUTPUT_ROOT_DIRECTORY "${AUX_INCLUDE_DIR}")

	if (ARG_CUSTOM_OUTPUT_ROOT_DIR_PATH)
		set (SDL_OUTPUT_ROOT_DIRECTORY "${ARG_CUSTOM_OUTPUT_ROOT_DIR_PATH}")
	endif()

	set(SDL_CPP_OUTPUT_DIRECTORY "${SDL_OUTPUT_ROOT_DIRECTORY}/${PROJECT_NAME}/SDL/${ARG_VERSION}/CPP")
	set(DEP_FILE_PATH "${SDL_CPP_OUTPUT_DIRECTORY}/${SCHEMA_NAME}.depfile")

	set(CUSTOM_MODIFICATORS)
	list(APPEND CUSTOM_MODIFICATORS "--config=${IMT_CONFIG_CMAKE_PATH}/SDL/CommonCXX.cfg") ##< Use config file
	list(APPEND CUSTOM_MODIFICATORS "--generator=DEPFILE:${DEP_FILE_PATH}") ##< use depfile
	list(APPEND CUSTOM_MODIFICATORS "--CPP")
	list(APPEND CUSTOM_MODIFICATORS "--include-moc") ##< the source file includes the moc output, see below
	set(SDL_STATIC_DEPS_ARGS)
	if (ARG_NO_OBJECTS)
		list(APPEND CUSTOM_MODIFICATORS "--no-objects") ##< do not generate the '<Schema>Objects' files (QObject based classes and QML types registration)
		list(APPEND SDL_STATIC_DEPS_ARGS NO_OBJECTS)
	endif()

	list(LENGTH GLOBAL_SDL_SEARCH_PATHS SDL_PATHS_COUNT)
	if (SDL_PATHS_COUNT GREATER 0)
		foreach(SDL_SEARCH_PATH ${GLOBAL_SDL_SEARCH_PATHS})
			list(APPEND CUSTOM_MODIFICATORS "-H${SDL_SEARCH_PATH}")
		endforeach()
	endif()

	list(LENGTH GLOBAL_SDL_SCHEMA_SEARCH_PATHS SDL_SCHEMA_PATHS_COUNT)
	if (SDL_SCHEMA_PATHS_COUNT GREATER 0 )
		foreach(SDL_SEARCH_PATH ${GLOBAL_SDL_SCHEMA_SEARCH_PATHS})
			list(APPEND CUSTOM_MODIFICATORS "-I${SDL_SEARCH_PATH}")
		endforeach()
	endif()

	ImtCoreGetStaticCppDeps(
		INPUT
			"${ARG_SCHEMA_PATH}"
		OUT_DIR
			"${SDL_OUTPUT_ROOT_DIRECTORY}"
		RESULT_VARIABLE
			FOUND_DEPS
		${SDL_STATIC_DEPS_ARGS}
	)

	set(${ARG_FOUND_DEPS} "${FOUND_DEPS}")

	# Different schemas MUST NOT generate the same file, for example schemas 'Foo' and 'FooObjects':
	# 'FooObjects.h' is the objects header of the 'Foo' schema and the main header of the 'FooObjects' one
	get_property(SDL_REGISTERED_OUTPUTS GLOBAL PROPERTY IMT_SDL_GENERATED_OUTPUTS)
	foreach(SDL_OUTPUT ${FOUND_DEPS})
		if ("${SDL_OUTPUT}" IN_LIST SDL_REGISTERED_OUTPUTS)
			message(FATAL_ERROR "SDL output file collision: '${SDL_OUTPUT}' is already generated from another schema, but '${ARG_SCHEMA_PATH}' (${PROJECT_NAME}) produces it too. Rename the schema.")
		endif()
		set_property(GLOBAL APPEND PROPERTY IMT_SDL_GENERATED_OUTPUTS "${SDL_OUTPUT}")
	endforeach()

	message(VERBOSE "CPP: FOUND for ${PROJECT_NAME} DEPS: ${FOUND_DEPS}")

	GetSdlGeneratorPath(SDL_GENERATOR_EXE_PATH)

	add_custom_command(
		OUTPUT
			${FOUND_DEPS}
		COMMAND
			${SDL_GENERATOR_EXE_PATH}
		ARGS
			-GS ${ARG_SCHEMA_PATH} -O "${SDL_OUTPUT_ROOT_DIRECTORY}" ${CUSTOM_MODIFICATORS}
		DEPENDS
			${SDL_GENERATOR_EXE_PATH} "${ARG_EXTRA_DEPS}"
		DEPFILE
			${DEP_FILE_PATH}
		COMMENT
			"[CPP:SDL::${PROJECT_NAME}] Creating classes for schema ${ARG_SCHEMA_PATH}"
		VERBATIM)

	target_sources(${PROJECT_NAME} PRIVATE ${FOUND_DEPS})

	# the generated source file includes the moc output of its headers (one translation unit per schema),
	# so it is created next to it and is not compiled separately
	set(SDL_MOC_SOURCES)
	foreach(SDL_HEADER ${FOUND_DEPS})
		# match the extension only: a '.h' elsewhere in the path (e.g. home directory 'first.last') also selects the .cpp,
		# whose empty moc output then overwrites the header's
		if ("${SDL_HEADER}" MATCHES "\\.h$" AND NOT "${SDL_HEADER}" MATCHES "_fwd\\.h$")
			get_filename_component(SDL_HEADER_NAME "${SDL_HEADER}" NAME_WE)
			set(SDL_MOC_SOURCE "${SDL_CPP_OUTPUT_DIRECTORY}/moc_${SDL_HEADER_NAME}.cpp")
			qt6_generate_moc("${SDL_HEADER}" "${SDL_MOC_SOURCE}")
			list(APPEND SDL_MOC_SOURCES "${SDL_MOC_SOURCE}")
		endif ()
	endforeach()

	set_source_files_properties(${SDL_MOC_SOURCES} PROPERTIES HEADER_FILE_ONLY ON)
	target_sources(${PROJECT_NAME} PRIVATE ${SDL_MOC_SOURCES})
	set_source_files_properties("${SDL_CPP_OUTPUT_DIRECTORY}/${SCHEMA_NAME}.cpp" PROPERTIES OBJECT_DEPENDS "${SDL_MOC_SOURCES}")

	message(VERBOSE "EXEC: ${SDL_GENERATOR_EXE_PATH} -GS ${ARG_SCHEMA_PATH} -O ${SDL_OUTPUT_ROOT_DIRECTORY} ${CUSTOM_MODIFICATORS}")

endmacro()


macro (ImtCoreCustomConfigureSdlQml)
	set(oneValueArgs
		SCHEMA_PATH
			VERSION
			QML_NAME
			EXTRA_DEPS
			FOUND_DEPS
			CUSTOM_OUTPUT_ROOT_DIR_PATH)
	cmake_parse_arguments(ARG "" "${oneValueArgs}" "" ${ARGN})


	set (SDL_OUTPUT_ROOT_DIRECTORY "${AUX_INCLUDE_DIR}")
	if (ARG_CUSTOM_OUTPUT_ROOT_DIR_PATH)
		set (SDL_OUTPUT_ROOT_DIRECTORY "${ARG_CUSTOM_OUTPUT_ROOT_DIR_PATH}")
	endif()
	set(SDL_OUTPUT_DIRECTORY "${SDL_OUTPUT_ROOT_DIRECTORY}/${PROJECT_NAME}/SDL")

	set(MODIFICATORS)

	get_filename_component(SCHEMA_NAME "${ARG_SCHEMA_PATH}" NAME_WE)
	set(DEP_FILE_PATH "${SDL_OUTPUT_DIRECTORY}/${ARG_VERSION}/QML/${SCHEMA_NAME}.depfile")

	list(APPEND MODIFICATORS "--QML")
	list(APPEND MODIFICATORS "--use-all-modificators")
	list(APPEND MODIFICATORS "--generator=DEPFILE:${DEP_FILE_PATH}") ##< use depfile

	list(LENGTH GLOBAL_SDL_SCHEMA_SEARCH_PATHS SDL_SCHEMA_PATHS_COUNT)
	if (SDL_SCHEMA_PATHS_COUNT GREATER 0 )
		foreach(SDL_SEARCH_PATH ${GLOBAL_SDL_SCHEMA_SEARCH_PATHS})
			list(APPEND MODIFICATORS "-I${SDL_SEARCH_PATH}")
		endforeach()
	endif()

	ImtCoreGetStaticQmlDeps(
		INPUT
			"${ARG_SCHEMA_PATH}"
		OUT_DIR
			"${SDL_OUTPUT_DIRECTORY}"
		MODIFICATORS
			"${MODIFICATORS}"
		RESULT_VARIABLE
			FOUND_DEPS
	)

	set(${ARG_FOUND_DEPS} "${FOUND_DEPS}")

	message(VERBOSE "QML DEP FOUND for ${PROJECT_NAME} DEPS: ${FOUND_DEPS} ")

	GetSdlGeneratorPath(SDL_GENERATOR_EXE_PATH)
	add_custom_command(
		OUTPUT
			${FOUND_DEPS}
		COMMAND
			${SDL_GENERATOR_EXE_PATH}
		ARGS
			-GS ${ARG_SCHEMA_PATH} -O "${SDL_OUTPUT_DIRECTORY}" ${MODIFICATORS}
		DEPENDS
			${SDL_GENERATOR_EXE_PATH} "${ARG_EXTRA_DEPS}"
		DEPFILE
			${DEP_FILE_PATH}
		COMMENT
			"[QML:SDL::${PROJECT_NAME}] Creating resources for schema ${ARG_SCHEMA_PATH}"
		VERBATIM)

	message(VERBOSE "EXEC: ${SDL_GENERATOR_EXE_PATH} -GS ${ARG_SCHEMA_PATH} -O ${SDL_OUTPUT_DIRECTORY} ${MODIFICATORS}")

	ImtFutureResourceWrap (
		${PROJECT_NAME}
		"${FOUND_DEPS}"
	)

	set(SDL_QML_VERSION_DIR "${SDL_OUTPUT_DIRECTORY}/${ARG_VERSION}/QML")
	set_property(GLOBAL APPEND PROPERTY "IMT_SDL_QML_SCHEMAS:${SDL_QML_VERSION_DIR}" "${SCHEMA_NAME}")
	get_property(SDL_QML_DIRS GLOBAL PROPERTY IMT_SDL_QML_DIRS)
	if (NOT SDL_QML_DIRS)
		# the arguments of a deferred call are evaluated when it runs, so it takes none and reads the global properties
		cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL ImtCorePruneRemovedSdlQmlDirs)
	endif()
	if (NOT SDL_QML_VERSION_DIR IN_LIST SDL_QML_DIRS)
		set_property(GLOBAL APPEND PROPERTY IMT_SDL_QML_DIRS "${SDL_QML_VERSION_DIR}")
	endif()
endmacro()


#! Runs at the end of the configuration, when all schemas are known: prunes every SDL QML folder configured in it.
function (ImtCorePruneRemovedSdlQmlDirs)
	get_property(SDL_QML_DIRS GLOBAL PROPERTY IMT_SDL_QML_DIRS)
	foreach (SDL_QML_DIR ${SDL_QML_DIRS})
		ImtCorePruneRemovedSdlQml("${SDL_QML_DIR}")
	endforeach()
endfunction()


#! Removes the QML output of schemas that are no longer configured in \param QML_DIR:
#! their module folders, depfiles and entries in 'generation_info.json', which the generator only ever extends.
function (ImtCorePruneRemovedSdlQml QML_DIR)
	get_property(CONFIGURED_SCHEMAS GLOBAL PROPERTY "IMT_SDL_QML_SCHEMAS:${QML_DIR}")
	cmake_path(NORMAL_PATH QML_DIR OUTPUT_VARIABLE NORMAL_QML_DIR)
	string(REGEX REPLACE "/$" "" NORMAL_QML_DIR "${NORMAL_QML_DIR}")

	file(GLOB DEP_FILES "${QML_DIR}/*.depfile")

	set(REMOVED_DEP_FILES)
	set(REMOVED_MODULE_DIRS)
	foreach (DEP_FILE ${DEP_FILES})
		get_filename_component(DEP_SCHEMA_NAME "${DEP_FILE}" NAME_WE)
		if (DEP_SCHEMA_NAME IN_LIST CONFIGURED_SCHEMAS)
			continue()
		endif()

		# the first line of a depfile is '<module dir>/<module>.qrc : <dependencies>'
		file(STRINGS "${DEP_FILE}" DEP_FIRST_LINE LIMIT_COUNT 1)
		string(REPLACE "\\ " " " DEP_FIRST_LINE "${DEP_FIRST_LINE}")
		if (DEP_FIRST_LINE MATCHES "^(.+)/[^/]+\\.qrc[ \t]*:")
			cmake_path(NORMAL_PATH CMAKE_MATCH_1 OUTPUT_VARIABLE MODULE_DIR)
			string(REGEX REPLACE "/$" "" MODULE_DIR "${MODULE_DIR}")
			cmake_path(GET MODULE_DIR PARENT_PATH MODULE_PARENT_DIR)
			# only a module folder directly in the QML folder, never the QML folder itself or anything outside it
			if (MODULE_PARENT_DIR STREQUAL NORMAL_QML_DIR)
				list(APPEND REMOVED_MODULE_DIRS "${MODULE_DIR}")
			endif()
		endif()
		list(APPEND REMOVED_DEP_FILES "${DEP_FILE}")
	endforeach()

	if (NOT REMOVED_DEP_FILES)
		return()
	endif()

	# the manifest is validated before anything is deleted: the depfiles are kept until it can be updated, so the cleanup is retried
	set(GENERATION_INFO_PATH "${QML_DIR}/generation_info.json")
	set(UPDATE_GENERATION_INFO FALSE)
	# 'if (EXISTS)' reports an unreadable file as missing, the glob does not
	file(GLOB GENERATION_INFO_FOUND LIST_DIRECTORIES true "${GENERATION_INFO_PATH}")
	if (REMOVED_MODULE_DIRS AND GENERATION_INFO_FOUND)
		execute_process(
			COMMAND "${CMAKE_COMMAND}" -E cat "${GENERATION_INFO_PATH}"
			OUTPUT_VARIABLE GENERATION_INFO
			ERROR_VARIABLE READ_ERROR
			RESULT_VARIABLE READ_RESULT)
		if (NOT READ_RESULT EQUAL 0)
			message(WARNING "SDL QML: unable to read '${GENERATION_INFO_PATH}', the output of deleted schemas is kept: ${READ_ERROR}")
			return()
		endif()

		string(JSON DIRS_COUNT ERROR_VARIABLE JSON_ERROR LENGTH "${GENERATION_INFO}" "dirs")
		if (JSON_ERROR)
			message(WARNING "SDL QML: unable to parse '${GENERATION_INFO_PATH}', the output of deleted schemas is kept: ${JSON_ERROR}")
			return()
		endif()

		math(EXPR DIR_INDEX "${DIRS_COUNT} - 1")
		while (DIR_INDEX GREATER_EQUAL 0)
			string(JSON LISTED_DIR GET "${GENERATION_INFO}" "dirs" ${DIR_INDEX})
			cmake_path(NORMAL_PATH LISTED_DIR)
			string(REGEX REPLACE "/$" "" LISTED_DIR "${LISTED_DIR}")
			if (LISTED_DIR IN_LIST REMOVED_MODULE_DIRS)
				string(JSON GENERATION_INFO REMOVE "${GENERATION_INFO}" "dirs" ${DIR_INDEX})
				set(UPDATE_GENERATION_INFO TRUE)
			endif()
			math(EXPR DIR_INDEX "${DIR_INDEX} - 1")
		endwhile()
	endif()

	foreach (MODULE_DIR ${REMOVED_MODULE_DIRS})
		file(REMOVE_RECURSE "${MODULE_DIR}")
	endforeach()

	if (UPDATE_GENERATION_INFO)
		file(WRITE "${GENERATION_INFO_PATH}" "${GENERATION_INFO}")
	endif()

	foreach (DEP_FILE ${REMOVED_DEP_FILES})
		file(REMOVE "${DEP_FILE}")
		get_filename_component(DEP_SCHEMA_NAME "${DEP_FILE}" NAME_WE)
		message(STATUS "SDL QML: removed the output of the deleted schema '${DEP_SCHEMA_NAME}' in '${QML_DIR}'")
	endforeach()
endfunction()


#! CPP+QML+GQL \NOTE this function enables ALL modificators
#! \param SCHEMA_PATH		- The absolute path to the schema file to be compiled.
#! \TODO think about \param SCHEMA_PATH as multi value
macro (ImtCoreCustomConfigureSdlCppQml)
	set(oneValueArgs
		SCHEMA_PATH
		VERSION
		CUSTOM_OUTPUT_ROOT_DIR_PATH)

	set(booleanArgs
		CXX
		QML
		NO_OBJECTS)
	cmake_parse_arguments(ARG "${booleanArgs}" "${oneValueArgs}" "" ${ARGN})

	# NOTE the QML part is generated independently of the C++ one: it contains its own QML types (the '.qml' files),
	# so NO_OBJECTS (the C++ QObject classes, that are only needed to use the SDL types through the C++ models) is acceptable with QML

	if (ARG_CXX)
		set(SDL_CXX_EXTRA_ARGS)
		if (ARG_NO_OBJECTS)
			list(APPEND SDL_CXX_EXTRA_ARGS NO_OBJECTS)
		endif()

		ImtCoreCustomConfigureSdlCpp(
			SCHEMA_PATH "${ARG_SCHEMA_PATH}"
			VERSION "${ARG_VERSION}"
			CUSTOM_OUTPUT_ROOT_DIR_PATH "${ARG_CUSTOM_OUTPUT_ROOT_DIR_PATH}"
			${SDL_CXX_EXTRA_ARGS})
	endif()

	if (ARG_QML)
		message(VERBOSE "Additing SDL for QML compile source '${ARG_SCHEMA_PATH}' for ${PROJECT_NAME}")
		ImtCoreCustomConfigureSdlQml(
			SCHEMA_PATH "${ARG_SCHEMA_PATH}"
			VERSION "${ARG_VERSION}"
			CUSTOM_OUTPUT_ROOT_DIR_PATH "${ARG_CUSTOM_OUTPUT_ROOT_DIR_PATH}")
	endif()

endmacro()
