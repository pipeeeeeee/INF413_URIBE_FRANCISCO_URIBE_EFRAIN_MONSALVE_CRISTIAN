# Distributed under the OSI-approved BSD 3-Clause License.  See accompanying
# file LICENSE.rst or https://cmake.org/licensing for details.

cmake_minimum_required(VERSION ${CMAKE_VERSION}) # this file comes with cmake

# If CMAKE_DISABLE_SOURCE_CHANGES is set to true and the source directory is an
# existing directory in our source tree, calling file(MAKE_DIRECTORY) on it
# would cause a fatal error, even though it would be a no-op.
if(NOT EXISTS "/Users/pipe/llama.cpp")
  file(MAKE_DIRECTORY "/Users/pipe/llama.cpp")
endif()
file(MAKE_DIRECTORY
  "/Users/pipe/Desktop/Escritorio - MacBook Air de Cristian/DISEÑO Y ANALISIS DE ALGORITMOS/trabajo_U2/llama-embeddings/build/_deps/llama-build"
  "/Users/pipe/Desktop/Escritorio - MacBook Air de Cristian/DISEÑO Y ANALISIS DE ALGORITMOS/trabajo_U2/llama-embeddings/build/_deps/llama-subbuild/llama-populate-prefix"
  "/Users/pipe/Desktop/Escritorio - MacBook Air de Cristian/DISEÑO Y ANALISIS DE ALGORITMOS/trabajo_U2/llama-embeddings/build/_deps/llama-subbuild/llama-populate-prefix/tmp"
  "/Users/pipe/Desktop/Escritorio - MacBook Air de Cristian/DISEÑO Y ANALISIS DE ALGORITMOS/trabajo_U2/llama-embeddings/build/_deps/llama-subbuild/llama-populate-prefix/src/llama-populate-stamp"
  "/Users/pipe/Desktop/Escritorio - MacBook Air de Cristian/DISEÑO Y ANALISIS DE ALGORITMOS/trabajo_U2/llama-embeddings/build/_deps/llama-subbuild/llama-populate-prefix/src"
  "/Users/pipe/Desktop/Escritorio - MacBook Air de Cristian/DISEÑO Y ANALISIS DE ALGORITMOS/trabajo_U2/llama-embeddings/build/_deps/llama-subbuild/llama-populate-prefix/src/llama-populate-stamp"
)

set(configSubDirs )
foreach(subDir IN LISTS configSubDirs)
    file(MAKE_DIRECTORY "/Users/pipe/Desktop/Escritorio - MacBook Air de Cristian/DISEÑO Y ANALISIS DE ALGORITMOS/trabajo_U2/llama-embeddings/build/_deps/llama-subbuild/llama-populate-prefix/src/llama-populate-stamp/${subDir}")
endforeach()
if(cfgdir)
  file(MAKE_DIRECTORY "/Users/pipe/Desktop/Escritorio - MacBook Air de Cristian/DISEÑO Y ANALISIS DE ALGORITMOS/trabajo_U2/llama-embeddings/build/_deps/llama-subbuild/llama-populate-prefix/src/llama-populate-stamp${cfgdir}") # cfgdir has leading slash
endif()
