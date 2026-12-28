#pragma once
namespace ota_transport {
#if OTA_NO_SWAP
bool wait_for_station();
#endif
bool station_ready();
void register_probe();
void register_fetch();
}
