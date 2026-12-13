#include "mkwii/gamespy_browser.h"

#include <cstdint>
#include <iostream>
#include <string_view>
#include <vector>

namespace {

int failures = 0;

void check(std::string_view test_name, std::string_view detail, bool condition) {
	if (!condition) {
		std::cerr << "FAIL [" << test_name << "] " << detail << '\n';
		++failures;
	}
}

template <typename T>
void check_equal(std::string_view test_name, std::string_view detail,
	const T &actual, const T &expected) {
	check(test_name, detail, actual == expected);
}

std::vector<std::uint8_t> browser_request() {
	std::vector<std::uint8_t> request = {
		0x00, 0xab, 0x00, 0x01, 0x03, 0x00, 0x00, 0x00, 0x00,
		'm', 'a', 'r', 'i', 'o', 'k', 'a', 'r', 't', 'w', 'i', 'i', 0x00,
		'm', 'a', 'r', 'i', 'o', 'k', 'a', 'r', 't', 'w', 'i', 'i', 0x00,
		'g', 'S', '.', 'k', '{', 'H', 'X', '?',
		'd', 'w', 'c', '_', 'p', 'i', 'd', ' ', '=', ' ', '1', 0x00,
		'\\', 'n', 'u', 'm', 'p', 'l', 'a', 'y', 'e', 'r', 's',
		'\\', 'm', 'a', 'x', 'p', 'l', 'a', 'y', 'e', 'r', 's', 0x00,
		'd', 'w', 'c', '_', 'p', 'i', 'd', '\\', 'd', 'w', 'c', '_',
		'm', 't', 'y', 'p', 'e', 0x00,
		0x00, 0x00, 0x00, 0x00,
	};
	request[0] = static_cast<std::uint8_t>(request.size() >> 8);
	request[1] = static_cast<std::uint8_t>(request.size() & 0xff);
	return request;
}

void test_valid_request() {
	constexpr std::string_view test_name = "valid request";
	const std::vector<std::uint8_t> packet = browser_request();
	mkwii::BrowserRequest parsed{};

	check(test_name, "valid browser request was rejected",
		mkwii::parse_browser_request(packet, parsed));
	check_equal(test_name, "game name differs",
		parsed.game_name, std::string("mariokartwii"));
	check_equal(test_name, "challenge differs",
		parsed.challenge, std::string("gS.k{HX?"));
	check_equal(test_name, "filter differs",
		parsed.filter, std::string("dwc_pid = 1"));
	check(test_name, "field count differs", parsed.fields.size() == 2);
	check_equal(test_name, "first field differs",
		parsed.fields[0], std::string("numplayers"));
	check_equal(test_name, "second field differs",
		parsed.fields[1], std::string("maxplayers"));
}

void test_malformed_requests() {
	constexpr std::string_view test_name = "malformed requests";
	const std::vector<std::uint8_t> packet = browser_request();

	std::vector<std::uint8_t> wrong_size = packet;
	wrong_size[1] ^= 0x01;
	mkwii::BrowserRequest parsed{};
	check(test_name, "wrong declared size was accepted",
		!mkwii::parse_browser_request(wrong_size, parsed));
	check(test_name, "failed parse should clear output",
		parsed.game_name.empty() && parsed.challenge.empty() &&
		parsed.filter.empty() && parsed.fields.empty());

	std::vector<std::uint8_t> wrong_type = packet;
	wrong_type[2] = 0x01;
	check(test_name, "wrong packet type was accepted",
		!mkwii::parse_browser_request(wrong_type, parsed));

	std::vector<std::uint8_t> truncated = packet;
	truncated.resize(14);
	truncated[0] = 0x00;
	truncated[1] = 0x0e;
	check(test_name, "truncated packet was accepted",
		!mkwii::parse_browser_request(truncated, parsed));

	check(test_name, "empty packet was accepted",
		!mkwii::parse_browser_request({}, parsed));
}

void test_empty_server_response() {
	constexpr std::string_view test_name = "empty server response";
	mkwii::BrowserRequest request;
	request.fields = {"numplayers", "maxplayers"};

	const std::vector<std::uint8_t> response =
		mkwii::browser_empty_server_list(request, "192.168.1.200", 28910);
	check(test_name, "empty server response should not be empty",
		!response.empty());
	check(test_name, "IPv4 address differs",
		response[0] == 192 && response[1] == 168 &&
		response[2] == 1 && response[3] == 200);
	check(test_name, "port differs",
		response[4] == 0x70 && response[5] == 0xee);
	check(test_name, "field count differs",
		response[6] == 0 && response[7] == 2);
	check(test_name, "response should include the end marker",
		response.size() >= 4 &&
		response[response.size() - 4] == 0xff &&
		response[response.size() - 3] == 0xff &&
		response[response.size() - 2] == 0xff &&
		response[response.size() - 1] == 0xff);

	check(test_name, "invalid address should produce an empty response",
		mkwii::browser_empty_server_list(request, "invalid", 28910).empty());
}

} // namespace

int main() {
	test_valid_request();
	test_malformed_requests();
	test_empty_server_response();

	if (failures != 0) {
		std::cerr << failures << " GameSpy browser test failure(s)\n";
		return 1;
	}
	return 0;
}
