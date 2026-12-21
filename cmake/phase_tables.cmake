# Capture stdout directly, including on Windows without a POSIX shell.
execute_process(COMMAND "${TOOL}" OUTPUT_FILE "${OUTPUT}" COMMAND_ERROR_IS_FATAL ANY)
