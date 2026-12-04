project(prolifesdl LANGUAGES CXX)

include(${ACFDIR}/Config/CMake/StaticConfig.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCoreSdlCustomConfig.cmake)

add_custom_target(${PROJECT_NAME}-SDL-related-files SOURCES
			${CMAKE_CURRENT_LIST_DIR}/../1.0/Sensors.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/Licenses.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/Accounts.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/Orders.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/Workspace.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/DeviceCollectionDocumentService.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/HardwareComponents.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/HardwareConfigurations.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/HardwareComponentCollectionDocumentService.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/HardwareConfigurationCollectionDocumentService.sdl
			${CMAKE_CURRENT_LIST_DIR}/../1.0/CollectionExport.sdl
			)

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/Sensors.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/Licenses.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/Orders.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/Accounts.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/Workspace.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/DeviceCollectionDocumentService.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/HardwareComponents.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/HardwareConfigurations.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/HardwareComponentCollectionDocumentService.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/HardwareConfigurationCollectionDocumentService.sdl"
			VERSION		"1.0")

ImtCoreCustomConfigureSdlCppQml(CXX QML
			SCHEMA_PATH	"${CMAKE_CURRENT_LIST_DIR}/../1.0/CollectionExport.sdl"
			VERSION		"1.0")
