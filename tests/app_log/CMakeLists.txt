add_executable(app_start_test app_start_test.cpp
    ${ROOT}/components/app/src/app.cpp
    ${ROOT}/components/app/src/app_context.cpp
    ${ROOT}/components/app/src/app_config.cpp)
# app_config.cpp uses designated initializers; require standard support on MSVC.
target_compile_features(app_start_test PRIVATE cxx_std_20)
target_include_directories(app_start_test PRIVATE stubs)
foreach(component app board platform_hal ranging roles uwb utils drivers/dw3000)
    target_include_directories(app_start_test PRIVATE ${ROOT}/components/${component}/include)
endforeach()
add_test(NAME app_start COMMAND app_start_test)

add_executable(uwb_log_test uwb_log_test.cpp ${ROOT}/components/utils/src/uwb_log.cpp)
target_include_directories(uwb_log_test PRIVATE stubs ${ROOT}/components/utils/include)
add_test(NAME uwb_log COMMAND uwb_log_test)
