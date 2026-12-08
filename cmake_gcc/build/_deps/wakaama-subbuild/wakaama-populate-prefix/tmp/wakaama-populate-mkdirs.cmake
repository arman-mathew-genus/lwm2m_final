# Distributed under the OSI-approved BSD 3-Clause License.  See accompanying
# file Copyright.txt or https://cmake.org/licensing for details.

cmake_minimum_required(VERSION 3.5)

# If CMAKE_DISABLE_SOURCE_CHANGES is set to true and the source directory is an
# existing directory in our source tree, calling file(MAKE_DIRECTORY) on it
# would cause a fatal error, even though it would be a no-op.
if(NOT EXISTS "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-src")
  file(MAKE_DIRECTORY "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-src")
endif()
file(MAKE_DIRECTORY
  "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-build"
  "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-subbuild/wakaama-populate-prefix"
  "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-subbuild/wakaama-populate-prefix/tmp"
  "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-subbuild/wakaama-populate-prefix/src/wakaama-populate-stamp"
  "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-subbuild/wakaama-populate-prefix/src"
  "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-subbuild/wakaama-populate-prefix/src/wakaama-populate-stamp"
)

set(configSubDirs Debug)
foreach(subDir IN LISTS configSubDirs)
    file(MAKE_DIRECTORY "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-subbuild/wakaama-populate-prefix/src/wakaama-populate-stamp/${subDir}")
endforeach()
if(cfgdir)
  file(MAKE_DIRECTORY "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-subbuild/wakaama-populate-prefix/src/wakaama-populate-stamp${cfgdir}") # cfgdir has leading slash
endif()
