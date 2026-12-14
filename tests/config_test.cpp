#include "mkwii/config.h"

#include <array>
#include <cassert>
#include <cstdlib>
#include <stdexcept>
#include <string>

int main() {
    setenv("MKWII_SERVER_NAME", "test-server", 1);
    setenv("MKWII_ADVERTISED_ADDRESS", "192.0.2.10", 1);
    setenv("MKWII_HEALTH_PORT", "18080", 1);
    setenv("MKWII_DNS_PORT", "15353", 1);
    setenv("MKWII_NAS_PORT", "18080", 1);
    setenv("MKWII_QR_PORT", "27900", 1);
    setenv("MKWII_NATNEG_PORT", "27901", 1);
    setenv("MKWII_PROFILE_PORT", "29900", 1);
    setenv("MKWII_PLAYER_SEARCH_PORT", "29901", 1);
    setenv("MKWII_RELAY_PORT", "22000", 1);
    setenv("MKWII_GAME_PORT", "28910", 1);

    const mkwii::Config config = mkwii::config_from_environment();
    assert(config.server_name == "test-server");
    assert(config.advertised_address == "192.0.2.10");
    assert(config.health_port == 18080);
    assert(config.dns_port == 15353);
    assert(config.nas_port == 18080);
    assert(config.qr_port == 27900);
    assert(config.natneg_port == 27901);
    assert(config.profile_port == 29900);
    assert(config.player_search_port == 29901);
    assert(config.relay_port == 22000);
    assert(config.game_port == 28910);
    assert(config.gamespy_secret_key == "9r3Rmy");

    setenv("MKWII_HEALTH_PORT", "18080junk", 1);
    bool invalid_port_rejected = false;
    try {
        mkwii::config_from_environment();
    } catch (const std::runtime_error& error) {
        invalid_port_rejected = true;
        assert(std::string(error.what()).find("MKWII_HEALTH_PORT") != std::string::npos);
    }
    assert(invalid_port_rejected);
    setenv("MKWII_HEALTH_PORT", "18080", 1);

    setenv("MKWII_ADVERTISED_ADDRESS", "127.0.0.1", 1);
    assert(mkwii::config_from_environment().advertised_address == "127.0.0.1");

    for (const char* address : std::array{
            "", "localhost", "::1", "256.0.0.1", "192x0.2.1",
            "192.0.2.1.extra", "192.168.01.1"}) {
        setenv("MKWII_ADVERTISED_ADDRESS", address, 1);
        bool rejected = false;
        try {
            mkwii::config_from_environment();
        } catch (const std::runtime_error& error) {
            rejected = true;
            assert(std::string(error.what()).find("MKWII_ADVERTISED_ADDRESS") != std::string::npos);
        }
        assert(rejected);
    }
    return 0;
}
