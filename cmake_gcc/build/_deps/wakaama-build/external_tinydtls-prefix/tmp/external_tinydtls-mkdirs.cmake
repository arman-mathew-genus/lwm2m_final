# Distributed under the OSI-approved BSD 3-Clause License.  See accompanying
# file Copyright.txt or https://cmake.org/licensing for details.

cmake_minimum_required(VERSION 3.5)

# If CMAKE_DISABLE_SOURCE_CHANGES is set to true and the source directory is an
# existing directory in our source tree, calling file(MAKE_DIRECTORY) on it
# would cause a fatal error, even though it would be a no-op.
if(NOT EXISTS "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-src/transport/tinydtls/third_party/tinydtls")
  file(MAKE_DIRECTORY "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-src/transport/tinydtls/third_party/tinydtls")
endif()
file(MAKE_DIRECTORY
  "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-build/external_tinydtls-prefix/src/external_tinydtls-build"
  "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-build/external_tinydtls-prefix"
  "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-build/external_tinydtls-prefix/tmp"
  "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-build/external_tinydtls-prefix/src/external_tinydtls-stamp"
  "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-build/external_tinydtls-prefix/src"
  "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-build/external_tinydtls-prefix/src/external_tinydtls-stamp"
)

set(configSubDirs base)
foreach(subDir IN LISTS configSubDirs)
    file(MAKE_DIRECTORY "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-build/external_tinydtls-prefix/src/external_tinydtls-stamp/${subDir}")
endforeach()
if(cfgdir)
  file(MAKE_DIRECTORY "D:/wisun_lfn_2026/my_code_example/lwm2m_final/cmake_gcc/build/_deps/wakaama-build/external_tinydtls-prefix/src/external_tinydtls-stamp${cfgdir}") # cfgdir has leading slash
endif()
