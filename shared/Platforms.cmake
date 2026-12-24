# Which computers the plugins run on. Include it before project().
# macOS: for a quicker build on your own Mac, pass -DCMAKE_OSX_ARCHITECTURES=arm64 (or x86_64).
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "The oldest macOS")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Apple Silicon and Intel")
# Windows: build Microsoft's C++ runtime in, because not every computer has it.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
