cmake_minimum_required(VERSION 3.29)
project(pocketjs_net LANGUAGES C ASM)

set(CMAKE_C_FLAGS_RELEASE "")
set(CMAKE_ASM_FLAGS_RELEASE "")
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE NEVER)
set(STRICT_WARNINGS -Wall -Wextra -Wconversion -Wsign-conversion -Wshadow -Wstrict-prototypes -Werror)

option(LINT "Run clang-tidy on every compiled file" OFF)
if(LINT)
  find_program(CLANG_TIDY clang-tidy REQUIRED)
  set(CMAKE_C_CLANG_TIDY ${CLANG_TIDY} --quiet)
  if(PSP)
    execute_process(COMMAND ${CMAKE_C_COMPILER} -print-file-name=include
      OUTPUT_VARIABLE GCC_INCLUDE OUTPUT_STRIP_TRAILING_WHITESPACE)
    list(APPEND CMAKE_C_CLANG_TIDY
      --extra-arg-before=--target=mipsel-unknown-elf --extra-arg=-nostdinc
      --extra-arg=-DCURL_DISABLE_TYPECHECK
      --extra-arg=-isystem${PSPDEV}/psp/include --extra-arg=-isystem${PSPDEV}/psp/sdk/include
      --extra-arg=-isystem${GCC_INCLUDE})
  endif()
endif()

find_package(cJSON REQUIRED)
find_package(unity REQUIRED)
find_package(WebP REQUIRED)
find_package(PNG REQUIRED)
find_package(libjpeg-turbo REQUIRED)
find_package(GIF REQUIRED)
find_package(ZLIB REQUIRED)
set(IMAGE_LIBRARIES WebP::webpdemux PNG::PNG libjpeg-turbo::jpeg-static GIF::GIF ZLIB::ZLIB)

if(PSP)
  option(ANALYZE "Run the GCC static analyzer" OFF)
  set(LOADER_PSAR "" CACHE FILEPATH "Runtime PRX packed into the loader's DATA.PSAR")

  find_package(libcurl REQUIRED)
  find_package(ca-certificates REQUIRED)

  add_compile_options(
    "$<$<COMPILE_LANGUAGE:C>:-O2;-G0;${STRICT_WARNINGS};$<$<BOOL:${ANALYZE}>:-fanalyzer>>")

  add_library(network OBJECT
    core/device.c core/device_info.c core/https.c core/hardware_random.c core/log.c
    core/psptime.c core/image.c core/wifi.c core/root_certificates.S)
  target_include_directories(network PUBLIC core core/config)
  set_source_files_properties(core/root_certificates.S PROPERTIES COMPILE_DEFINITIONS
    "ROOT_CERTIFICATES_FILE=\"${ca-certificates_RES_DIRS_RELEASE}/cacert.pem\"")
  target_link_libraries(network PUBLIC
    libcurl::libcurl cjson WebP::webpdecoder ${IMAGE_LIBRARIES}
    pspkubridge pspsystemctrl_user pspwlan
    pspdebug pspdisplay pspge pspctrl pspnet pspnet_apctl)

  add_executable(pocketloader loader/main.c loader/mailbox.c core/request.c)
  target_include_directories(pocketloader PRIVATE loader)
  target_link_libraries(pocketloader PRIVATE network)
  if(LOADER_PSAR)
    set(LOADER_PSAR_ARGUMENT PSAR_PATH ${LOADER_PSAR})
  endif()
  create_pbp_file(TARGET pocketloader TITLE pocketloader BUILD_PRX
    OUTPUT_DIR ${CMAKE_BINARY_DIR}/loader ${LOADER_PSAR_ARGUMENT})

  add_executable(consoletests tests/console/main.c)
  target_link_libraries(consoletests PRIVATE network unity::unity)
  create_pbp_file(TARGET consoletests TITLE "pocketjs-net tests" BUILD_PRX
    OUTPUT_DIR ${CMAKE_BINARY_DIR}/console-tests)
else()
  enable_testing()
  set(STUB_DIRECTORY ${CMAKE_BINARY_DIR}/stubs)
  file(MAKE_DIRECTORY ${STUB_DIRECTORY})
  foreach(header pspkernel psputility pspnet pspnet_inet pspnet_apctl pspnet_resolver pspwlan)
    file(TOUCH ${STUB_DIRECTORY}/${header}.h)
  endforeach()

  add_compile_options(-std=gnu2x ${STRICT_WARNINGS} -fsanitize=address,undefined)
  add_link_options(-fsanitize=address,undefined)
  include_directories(core loader ${STUB_DIRECTORY})
  add_compile_definitions(TEST_DIRECTORY="${CMAKE_BINARY_DIR}")

  function(add_unit_test name)
    add_executable(test_${name} tests/unit/test_${name}.c ${ARGN})
    target_link_libraries(test_${name} PRIVATE unity::unity cjson ${IMAGE_LIBRARIES})
    add_test(NAME ${name} COMMAND test_${name})
  endfunction()

  add_unit_test(request core/request.c)
  add_unit_test(device core/device_info.c)
  add_unit_test(wifi)
  add_unit_test(mailbox core/request.c)
  add_unit_test(image core/image.c)
endif()
