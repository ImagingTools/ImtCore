# Tests of ImtCore, included by Build/CMake/CMakeLists.txt when BUILD_TESTING is ON.


enable_testing()

find_package("Qt${QT_VERSION_MAJOR}" COMPONENTS Test REQUIRED)

# CTest registration of the tests: add_tests, set_tests_environment
include("${IMTCOREDIR}/Config/CMake/ImtCoreTestRegistration.cmake")

# SDL generators, also part of a build of the tools only
add_subdirectory("${INCLUDE_DIR}/imtsdlgencpp/Test/CMake" "${AUX_INCLUDE_DIR}/ImtSdlGenCppTest")
imt_chain_windeploy_target(ImtSdlGenTest)
add_tests(LABEL unit TARGETS ImtSdlGenTest)

add_subdirectory("${INCLUDE_DIR}/imtsdlgenqml/Test/CMake" "${AUX_INCLUDE_DIR}/ImtSdlGenQmlTest")
imt_chain_windeploy_target(ImtSdlGenQmlTest)
add_tests(LABEL unit TARGETS ImtSdlGenQmlTest)

if(NOT IMT_BUILD_TOOLS_ONLY)
	add_subdirectory("${INCLUDE_DIR}/imtbase/Test/CMake" "${AUX_INCLUDE_DIR}/imtbase/Test")
	add_dependencies(imtbaseTest imtbase imtcol)
	imt_chain_windeploy_target(imtbaseTest)
	add_tests(LABEL unit TARGETS imtbaseTest)

	add_subdirectory("${INCLUDE_DIR}/imtfile/Test/CMake" "${AUX_INCLUDE_DIR}/imtfile/Test")
	imt_chain_windeploy_target(imtfileTest)
	add_tests(LABEL unit TARGETS imtfileTest)

	add_subdirectory("${INCLUDE_DIR}/imtservergql/Test/CMake" "${AUX_INCLUDE_DIR}/imtservergql/Test")
	add_dependencies(imtservergqlTest imtservergql imtfile imtdoc imtrest imtbase imtbasesdl imtcol)
	imt_chain_windeploy_target(imtservergqlTest)
	add_tests(LABEL unit TARGETS imtservergqlTest)

	add_subdirectory("${INCLUDE_DIR}/imttest/CMake" "${AUX_INCLUDE_DIR}/imttest")

	add_subdirectory("${INCLUDE_DIR}/imt2d/Test/CMake" "${AUX_INCLUDE_DIR}/imt2d/Test")
	add_tests(LABEL unit TARGETS imt2dTest)

	if(USE_QT3D)
		add_subdirectory("${INCLUDE_DIR}/imt3d/Test/CMake" "${AUX_INCLUDE_DIR}/imt3d/Test")
		add_tests(LABEL unit TARGETS imt3dTest)
	endif()

	if(USE_QTDB)
		add_subdirectory("${IMPL_DIR}/ImtTestPck/CMake" "${AUX_INCLUDE_DIR}/ImtTestPck")
		add_dependencies(ImtTestPck imtbase imtdb imttest)

		add_subdirectory("${TESTS_DIR}/ObjectCollectionTest/CMake" "${AUX_INCLUDE_DIR}/ObjectCollectionTest")
		# The packages its registries load at run time are built with it
		add_dependencies(ImtCoreObjectCollectionTest imtbase imtaccount imtauth imtdb imttest ImtCorePck ImtAccountPck ImtDatabasePck ImtRepoPck ImtTestPck ImtZipPck)
		add_tests(LABEL unit TARGETS ImtCoreObjectCollectionTest)

		add_subdirectory("${INCLUDE_DIR}/imtlog/Test/CMake" "${AUX_INCLUDE_DIR}/imtlog/Test")
		add_dependencies(imtlogTest imtlog imtbase)
		imt_chain_windeploy_target(imtlogTest)
		add_tests(LABEL unit TARGETS imtlogTest)

		add_subdirectory("${INCLUDE_DIR}/imthttp/Test/CMake" "${AUX_INCLUDE_DIR}/imthttp/Test")
		add_dependencies(imthttpTest imthttp)
		imt_chain_windeploy_target(imthttpTest)
		add_tests(LABEL unit TARGETS imthttpTest)

		if(USE_BEAST AND NOT ANDROID)
			add_subdirectory("${INCLUDE_DIR}/imtbeast/Test/CMake" "${AUX_INCLUDE_DIR}/imtbeast/Test")
			add_dependencies(imtbeastTest imtbeast ImtBeastPck ImtComPck ImtHttpPck ImtRestPck ImtServerGqlPck)
			imt_chain_windeploy_target(imtbeastTest)
			add_tests(LABEL unit TARGETS imtbeastTest)
		endif()

		add_subdirectory("${INCLUDE_DIR}/imtrest/Test/CMake" "${AUX_INCLUDE_DIR}/imtrest/Test")
		add_dependencies(imtrestTest imtrest)
		imt_chain_windeploy_target(imtrestTest)
		add_tests(LABEL unit TARGETS imtrestTest)

		add_subdirectory("${INCLUDE_DIR}/imtmqtt/Test/CMake" "${AUX_INCLUDE_DIR}/imtmqtt/Test")
		add_dependencies(imtmqttTest imtmqtt)
		imt_chain_windeploy_target(imtmqttTest)
		add_tests(LABEL unit TARGETS imtmqttTest)

		add_subdirectory("${INCLUDE_DIR}/imtauthdb/Test/CMake" "${AUX_INCLUDE_DIR}/imtauthdb/Test")
		add_dependencies(imtauthdbTest imtbase imtcol imtauth imtlic imtaccount imtdb imtauthdb)
		imt_chain_windeploy_target(imtauthdbTest)
		add_tests(LABEL unit TARGETS imtauthdbTest)

		if(IMT_BUILD_SDL_INTEGRATION_TESTS)
			add_subdirectory("${INCLUDE_DIR}/imtsdlgencpp/Test/Integration/CMake" "${AUX_INCLUDE_DIR}/ImtSdlGenIntegrationTest")
			imt_chain_windeploy_target(ImtSdlGenIntegrationTest)
			add_tests(LABEL unit TARGETS ImtSdlGenIntegrationTest)
		endif()

		if(USE_DUCK_DB)
			add_subdirectory("${INCLUDE_DIR}/imtduckdb/Test/CMake" "${AUX_INCLUDE_DIR}/imtduckdb/Test")
			imt_chain_windeploy_target(imtduckdbTest)
			add_tests(LABEL unit TARGETS imtduckdbTest)

			add_subdirectory("${INCLUDE_DIR}/imtcache/Test/CMake" "${AUX_INCLUDE_DIR}/imtcache/Test")
			add_dependencies(imtcacheTest imtcache imtduckdb imtdb imtcol imtbase)
			imt_chain_windeploy_target(imtcacheTest)
			add_tests(LABEL unit TARGETS imtcacheTest)
		endif()

		# The composition of the test is compiled by ARXC from Include/imtdb/Test/Partitura/DatabaseEnginesTest.acc,
		# so the packages of the composition must be built before. ImtDatabasePck is not created on Android.
		if(NOT ANDROID)
			add_subdirectory("${INCLUDE_DIR}/imtdb/Test/CMake" "${AUX_INCLUDE_DIR}/imtdb/Test")
			add_dependencies(imtdbTest imtdb imttagdb imtcol ImtDatabasePck)
			imt_chain_windeploy_target(imtdbTest)
			add_tests(LABEL unit TARGETS imtdbTest)

			# The composition of the test (Include/imtdeskdb/Test/Partitura/TaskRepositoryTest.acc) uses the task repository of ImtDeskVoce
			add_subdirectory("${INCLUDE_DIR}/imtdeskdb/Test/CMake" "${AUX_INCLUDE_DIR}/imtdeskdb/Test")
			add_dependencies(imtdeskdbTest imtdb imtdesk imtdeskdb ImtDatabasePck ImtDeskPck ImtDeskDbPck)
			imt_chain_windeploy_target(imtdeskdbTest)
			add_tests(LABEL unit TARGETS imtdeskdbTest)

			# The rules between tickets and tasks on the same task repository
			add_subdirectory("${INCLUDE_DIR}/imtdeskgql/Test/CMake" "${AUX_INCLUDE_DIR}/imtdeskgql/Test")
			add_dependencies(imtdeskgqlTest imtdb imtdesk imtdeskdb imtdeskgql imtdesksdl ImtDatabasePck ImtDeskPck ImtDeskDbPck)
			imt_chain_windeploy_target(imtdeskgqlTest)
			add_tests(LABEL unit TARGETS imtdeskgqlTest)
		endif()
	endif()

	if(USE_MDBX)
		add_subdirectory("${INCLUDE_DIR}/imtmdbx/Test/CMake" "${AUX_INCLUDE_DIR}/imtmdbx/Test")
		imt_chain_windeploy_target(imtmdbxTest)
		add_tests(LABEL unit TARGETS imtmdbxTest)
	endif()

	add_subdirectory("${INCLUDE_DIR}/imtgql/Test/CMake" "${AUX_INCLUDE_DIR}/imtgql/Test")
	add_dependencies(imtGqlTest imtbase imtgql imtbasesdl)
	imt_chain_windeploy_target(imtGqlTest)
	add_tests(LABEL unit TARGETS imtGqlTest)

	add_subdirectory("${INCLUDE_DIR}/imtgqltest/CMake" "${AUX_INCLUDE_DIR}/imtgqltest")
	add_dependencies(imtgqltest imtcom imtrest imtbase)

	add_subdirectory("${INCLUDE_DIR}/imtpermtest/CMake" "${AUX_INCLUDE_DIR}/imtpermtest")
	add_dependencies(imtpermtest imtlic)

	add_subdirectory("${TESTS_DIR}/FileCollectionTest/CMake" "${AUX_INCLUDE_DIR}/FileCollectionTest")
	add_dependencies(ImtCoreFileCollectionTest imtbase imtaccount imtauth imtrepo ImtCorePck ImtAccountPck ImtRepoPck ImtZipPck)
	add_tests(LABEL unit TARGETS ImtCoreFileCollectionTest)

	add_subdirectory("${TESTS_DIR}/RevisionControllerTest/CMake" "${AUX_INCLUDE_DIR}/RevisionControllerTest")
	add_dependencies(ImtCoreRevisionControllerTest imtaccount imtauth imtbase ImtCorePck ImtAccountPck ImtRepoPck ImtZipPck)
	add_tests(LABEL unit TARGETS ImtCoreRevisionControllerTest)

	add_subdirectory("${TESTS_DIR}/PersonalAccessTokenTest/CMake" "${AUX_INCLUDE_DIR}/PersonalAccessTokenTest")
	# A package left from an older build does not match the objects of the test (#1365)
	add_dependencies(PersonalAccessTokenTest imtbase imtauth imtaccount ImtCorePck ImtAuthPck)
	add_tests(LABEL unit TARGETS PersonalAccessTokenTest)

	add_subdirectory("${TESTS_DIR}/OAuthTest/CMake" "${AUX_INCLUDE_DIR}/OAuthTest")
	add_dependencies(OAuthTest imtbase imtauth imtcrypt)
	add_tests(LABEL unit TARGETS OAuthTest)

	add_subdirectory("${TESTS_DIR}/AccountSignInTest/CMake" "${AUX_INCLUDE_DIR}/AccountSignInTest")
	add_dependencies(AccountSignInTest imtbase imtauth imtauthsdl imtauthgql imtgql imthttp imtrest imtcom)
	add_tests(LABEL unit TARGETS AccountSignInTest)

	add_subdirectory("${TESTS_DIR}/ExternalLoginTest/CMake" "${AUX_INCLUDE_DIR}/ExternalLoginTest")
	add_dependencies(ExternalLoginTest imtbase imtauth imtaccount imtcrypt ImtCorePck ImtAuthPck)
	add_tests(LABEL unit TARGETS ExternalLoginTest)

	add_subdirectory("${TESTS_DIR}/DocumentShareTest/CMake" "${AUX_INCLUDE_DIR}/DocumentShareTest")
	add_dependencies(DocumentShareTest imtbase imtauth imtaccount)
	add_tests(LABEL unit TARGETS DocumentShareTest)

	add_subdirectory("${TESTS_DIR}/OrganizationLookupTest/CMake" "${AUX_INCLUDE_DIR}/OrganizationLookupTest")
	add_dependencies(OrganizationLookupTest imtbase imtauth imtaccount)
	add_tests(LABEL unit TARGETS OrganizationLookupTest)

	add_subdirectory("${TESTS_DIR}/DocumentShareSqlTest/CMake" "${AUX_INCLUDE_DIR}/DocumentShareSqlTest")
	add_dependencies(DocumentShareSqlTest imtbase imtauth imtaccount imtcol imtdb imtauthdb)
	add_tests(LABEL unit TARGETS DocumentShareSqlTest)

	add_subdirectory("${TESTS_DIR}/ContractTest/CMake" "${AUX_INCLUDE_DIR}/ContractTest")
	add_dependencies(ContractTest imtbase imtauth)
	add_tests(LABEL unit TARGETS ContractTest)

	add_subdirectory("${TESTS_DIR}/ContractSqlTest/CMake" "${AUX_INCLUDE_DIR}/ContractSqlTest")
	add_dependencies(ContractSqlTest imtbase imtauth imtaccount imtcol imtdb imtauthdb imttag imttagdb)
	add_tests(LABEL unit TARGETS ContractSqlTest)

	add_subdirectory("${TESTS_DIR}/TenantManagerTest/CMake" "${AUX_INCLUDE_DIR}/TenantManagerTest")
	add_dependencies(TenantManagerTest imtbase imtauth imtaccount)
	add_tests(LABEL unit TARGETS TenantManagerTest)

	add_subdirectory("${TESTS_DIR}/ContractNotificationTest/CMake" "${AUX_INCLUDE_DIR}/ContractNotificationTest")
	add_dependencies(ContractNotificationTest imtbase imtauth imtauthgql)
	add_tests(LABEL unit TARGETS ContractNotificationTest)

	add_subdirectory("${TESTS_DIR}/UserControllerTest/CMake" "${AUX_INCLUDE_DIR}/UserControllerTest")
	add_dependencies(UserControllerTest imtbase imtauth imtaccount imtcrypt imtlic imtgql imtservergql imtauthsdl imtauthgql)
	add_tests(LABEL unit TARGETS UserControllerTest)

	add_subdirectory("${TESTS_DIR}/PasswordPolicyTest/CMake" "${AUX_INCLUDE_DIR}/PasswordPolicyTest")
	add_dependencies(PasswordPolicyTest imtbase imtauth imtcrypt ImtAuthPck ImtCryptPck)
	add_tests(LABEL unit TARGETS PasswordPolicyTest)

	add_subdirectory("${TESTS_DIR}/PasswordHasherTest/CMake" "${AUX_INCLUDE_DIR}/PasswordHasherTest")
	add_dependencies(PasswordHasherTest imtbase imtcrypt)
	add_tests(LABEL unit TARGETS PasswordHasherTest)

	add_subdirectory("${TESTS_DIR}/SqlLogRedactionTest/CMake" "${AUX_INCLUDE_DIR}/SqlLogRedactionTest")
	add_dependencies(SqlLogRedactionTest imtbase imtdb)
	add_tests(LABEL unit TARGETS SqlLogRedactionTest)

	add_subdirectory("${TESTS_DIR}/LogCleanupTest/CMake" "${AUX_INCLUDE_DIR}/LogCleanupTest")
	add_dependencies(LogCleanupTest imtbase imtdb)
	add_tests(LABEL unit TARGETS LogCleanupTest)

	if(USE_QTDB)
		add_subdirectory("${TESTS_DIR}/SqlTextPlaceholderTest/CMake" "${AUX_INCLUDE_DIR}/SqlTextPlaceholderTest")
		add_dependencies(SqlTextPlaceholderTest imtbase imtdb imtauth imtauthdb imtchat imtchatdb imtdesk imtdeskdb imthype imthypedb)
		add_tests(LABEL unit TARGETS SqlTextPlaceholderTest)
	endif()

	add_subdirectory("${TESTS_DIR}/MfaTest/CMake" "${AUX_INCLUDE_DIR}/MfaTest")
	add_dependencies(MfaTest imtbase imtauth imtcrypt)
	add_tests(LABEL unit TARGETS MfaTest)

	add_subdirectory("${TESTS_DIR}/JsonWebSignatureTest/CMake" "${AUX_INCLUDE_DIR}/JsonWebSignatureTest")
	add_dependencies(JsonWebSignatureTest imtbase imtcrypt)
	add_tests(LABEL unit TARGETS JsonWebSignatureTest)

	add_subdirectory("${TESTS_DIR}/RateLimitTest/CMake" "${AUX_INCLUDE_DIR}/RateLimitTest")
	add_dependencies(RateLimitTest imtbase imtrest)
	add_tests(LABEL unit TARGETS RateLimitTest)

	add_subdirectory("${TESTS_DIR}/SecurityAuditTest/CMake" "${AUX_INCLUDE_DIR}/SecurityAuditTest")
	add_dependencies(SecurityAuditTest imtbase imtauth)
	add_tests(LABEL unit TARGETS SecurityAuditTest)

	add_subdirectory("${TESTS_DIR}/ServerSettingsTest/CMake" "${AUX_INCLUDE_DIR}/ServerSettingsTest")
	add_dependencies(ServerSettingsTest imtbase imtauth imtcrypt imtserverapp imtservergql)
	add_tests(LABEL unit TARGETS ServerSettingsTest)

	add_subdirectory("${TESTS_DIR}/SmtpClientTest/CMake" "${AUX_INCLUDE_DIR}/SmtpClientTest")
	add_dependencies(SmtpClientTest imtbase imtmail)
	add_tests(LABEL unit TARGETS SmtpClientTest)

	add_subdirectory("${TESTS_DIR}/IdentifierManagementTest/CMake" "${AUX_INCLUDE_DIR}/IdentifierManagementTest")
	add_dependencies(IdentifierManagementTest imtbase imtauth)
	add_tests(LABEL unit TARGETS IdentifierManagementTest)

	if(USE_QTDB AND USE_QTQML)
		add_subdirectory("${TESTS_DIR}/AssistantTest/CMake" "${AUX_INCLUDE_DIR}/AssistantTest")
		add_dependencies(AssistantTest imtassist imtassistgql imtrest imtcrypt)
		add_tests(LABEL unit TARGETS AssistantTest)

		add_subdirectory("${TESTS_DIR}/ExternalServiceTest/CMake" "${AUX_INCLUDE_DIR}/ExternalServiceTest")
		add_dependencies(ExternalServiceTest imtintegration imtintegrationgql)
		add_tests(LABEL unit TARGETS ExternalServiceTest)
	endif()

	add_subdirectory("${TESTS_DIR}/UserAccountStateTest/CMake" "${AUX_INCLUDE_DIR}/UserAccountStateTest")
	add_dependencies(UserAccountStateTest imtbase imtauth)
	add_tests(LABEL unit TARGETS UserAccountStateTest)

	add_subdirectory("${TESTS_DIR}/PermissionRequirementsTest/CMake" "${AUX_INCLUDE_DIR}/PermissionRequirementsTest")
	add_dependencies(PermissionRequirementsTest imtbase imtauth imtgql imtlic imtservergql imtauthsdl imtauthgql)
	add_tests(LABEL unit TARGETS PermissionRequirementsTest)

	add_subdirectory("${TESTS_DIR}/PermissionCheckTest/CMake" "${AUX_INCLUDE_DIR}/PermissionCheckTest")
	add_dependencies(PermissionCheckTest imtbase imtauth imtgql imtlic)
	add_tests(LABEL unit TARGETS PermissionCheckTest)

	add_subdirectory("${TESTS_DIR}/ProductFeaturesFileTest/CMake" "${AUX_INCLUDE_DIR}/ProductFeaturesFileTest")
	add_dependencies(ProductFeaturesFileTest imtbase imtlic imtlicgql)
	add_tests(LABEL unit TARGETS ProductFeaturesFileTest)

	add_subdirectory("${TESTS_DIR}/SecretStoreTest/CMake" "${AUX_INCLUDE_DIR}/SecretStoreTest")
	add_dependencies(SecretStoreTest imtbase imtcrypt)
	add_tests(LABEL unit TARGETS SecretStoreTest)

	add_subdirectory("${TESTS_DIR}/CollectionDocumentServiceTest/CMake" "${AUX_INCLUDE_DIR}/CollectionDocumentServiceTest")
	add_dependencies(CollectionDocumentServiceTest imtbase imtdoc)
	add_tests(LABEL unit TARGETS CollectionDocumentServiceTest)

	add_subdirectory("${TESTS_DIR}/DocumentServiceIntegrationTest/DocumentServiceIntegrationTestPck/CMake" "${AUX_INCLUDE_DIR}/DocumentServiceIntegrationTestPck")
	add_dependencies(DocumentServiceIntegrationTestPck imtdoc)

	add_subdirectory("${TESTS_DIR}/DocumentServiceIntegrationTest/CMake" "${AUX_INCLUDE_DIR}/DocumentServiceIntegrationTest")
	add_dependencies(DocumentServiceIntegrationTest imtbase imtdoc ImtCorePck ImtDocPck DocumentServiceIntegrationTestPck)
	add_tests(LABEL unit TARGETS DocumentServiceIntegrationTest)

	add_subdirectory("${TESTS_DIR}/FileBasedUndoManagerTest/CMake" "${AUX_INCLUDE_DIR}/FileBasedUndoManagerTest")
	add_dependencies(FileBasedUndoManagerTest imtdoc ImtDocPck)
	add_tests(LABEL unit TARGETS FileBasedUndoManagerTest)

	if(USE_QTQML)
		add_subdirectory("${TESTS_DIR}/QmlTest/CMake" "${AUX_INCLUDE_DIR}/QmlTest")
		add_dependencies(ImtCoreQmlTest
			imtbasesdl imtappsdl imtauthsdl imtcolorsdl imt2dsdl imttagsdl imtnotifysdl imtintegrationsdl
			imtstylecontrolsqml imtcontrolsqml imtguiqml imtguigqlqml imtcolguiqml imtdocguiqml imtauthguiqml imtlicguiqml imtnotifyguiqml imtassistguiqml imtintegrationguiqml
			imtstyle imtqml imtgql
		)
		imt_chain_windeploy_target(ImtCoreQmlTest)
		add_tests(LABEL qml TARGETS ImtCoreQmlTest TIMEOUT 600)

		add_subdirectory("${TESTS_DIR}/ClientLanguageTest/CMake" "${AUX_INCLUDE_DIR}/ClientLanguageTest")
		add_dependencies(ClientLanguageTest imtqml imtgql imtbase)
		imt_chain_windeploy_target(ClientLanguageTest)
		add_tests(LABEL unit TARGETS ClientLanguageTest)
	endif()

	file(COPY ${TESTS_DIR}/Migrations DESTINATION ${TESTS_DIR}/../Bin/${CMAKE_BUILD_TYPE}_${TARGETNAME})
endif() # NOT IMT_BUILD_TOOLS_ONLY

# After the last test
set_tests_environment()
