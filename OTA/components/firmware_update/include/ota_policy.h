#pragma once

#include <cstddef>

bool ota_staging_allowed();
bool ota_verify_candidate(std::size_t file_size);
