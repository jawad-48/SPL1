cmake_minimum_required(VERSION 3.16)
project(SPL1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra $<$<CONFIG:Release>:-O2>)
endif()

add_library(math_core STATIC src/math_utils.cpp)
add_library(neural_core STATIC src/neural_network.cpp src/neural_backpropagation.cpp src/neural_training.cpp)
target_link_libraries(neural_core PUBLIC math_core)

add_library(baseline STATIC
    src/traffic_data.cpp src/features.cpp src/metrics.cpp
    src/linear_regression.cpp src/baseline_pipeline.cpp src/baseline_report.cpp src/sample_partitions.cpp)
target_link_libraries(baseline PUBLIC math_core)
add_library(routing_core STATIC
    src/graph.cpp src/speed_forecaster.cpp src/travel_time_graph.cpp
    src/route_planner.cpp src/clock_origin.cpp src/routing_cli.cpp)
target_link_libraries(routing_core PUBLIC baseline)

add_executable(linear_baseline src/baseline_main.cpp)
target_link_libraries(linear_baseline PRIVATE baseline)
add_library(neural_experiment_core STATIC src/neural_checkpoint.cpp src/neural_experiment.cpp src/forecast_comparison.cpp)
target_link_libraries(neural_experiment_core PUBLIC neural_core baseline)
add_executable(neural_full_training src/neural_full_training.cpp)
target_link_libraries(neural_full_training PRIVATE neural_experiment_core)
add_executable(forecast_comparison src/forecast_comparison_main.cpp)
target_link_libraries(forecast_comparison PRIVATE neural_experiment_core)
add_executable(routing src/routing_main.cpp)
target_link_libraries(routing PRIVATE routing_core)
add_custom_target(applications DEPENDS linear_baseline routing neural_full_training forecast_comparison)

enable_testing()
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/test_tmp")

# Each test has its own main. CTest runs from the repository root for data paths.
function(add_spl_test name library)
    add_executable(${name} tests/${name}.cpp)
    target_link_libraries(${name} PRIVATE ${library})
    add_test(NAME ${name} COMMAND ${name} ${ARGN})
    set_tests_properties(${name} PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        ENVIRONMENT "TMPDIR=${CMAKE_BINARY_DIR}/test_tmp;TEMP=${CMAKE_BINARY_DIR}/test_tmp;TMP=${CMAKE_BINARY_DIR}/test_tmp"
        RUN_SERIAL TRUE)
endfunction()

add_spl_test(test_baseline_data baseline)
add_spl_test(test_baseline_model baseline)
add_spl_test(test_math_utils baseline)
add_spl_test(test_neural_network neural_core)
add_spl_test(test_neural_forward neural_core)
add_spl_test(test_neural_backpropagation neural_core)
add_spl_test(test_neural_training neural_core)
add_spl_test(test_neural_validation neural_core)
add_spl_test(test_sample_partitions baseline)
add_spl_test(test_neural_checkpoint neural_experiment_core)
add_spl_test(test_forecast_comparison neural_experiment_core)
add_spl_test(test_baseline_end_to_end baseline)
add_spl_test(test_graph routing_core)
add_spl_test(test_travel_time routing_core)
add_spl_test(test_speed_forecaster routing_core)
add_spl_test(test_route_integration routing_core)
add_spl_test(test_routing_cli routing_core)
add_spl_test(test_routing_executable baseline $<TARGET_FILE:routing>)
add_dependencies(test_routing_executable routing)
add_spl_test(test_clock_origin routing_core)
add_spl_test(test_unavailable_sensor routing_core)

