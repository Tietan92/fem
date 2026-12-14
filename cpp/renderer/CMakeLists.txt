find_package(VTK COMPONENTS
  CommonColor
  CommonCore
  FiltersSources
  InteractionStyle
  IOOggTheora
  RenderingContextOpenGL2
  RenderingCore
  RenderingFreeType
  RenderingGL2PSOpenGL2
  RenderingOpenGL2
  RenderingAnnotation
)

# Find OpenMP
find_package(OpenMP REQUIRED)

# Find Boost
find_package(Boost REQUIRED)

if (NOT VTK_FOUND)
  message(FATAL_ERROR "femplot: Unable to find the VTK build folder.")
endif()

# Prevent a "command line is too long" failure in Windows.
set(CMAKE_NINJA_FORCE_RESPONSE_FILE "ON" CACHE BOOL "Force Ninja to use response files.")
add_executable(femplot MACOSX_BUNDLE femplot.cpp )
  target_link_libraries(femplot
  PRIVATE
      ${VTK_LIBRARIES}
      fem_core_3d    # header-only FEM core
      OpenMP::OpenMP_CXX
      Boost::boost
)
# vtk_module_autoinit is needed
vtk_module_autoinit(
  TARGETS femplot
  MODULES ${VTK_LIBRARIES}
)
