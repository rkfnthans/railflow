cmake_minimum_required(VERSION 3.20)
# Apply the documented MinGW fixes without requiring git/patch on Windows.
function(replace_once path before after)
    file(READ "${path}" text)
    string(FIND "${text}" "${after}" already)
    if(NOT already EQUAL -1)
        return()
    endif()
    string(FIND "${text}" "${before}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Unexpected OpenCV source while applying MinGW compatibility fix: ${path}")
    endif()
    string(REPLACE "${before}" "${after}" text "${text}")
    file(WRITE "${path}" "${text}")
endfunction()
set(source "${OPENCV_SOURCE_DIR}/modules/videoio/src/cap_msmf.cpp")
replace_once("${source}" "#include <comdef.h>"
    "#include <comdef.h>\n#ifdef __MINGW32__\nEXTERN_C HRESULT WINAPI MFCreateMFByteStreamOnStream(IStream*, IMFByteStream**);\n#endif")
replace_once("${source}" "    _COM_SMARTPTR_TYPEDEF(T, __uuidof(T));"
    "#ifdef __MINGW32__\n    static\n#endif\n    _COM_SMARTPTR_TYPEDEF(T, __uuidof(T));")
replace_once("${source}" "            QITABENT(SourceReaderCB, IMFSourceReaderCallback),"
    "            { &__uuidof(IMFSourceReaderCallback),\n              static_cast<int>(OFFSETOFCLASS(IMFSourceReaderCallback, SourceReaderCB)) },")
replace_once("${OPENCV_SOURCE_DIR}/modules/videoio/cmake/detect_msmf.cmake"
    "  ocv_add_external_target(msmf \"\" \"\" \"\${defs}\")"
    "  set(msmf_libraries \"\")\n  if(MINGW)\n    set(msmf_libraries mfplat mf mfuuid strmiids mfreadwrite shlwapi ole32 oleaut32)\n  endif()\n  ocv_add_external_target(msmf \"\" \"\${msmf_libraries}\" \"\${defs}\")")
