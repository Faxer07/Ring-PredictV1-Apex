# Puts beside the program what it needs to start from Explorer: the libraries it links to (OpenCV, Qt) and Qt's
# plugins. The Windows build runs this after linking, and `cmake --install` runs it again for the installed copy:
#
#   cmake -DRP_EXE=<Ring_PredictV2.exe> -DRP_DLL_LIST=<file with one .dll path a line> -DRP_WINDEPLOYQT=<windeployqt.exe>
#         [-DRP_HAS_RUNTIME=ON] -P cmake/DeployWindows.cmake
#
# With RP_HAS_RUNTIME the compiler's runtime libraries are there already or come by another way.
#
# Nothing in here stops a build. A step that cannot be done says so, and says what to do by hand instead.
if(NOT RP_EXE OR NOT EXISTS "${RP_EXE}")
  message(WARNING "Ring_PredictV2: the program was not found at \"${RP_EXE}\", so nothing was copied beside it.")
  return()
endif()
get_filename_component(rp_folder "${RP_EXE}" DIRECTORY)

# The libraries the program links to
set(rp_dlls "")
if(RP_DLL_LIST AND EXISTS "${RP_DLL_LIST}")
  file(STRINGS "${RP_DLL_LIST}" rp_dlls)
endif()
foreach(rp_dll IN LISTS rp_dlls)
  if(rp_dll AND EXISTS "${rp_dll}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${rp_dll}" "${rp_folder}" RESULT_VARIABLE rp_failed)
    if(rp_failed)
      message(WARNING "Ring_PredictV2: could not copy \"${rp_dll}\" to \"${rp_folder}\". Copy it there by hand.")
    endif()
  endif()
endforeach()

# Qt's libraries and plugins, without what this program has no use for: translations, and the large libraries for
# drawing with OpenGL and Direct3D. What can be left out differs from one Qt to the next, so its tool is asked.
if(RP_WINDEPLOYQT AND EXISTS "${RP_WINDEPLOYQT}")
  set(rp_leave_out --no-translations --no-opengl-sw --no-system-d3d-compiler --no-system-dxc-compiler)
  if(RP_HAS_RUNTIME)
    list(APPEND rp_leave_out --no-compiler-runtime)
  endif()
  execute_process(COMMAND "${RP_WINDEPLOYQT}" --help OUTPUT_VARIABLE rp_help ERROR_VARIABLE rp_help)
  set(rp_options "")
  foreach(rp_option IN LISTS rp_leave_out)
    if("${rp_help} " MATCHES "${rp_option}[^a-z0-9-]")
      list(APPEND rp_options "${rp_option}")
    endif()
  endforeach()
  execute_process(COMMAND "${RP_WINDEPLOYQT}" ${rp_options} "${RP_EXE}"
    RESULT_VARIABLE rp_failed OUTPUT_VARIABLE rp_said ERROR_VARIABLE rp_said)
  if(rp_failed)
    message(WARNING "Ring_PredictV2: windeployqt did not finish (${rp_failed}).\n${rp_said}\n"
      "Run it by hand from a Qt command prompt: windeployqt \"${RP_EXE}\"")
  endif()
else()
  message(WARNING "Ring_PredictV2: windeployqt was not found, so Qt's libraries were not copied beside the program.\n"
    "Run it by hand from a Qt command prompt: windeployqt \"${RP_EXE}\"")
endif()
