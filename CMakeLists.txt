# Was 3.0.2, which CMake 4.x refuses outright: compatibility with anything
# below 3.5 was removed, so the project could no longer be configured at all.
cmake_minimum_required( VERSION 3.10 )

project( buddhabrot CXX )

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# USE_OPENGL is now a real option on every platform. It used to be declared
# only on Apple, with a plain set(USE_OPENGL OFF) elsewhere that shadowed -- and
# so silently discarded -- any -DUSE_OPENGL=ON the user passed.
if (APPLE)
	option(USE_OPENGL "Build to be able to use the OpenGL and GLUT libraries" ON)
else ()
	option(USE_OPENGL "Build to be able to use the OpenGL and GLUT libraries" OFF)
endif (APPLE)
option(OPENCL_DOUBLE_PRECISION "Uses double precision for GPU processing of fractal. Use clinfo to check if GPU has either cl_khr_fp64 or cl_amd_fp64 extensions before enabling" OFF)

message( "Compiling with options:" )
message( "\tUSE_OPENGL := " ${USE_OPENGL} )
message( "\tOPENCL_DOUBLE_PRECISION := " ${OPENCL_DOUBLE_PRECISION} )

# Find OpenGL and GLUT
if (USE_OPENGL)
	find_package(OpenGL REQUIRED)
	message(STATUS "OPENGL_FOUND := TRUE") # Would not run if not found as required
	find_package(GLUT REQUIRED)
	message(STATUS "GLUT_FOUND := TRUE")
endif (USE_OPENGL)

# Find OpenCL. Every render runs through it: the multithreaded cpu path that
# used to sit beside it is gone, since a formula given at run time can only be
# compiled into a kernel. On a machine without a GPU an OpenCL cpu runtime,
# such as PoCL, renders on the processor instead.
find_package(OpenCL 1.2 REQUIRED)
message(STATUS "OpenCL_FOUND := TRUE")

# Png writing is done here, over zlib.
#
# It used to go through stb_image_write.h, which in turn replaced a ~117 MB
# OpenCV dependency pulled in for one imwrite() call. stb had to go too: it
# does its size arithmetic in int, so it cannot write an image whose rgba
# bytes reach 2^31 -- a hard cap of 23170 x 23170 -- which is smaller than the
# largest render this program can compute. See src/io/PNGStream.hpp.
#
# zlib is a smaller and more widely installed dependency than the one it
# replaces, needs no download or pinning, and is what libpng itself sits on.
find_package(ZLIB REQUIRED)
message(STATUS "ZLIB_FOUND := TRUE (" ${ZLIB_VERSION_STRING} ")")

# Add source files
file(GLOB_RECURSE SOURCE_FILES 
	${CMAKE_SOURCE_DIR}/src/*.c
	${CMAKE_SOURCE_DIR}/src/*.cpp)
	
# Add header files
file(GLOB_RECURSE HEADER_FILES 
	${CMAKE_SOURCE_DIR}/src/*.h
	${CMAKE_SOURCE_DIR}/src/*.hpp)

# Build Application
add_executable( ${PROJECT_NAME}
	${SOURCE_FILES}
	${HEADER_FILES}
)

# Definitions, includes and libraries are all attached to the target rather
# than leaking into the whole directory. include_directories() in particular
# used to be called as include_directories(${PROJECT_NAME} PUBLIC ...), which
# is not a valid signature for that command: "buddhabrot" and "PUBLIC" were
# quietly taken to be relative include directories.
if (USE_OPENGL)
	target_compile_definitions( ${PROJECT_NAME} PRIVATE USE_OPENGL=true )
else ()
	target_compile_definitions( ${PROJECT_NAME} PRIVATE USE_OPENGL=false )
endif (USE_OPENGL)

if (OPENCL_DOUBLE_PRECISION)
	target_compile_definitions( ${PROJECT_NAME} PRIVATE DOUBLE_SUPPORT_AVAILABLE=true )
else ()
	target_compile_definitions( ${PROJECT_NAME} PRIVATE DOUBLE_SUPPORT_AVAILABLE=false )
endif (OPENCL_DOUBLE_PRECISION)

# The program uses the OpenCL 1.2 API. Without this, current headers assume
# 3.0 and flag 1.2 calls such as clCreateCommandQueue as deprecated.
target_compile_definitions( ${PROJECT_NAME} PRIVATE CL_TARGET_OPENCL_VERSION=120 )

target_include_directories(${PROJECT_NAME} PRIVATE
	${OPENGL_INCLUDE_DIRS}
	${GLUT_INCLUDE_DIRS}
	${OpenCL_INCLUDE_DIRS}
	${ZLIB_INCLUDE_DIRS})

target_link_libraries(${PROJECT_NAME} PRIVATE
	${OPENGL_LIBRARIES}
	${GLUT_LIBRARIES}
	${OpenCL_LIBRARIES}
	ZLIB::ZLIB)

# Put the kernel next to the executable so that the program can be run from
# anywhere, not only from the root of the repository.
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		${CMAKE_SOURCE_DIR}/src/EscapeKernel.cl
		$<TARGET_FILE_DIR:${PROJECT_NAME}>/EscapeKernel.cl)
