cmake_minimum_required(VERSION 3.20)
project(LookACat CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(LookACat WIN32 src/main.cpp src/pet.cpp src/garden.cpp src/render.cpp)
target_compile_definitions(LookACat PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
target_link_libraries(LookACat PRIVATE user32 gdi32 shell32 shcore advapi32)
if(MSVC)
  target_compile_options(LookACat PRIVATE /W4 /permissive- /fp:fast)
endif()
