foreach(dll IN LISTS RAILFLOW_RUNTIME_DLLS)
    file(COPY "${dll}" DESTINATION "${RAILFLOW_RUNTIME_DIR}")
endforeach()
