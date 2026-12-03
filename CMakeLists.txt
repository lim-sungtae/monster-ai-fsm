cmake_minimum_required(VERSION 3.20)
project(MonsterAiFsm LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (MSVC)
    # 소스는 UTF-8(한글 로그 문자열). 경고는 오류로 다룬다.
    add_compile_options(/utf-8 /W4 /WX /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

# FSM 코어: 화면·OS 와 무관한 표준 C++
add_library(fsm_core STATIC
    src/fsm/Types.cpp
    src/fsm/RuleTable.cpp
    src/fsm/States.cpp
    src/fsm/StateRegistry.cpp
    src/fsm/Conditions.cpp
    src/fsm/Ai.cpp
)
target_include_directories(fsm_core PUBLIC src)

# 시험 화면: Win32 + GDI (Windows 에서만)
if (WIN32)
    add_executable(monster_ai_demo WIN32 src/app/main.cpp)
    target_link_libraries(monster_ai_demo PRIVATE fsm_core)
    target_compile_definitions(monster_ai_demo PRIVATE UNICODE _UNICODE)
endif()

# 테스트
enable_testing()

add_executable(unit_tests tests/unit_tests.cpp)
target_link_libraries(unit_tests PRIVATE fsm_core)
add_test(NAME unit_tests COMMAND unit_tests)

add_executable(scenario_test tests/scenario_test.cpp)
target_link_libraries(scenario_test PRIVATE fsm_core)
add_test(NAME scenario_test COMMAND scenario_test)
