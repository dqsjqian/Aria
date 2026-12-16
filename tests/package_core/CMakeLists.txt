cmake_minimum_required(VERSION 3.20)
project(aria_core_package_consumer LANGUAGES CXX)

# Deliberately model an older parent application. Linking Aria must raise its
# language mode through the installed target, without a top-level Aria build.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Optional adapters in the SDK must not impose their dependencies on core.
set(CMAKE_DISABLE_FIND_PACKAGE_Qt6 TRUE)
set(CMAKE_DISABLE_FIND_PACKAGE_Mira TRUE)
set(CMAKE_DISABLE_FIND_PACKAGE_OpenSSL TRUE)
find_package(aria 3.0 CONFIG REQUIRED COMPONENTS core)
foreach(part core async runtime binding abi)
    if(NOT part IN_LIST aria_INSTALLED_COMPONENTS OR NOT TARGET aria::${part})
        message(FATAL_ERROR "Incomplete SDK inventory: ${part}")
    endif()
endforeach()
if((ARIA_BUILT_WITH_QT6 AND NOT "qt6" IN_LIST aria_INSTALLED_COMPONENTS) OR
   (NOT ARIA_BUILT_WITH_QT6 AND "qt6" IN_LIST aria_INSTALLED_COMPONENTS) OR
   (ARIA_BUILT_WITH_HTTP AND NOT "http" IN_LIST aria_INSTALLED_COMPONENTS) OR
   (NOT ARIA_BUILT_WITH_HTTP AND "http" IN_LIST aria_INSTALLED_COMPONENTS) OR
   TARGET aria::qt6 OR TARGET aria::http)
    message(FATAL_ERROR "Installed components must not import optional adapters")
endif()
set(first_inventory "${aria_INSTALLED_COMPONENTS}")
find_package(aria 3.0 CONFIG REQUIRED COMPONENTS core OPTIONAL_COMPONENTS qt6)
if(NOT first_inventory STREQUAL aria_INSTALLED_COMPONENTS)
    message(FATAL_ERROR "Optional component lookup changed the installed inventory")
endif()
if(aria_qt6_FOUND)
    message(FATAL_ERROR "An unavailable optional Qt dependency must leave only core usable")
endif()
# A shared HTTP build without TLS has no external runtime package dependency.
if(ARIA_HTTP_NEEDS_MIRA OR ARIA_HTTP_HAS_TLS)
    find_package(aria 3.0 CONFIG REQUIRED COMPONENTS core OPTIONAL_COMPONENTS http)
    if(aria_http_FOUND)
        message(FATAL_ERROR "An unavailable optional HTTP dependency must not be reported found")
    endif()
endif()
add_executable(aria_core_package_consumer main.cpp)
target_link_libraries(aria_core_package_consumer PRIVATE aria::core)
# Inspect the evaluated consumer usage requirements as well as running it:
# Darwin can load a sanitized dylib without exposing the missing executable
# runtime link that GCC's ELF loader rejects before main().
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/consumer-link-options-$<CONFIG>.txt"
    CONTENT "$<TARGET_PROPERTY:aria_core_package_consumer,LINK_OPTIONS>")
enable_testing()
add_test(NAME core_package_consumer COMMAND aria_core_package_consumer 25)
add_test(NAME core_cli_output COMMAND aria_core_package_consumer 25)
set_tests_properties(core_cli_output PROPERTIES PASS_REGULAR_EXPRESSION "^50[\r\n]")
add_test(NAME core_cli_invalid COMMAND aria_core_package_consumer 25x)
set_tests_properties(core_cli_invalid PROPERTIES WILL_FAIL TRUE)

# Application tests use this supported header without an Aria source checkout.
find_package(aria 3.0 CONFIG REQUIRED COMPONENTS binding)
add_executable(aria_testing_package_consumer testing.cpp)
target_link_libraries(aria_testing_package_consumer PRIVATE aria::binding)
add_test(NAME testing_package_consumer COMMAND aria_testing_package_consumer)
