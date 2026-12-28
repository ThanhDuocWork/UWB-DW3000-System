#include "../src/ota_http.h"

using ota_transport::image_result;

static_assert(image_result(0, 0, 3) == 7);
static_assert(image_result(0, 2, 3) == 7);
static_assert(image_result(0, 3, 3) == 0);
static_assert(image_result(0, 4, 3) == 6);
static_assert(image_result(6, 0, 3) == 6);
static_assert(image_result(7, 3, 3) == 7);
static_assert(image_result(10, 2, 3) == 10);
static_assert(image_result(12, 2, 3) == 12);