add_executable(test_cleaning tools/test_cleaning.cpp)
add_test(NAME test_cleaning COMMAND test_cleaning)
set_tests_properties(test_cleaning PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# Offline tools are built only when requested.
foreach(tool prepare_data select_sensors sensor_gaps validate_data)
    add_executable(${tool} EXCLUDE_FROM_ALL tools/${tool}.cpp)
endforeach()
target_link_libraries(sensor_gaps PRIVATE baseline)
add_custom_target(data_tools DEPENDS prepare_data select_sensors sensor_gaps validate_data)

add_executable(route_diagnostics tools/route_diagnostics.cpp)
target_link_libraries(route_diagnostics PRIVATE routing_core)
add_test(NAME test_route_diagnostics COMMAND route_diagnostics data/traffic_data.csv data/sensor_distances.csv)
set_tests_properties(test_route_diagnostics PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

add_executable(verify_full_dataset tools/verify_full_dataset.cpp)

add_custom_target(setup_full_data
    COMMAND ${CMAKE_COMMAND} -DPROJECT_ROOT=${CMAKE_SOURCE_DIR}
        -DVERIFY_EXE=$<TARGET_FILE:verify_full_dataset>
        -DPREPARE_EXE=$<TARGET_FILE:prepare_data>
        -DVALIDATE_EXE=$<TARGET_FILE:validate_data>
        -P ${CMAKE_SOURCE_DIR}/cmake/setup_full_data.cmake
    DEPENDS verify_full_dataset prepare_data validate_data
    VERBATIM)

add_executable(sensor_topology_audit tools/sensor_topology_audit.cpp)

add_executable(eligibility_audit tools/eligibility_audit.cpp)
target_link_libraries(eligibility_audit PRIVATE baseline)

# Source-independent inference; production routing remains unchanged.
add_library(window_forecasting STATIC src/window_forecaster.cpp)
target_link_libraries(window_forecasting PUBLIC neural_experiment_core)
add_spl_test(test_window_forecaster window_forecasting)
add_test(NAME test_window_forecaster_full COMMAND test_window_forecaster --full)
set_tests_properties(test_window_forecaster_full PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" RUN_SERIAL TRUE SKIP_RETURN_CODE 77)

add_library(traffic_window STATIC src/traffic_window.cpp)
target_link_libraries(traffic_window PUBLIC window_forecasting)
add_spl_test(test_traffic_window traffic_window)
add_test(NAME test_traffic_window_full COMMAND test_traffic_window --full)
set_tests_properties(test_traffic_window_full PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" RUN_SERIAL TRUE SKIP_RETURN_CODE 77)

add_library(traffic_feed STATIC src/traffic_feed.cpp)
target_link_libraries(traffic_feed PUBLIC traffic_window)
add_executable(traffic_feed_demo src/traffic_feed_demo.cpp)
target_link_libraries(traffic_feed_demo PRIVATE traffic_feed)
add_dependencies(applications traffic_feed_demo)
add_spl_test(test_traffic_feed traffic_feed)
add_test(NAME test_traffic_feed_full COMMAND test_traffic_feed --full)
set_tests_properties(test_traffic_feed_full PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" RUN_SERIAL TRUE SKIP_RETURN_CODE 77)

add_library(manual_traffic_input STATIC src/manual_traffic_input.cpp)
target_link_libraries(manual_traffic_input PUBLIC traffic_feed)
add_executable(manual_traffic_demo src/manual_traffic_demo.cpp)
target_link_libraries(manual_traffic_demo PRIVATE manual_traffic_input)
add_dependencies(applications manual_traffic_demo)
add_spl_test(test_manual_traffic_input manual_traffic_input)
add_test(NAME test_manual_traffic_input_full COMMAND test_manual_traffic_input --full)
set_tests_properties(test_manual_traffic_input_full PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" RUN_SERIAL TRUE SKIP_RETURN_CODE 77)

add_library(prediction_session STATIC src/prediction_session.cpp)
target_link_libraries(prediction_session PUBLIC manual_traffic_input)
add_executable(prediction_session_demo src/prediction_session_demo.cpp)
target_link_libraries(prediction_session_demo PRIVATE prediction_session)
add_dependencies(applications prediction_session_demo)
add_spl_test(test_prediction_session prediction_session)
add_test(NAME test_prediction_session_full COMMAND test_prediction_session --full)
set_tests_properties(test_prediction_session_full PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" RUN_SERIAL TRUE SKIP_RETURN_CODE 77)

add_library(dynamic_routing STATIC src/dynamic_routing.cpp)
target_link_libraries(dynamic_routing PUBLIC prediction_session routing_core)
add_executable(dynamic_routing_demo src/dynamic_routing_demo.cpp)
target_link_libraries(dynamic_routing_demo PRIVATE dynamic_routing)
add_dependencies(applications dynamic_routing_demo)
add_spl_test(test_dynamic_routing dynamic_routing)
add_test(NAME test_dynamic_routing_full COMMAND test_dynamic_routing --full)
set_tests_properties(test_dynamic_routing_full PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" RUN_SERIAL TRUE SKIP_RETURN_CODE 77)

add_library(congestion STATIC src/congestion.cpp)
target_link_libraries(congestion PUBLIC dynamic_routing)
add_executable(congestion_demo src/congestion_demo.cpp)
target_link_libraries(congestion_demo PRIVATE congestion)
add_dependencies(applications congestion_demo)
add_spl_test(test_congestion congestion)
add_test(NAME test_congestion_full COMMAND test_congestion --full)
set_tests_properties(test_congestion_full PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" RUN_SERIAL TRUE SKIP_RETURN_CODE 77)

add_library(application_session STATIC src/application_session.cpp)
target_link_libraries(application_session PUBLIC congestion)
add_executable(application_selection_demo src/application_selection_demo.cpp)
target_link_libraries(application_selection_demo PRIVATE application_session)
add_dependencies(applications application_selection_demo)
add_spl_test(test_application_session application_session)
add_test(NAME test_application_session_full COMMAND test_application_session --full)
set_tests_properties(test_application_session_full PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" RUN_SERIAL TRUE SKIP_RETURN_CODE 77)

add_library(continuous_cli STATIC src/continuous_cli.cpp)
target_link_libraries(continuous_cli PUBLIC application_session)
target_link_libraries(application_selection_demo PRIVATE continuous_cli)
add_executable(continuous_routing src/continuous_main.cpp)
target_link_libraries(continuous_routing PRIVATE continuous_cli)
add_dependencies(applications continuous_routing)
add_spl_test(test_continuous_cli continuous_cli)
add_test(NAME test_continuous_cli_full COMMAND test_continuous_cli --full)
set_tests_properties(test_continuous_cli_full PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" RUN_SERIAL TRUE SKIP_RETURN_CODE 77)

add_spl_test(test_application_lifecycle continuous_cli)

add_spl_test(test_application_integration continuous_cli)
add_test(NAME test_application_integration_full COMMAND test_application_integration --full)
set_tests_properties(test_application_integration_full PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" RUN_SERIAL TRUE SKIP_RETURN_CODE 77)

add_executable(scenario_demo src/scenario_demo.cpp)
target_link_libraries(scenario_demo PRIVATE continuous_cli)
add_dependencies(applications scenario_demo)
add_test(NAME test_scenario_selection COMMAND scenario_demo --unit)
add_test(NAME test_scenario_selection_full COMMAND scenario_demo --full)
set_tests_properties(test_scenario_selection test_scenario_selection_full PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" RUN_SERIAL TRUE)
set_tests_properties(test_scenario_selection_full PROPERTIES SKIP_RETURN_CODE 77)

add_executable(routing_comparison src/routing_comparison_main.cpp)
target_link_libraries(routing_comparison PRIVATE prediction_session routing_core)
add_dependencies(applications routing_comparison)
add_test(NAME test_routing_comparison COMMAND routing_comparison --unit)
add_test(NAME test_routing_comparison_full COMMAND routing_comparison --full)
set_tests_properties(test_routing_comparison test_routing_comparison_full PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" RUN_SERIAL TRUE)
set_tests_properties(test_routing_comparison_full PROPERTIES SKIP_RETURN_CODE 77)
