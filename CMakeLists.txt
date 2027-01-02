cmake_minimum_required(VERSION 3.24)
project(CabalEp42Emulator C)

# Backend de banco: PostgreSQL (atual). O backend MySQL legado nao e suportado por este build.
set(CABAL_DATABASE "PostgreSQL" CACHE STRING "Backend de banco de dados")
set_property(CACHE CABAL_DATABASE PROPERTY STRINGS PostgreSQL)
option(CABAL_BUILD_TESTS "Compila os testes de tests/CMakeLists.txt" OFF)

if(NOT CABAL_DATABASE STREQUAL "PostgreSQL")
    message(FATAL_ERROR "Somente CABAL_DATABASE=PostgreSQL e suportado por este build.")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON)

find_package(PostgreSQL REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(ZLIB REQUIRED)

add_compile_definitions(CABAL_DATABASE_POSTGRESQL)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    # -fcommon: o codigo foi escrito para compiladores antigos que aceitavam definicoes
    # provisorias repetidas em headers.
    add_compile_options(-fcommon -Wno-unused-parameter)
endif()

# Includes no estilo <CoreLib/...>, "WorldSvr/..." e <IPCProtocol.h>
include_directories(${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/Shared)

# ---------------------------------------------------------------- bibliotecas
file(GLOB CORELIB_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/CoreLib/*.c)
add_library(CoreLib STATIC ${CORELIB_SOURCES})
target_link_libraries(CoreLib PUBLIC PostgreSQL::PostgreSQL OpenSSL::SSL OpenSSL::Crypto ZLIB::ZLIB m)

file(GLOB NETLIB_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/NetLib/*.c)
add_library(NetLib STATIC ${NETLIB_SOURCES})
target_link_libraries(NetLib PUBLIC CoreLib)

file(GLOB RUNTIMEDATALIB_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/RuntimeDataLib/*.c)
add_library(RuntimeDataLib STATIC ${RUNTIMEDATALIB_SOURCES})
target_link_libraries(RuntimeDataLib PUBLIC CoreLib)

file(GLOB RUNTIMELIB_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/RuntimeLib/*.c)
add_library(RuntimeLib STATIC ${RUNTIMELIB_SOURCES})
target_link_libraries(RuntimeLib PUBLIC RuntimeDataLib CoreLib)

# ---------------------------------------------------------------- servidores
# cabal_add_server(<nome> [fontes extras...])
function(cabal_add_server NAME)
    file(GLOB SERVER_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/${NAME}/*.c)
    add_executable(${NAME} ${SERVER_SOURCES} ${ARGN})
    target_include_directories(${NAME} PRIVATE ${CMAKE_SOURCE_DIR}/${NAME})
    # As bibliotecas estaticas se referenciam entre si: o grupo resolve a ordem.
    target_link_libraries(${NAME} PRIVATE
        "$<LINK_GROUP:RESCAN,RuntimeLib,RuntimeDataLib,NetLib,CoreLib>")
    install(TARGETS ${NAME} RUNTIME DESTINATION bin)
endfunction()

cabal_add_server(MasterSvr ${CMAKE_SOURCE_DIR}/Shared/PartyService.c)
cabal_add_server(AuthSvr)
cabal_add_server(ChatSvr)
cabal_add_server(AuctionSvr)
cabal_add_server(WorldSvr)
# Uma conexao com o banco por canal, dividida por todos os sistemas (Shared/DatabaseConnection.h)
target_compile_definitions(WorldSvr PRIVATE CABAL_SHARED_DATABASE)

# ---------------------------------------------------------------- testes
if(CABAL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
