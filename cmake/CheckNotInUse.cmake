# Run just before a program is linked on Windows, where a running program cannot be replaced: says in plain words why the link is about to fail, and by
# whom. ld's own message is one "Permission denied" line among the build's output, and the old program stays in place.
#     cmake -DEXE=<the program> -P cmake/CheckNotInUse.cmake
if(NOT EXISTS "${EXE}")
  return()
endif()
cmake_path(GET EXE FILENAME name)
# Opening for append and writing nothing changes nothing, and fails while the program runs.
file(WRITE "${EXE}.inuse.cmake" "file(APPEND \"${EXE}\" \"\")\n")
execute_process(COMMAND "${CMAKE_COMMAND}" -P "${EXE}.inuse.cmake" RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
file(REMOVE "${EXE}.inuse.cmake")
if(rc EQUAL 0)
  return()
endif()
execute_process(COMMAND powershell -NoProfile -NonInteractive -Command
  "Get-CimInstance Win32_Process -Filter \"Name='${name}'\" | ForEach-Object { \"  pid $($_.ProcessId): $($_.CommandLine)\" }"
  OUTPUT_VARIABLE holders ERROR_QUIET)
if(NOT holders)
  set(holders "  (none found by name: another program may hold the file)")
endif()
message(FATAL_ERROR
  "\n"
  "################################################################################\n"
  "#  LINK WILL FAIL: ${name} is in use. The OLD program stays in place.\n"
  "################################################################################\n"
  "Running now:\n${holders}\n"
  "Stop your own run first (sub0squad down, then end any `project wait` or job it left), and build again. Do not stop a process that is not yours.\n")
