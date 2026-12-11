cmake_minimum_required(VERSION 3.16)
project(dw3000_fault_tests LANGUAGES CXX)
enable_testing()
add_executable(dw3000_fault_test ../dw3000_fault_test.cpp)
target_compile_features(dw3000_fault_test PRIVATE cxx_std_17)
target_include_directories(dw3000_fault_test PRIVATE
    ../../components/drivers/dw3000/include
    ../../components/utils/include)
add_test(NAME dw3000_fault COMMAND dw3000_fault_test)
