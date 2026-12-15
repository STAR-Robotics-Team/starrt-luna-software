cmake_minimum_required(VERSION 3.8)
project(luna_modes)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(ament_cmake REQUIRED)
find_package(diagnostic_msgs REQUIRED)
find_package(luna_interfaces REQUIRED)
find_package(rclcpp REQUIRED)
find_package(std_msgs REQUIRED)

# The mode rules, with no ROS node inside, so the unit tests can link them directly.
add_library(mode_logic STATIC
  src/mode_state_machine.cpp
  src/heartbeat_monitor.cpp
  src/diagnostic_faults.cpp)
target_include_directories(mode_logic PUBLIC
  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>)
target_link_libraries(mode_logic PUBLIC ${luna_interfaces_TARGETS})

add_executable(mode_manager src/mode_manager.cpp)
target_link_libraries(mode_manager
  mode_logic
  rclcpp::rclcpp
  ${diagnostic_msgs_TARGETS}
  ${std_msgs_TARGETS})

install(TARGETS mode_manager DESTINATION lib/${PROJECT_NAME})

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  # Files carry no copyright header because the repository LICENSE covers them,
  # so skip ament_copyright and run cpplint without its copyright check.
  list(APPEND AMENT_LINT_AUTO_EXCLUDE ament_cmake_copyright ament_cmake_cpplint)
  ament_lint_auto_find_test_dependencies()
  ament_cpplint(FILTERS "-legal/copyright")

  # Unit tests: the mode rules on their own, in microseconds.
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(test_mode_state_machine test/test_mode_state_machine.cpp)
  target_link_libraries(test_mode_state_machine mode_logic)
  ament_add_gtest(test_heartbeat_monitor test/test_heartbeat_monitor.cpp)
  target_link_libraries(test_heartbeat_monitor mode_logic)
  ament_add_gtest(test_diagnostic_faults test/test_diagnostic_faults.cpp)
  target_link_libraries(test_diagnostic_faults mode_logic)

  # Launch tests: mode_manager running as a real node, talked to over ROS.
  find_package(launch_testing_ament_cmake REQUIRED)
  add_launch_test(test/test_requests.launch.py)
  add_launch_test(test/test_link_loss.launch.py)
endif()

ament_package()
