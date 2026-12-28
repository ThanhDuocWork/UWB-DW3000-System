idf_component_register(SRCS "src/anchor_radio.cpp"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES board ranging uwb dw3000 log freertos utils)

target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
