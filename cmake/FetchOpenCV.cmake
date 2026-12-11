include(FetchContent)
# Keep core builds offline; only an explicitly requested full build fetches OpenCV.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(BUILD_LIST core,imgproc,imgcodecs,videoio,highgui CACHE STRING "" FORCE)
foreach(option BUILD_SHARED_LIBS BUILD_TESTS BUILD_PERF_TESTS BUILD_EXAMPLES BUILD_opencv_apps
        BUILD_JAVA BUILD_opencv_python2 BUILD_opencv_python3 ENABLE_PRECOMPILED_HEADERS
        WITH_ADE WITH_IPP WITH_ITT WITH_OPENCL WITH_FFMPEG WITH_GSTREAMER WITH_OBSENSOR
        WITH_TIFF WITH_WEBP WITH_OPENEXR WITH_OPENJPEG WITH_AVIF WITH_JASPER WITH_JPEGXL
        WITH_PROTOBUF WITH_EIGEN ENABLE_LIBJPEG_TURBO_SIMD)
    set(${option} OFF CACHE BOOL "" FORCE)
endforeach()
foreach(option WITH_JPEG BUILD_JPEG WITH_PNG BUILD_PNG BUILD_ZLIB)
    set(${option} ON CACHE BOOL "" FORCE)
endforeach()
set(CPU_DISPATCH "" CACHE STRING "" FORCE)
if(WIN32)
    foreach(option WITH_DSHOW WITH_MSMF WITH_WIN32UI)
        set(${option} ON CACHE BOOL "" FORCE)
    endforeach()
elseif(APPLE)
    set(WITH_AVFOUNDATION ON CACHE BOOL "" FORCE)
    set(WITH_COCOA ON CACHE BOOL "" FORCE)
endif()
if(MINGW)
    set(WITH_MSMF_DXVA OFF CACHE BOOL "" FORCE)
endif()
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
set(RAILFLOW_OPENCV_ARCHIVE "https://codeload.github.com/opencv/opencv/tar.gz/refs/tags/4.12.0"
    CACHE STRING "OpenCV archive URL or an offline archive with the same SHA256")
FetchContent_Declare(railflow_opencv
    URL "${RAILFLOW_OPENCV_ARCHIVE}"
    URL_HASH SHA256=44c106d5bb47efec04e531fd93008b3fcd1d27138985c5baf4eafac0e1ec9e9d
    PATCH_COMMAND "${CMAKE_COMMAND}" "-DOPENCV_SOURCE_DIR=<SOURCE_DIR>"
        -P "${CMAKE_CURRENT_LIST_DIR}/PatchOpenCV.cmake")
message(STATUS "Building OpenCV 4.12.0 from pinned source (first build needs Internet).")
FetchContent_MakeAvailable(railflow_opencv)
set(OpenCV_INCLUDE_DIRS "${OPENCV_CONFIG_FILE_INCLUDE_DIR}"
    "${railflow_opencv_BINARY_DIR}" "${railflow_opencv_SOURCE_DIR}/include")
set(OpenCV_LIBS "")
foreach(module IN LISTS railflow_opencv_components)
    list(APPEND OpenCV_INCLUDE_DIRS "${railflow_opencv_SOURCE_DIR}/modules/${module}/include")
    list(APPEND OpenCV_LIBS "opencv_${module}")
endforeach()
