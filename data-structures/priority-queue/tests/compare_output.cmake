# Run PROG and compare its stdout with EXPECTED byte for byte. Carriage returns
# are removed first: on Windows, text-mode output writes \r\n line endings.
# ENCODING UTF-8 decodes the child's output as UTF-8 on Windows, where CMake
# before policy CMP0176 would otherwise use the console code page.
execute_process(COMMAND ${PROG} OUTPUT_VARIABLE out RESULT_VARIABLE rc
                ENCODING UTF-8)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "${PROG} exited with ${rc}")
endif()
file(READ ${EXPECTED} want)
string(REPLACE "\r" "" out "${out}")
string(REPLACE "\r" "" want "${want}")
if(NOT out STREQUAL want)
  message(FATAL_ERROR "output of ${PROG} differs from ${EXPECTED}:\n${out}")
endif()
