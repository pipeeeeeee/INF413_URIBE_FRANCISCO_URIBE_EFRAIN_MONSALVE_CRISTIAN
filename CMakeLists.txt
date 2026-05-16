cmake_minimum_required(VERSION 3.12)
project(llama-embeddings)

include(FetchContent)

set(GGML_METAL ON CACHE INTERNAL "Enable Metal for Apple Silicon")
set(GGML_CUDA OFF CACHE INTERNAL "Disable CUDA if not needed")
set(LLAMA_BUILD_EXAMPLES OFF CACHE INTERNAL "Don't build llama.cpp example binaries")
set(LLAMA_BUILD_SERVER OFF CACHE INTERNAL "Don't build the server binary")
set(LLAMA_BUILD_COMMON ON CACHE INTERNAL "Build common utilities library")

FetchContent_Declare(
  llama
  GIT_REPOSITORY https://github.com/ggerganov/llama.cpp
  GIT_TAG        master
  SOURCE_DIR     "/Users/pipe/llama.cpp" #se debe cambiar esta ruta por la ruta local donde se haya clonado el repositorio de llama.cpp
)

set(LLAMA_INCLUDE_DIR "/Users/pipe/llama.cpp") #se debe cambiar esta ruta por la ruta local donde se haya clonado el repositorio de llama.cpp
set(LLAMA_COMMON_DIR "/Users/pipe/llama.cpp/common") #se debe cambiar esta ruta por la ruta local donde se haya clonado el repositorio de llama.cpp

FetchContent_MakeAvailable(llama)
llama_add_compile_flags()

find_package(Threads REQUIRED)
find_package(Eigen3 REQUIRED)
find_package(PkgConfig REQUIRED)
include(FindPkgConfig)

pkg_check_modules(JSONCPP jsoncpp)
if(NOT JSONCPP_FOUND)
    message(FATAL_ERROR "jsoncpp not found.")
endif()


add_executable(json_embeddings json_embeddings.cpp)

target_include_directories(json_embeddings PRIVATE
    ${LLAMA_INCLUDE_DIR}
    ${LLAMA_COMMON_DIR}
    ${JSONCPP_INCLUDE_DIRS}
)

target_link_directories(json_embeddings PRIVATE ${JSONCPP_LIBRARY_DIRS})

target_link_libraries(json_embeddings PRIVATE
    llama
    llama-common
    Threads::Threads
    ${JSONCPP_LIBRARIES}
    Eigen3::Eigen
)

target_compile_features(json_embeddings PRIVATE cxx_std_17)

# Print build information
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "jsoncpp include: ${JSONCPP_INCLUDE_DIRS}")
message(STATUS "jsoncpp libraries: ${JSONCPP_LIBRARIES}")