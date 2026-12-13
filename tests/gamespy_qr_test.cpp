#include "mkwii/gamespy_qr.h"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <string>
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

std::vector<std::uint8_t> availability_request() {
	return {
		0x09, 0x00, 0x00, 0x00, 0x00,
		'm', 'a', 'r', 'i', 'o', 'k', 'a', 'r', 't', 'w', 'i', 'i', 0x00,
	};
}

std::vector<std::uint8_t> heartbeat_packet() {
	return {
		0x03, 0xef, 0x95, 0x37, 0x05,
		'l', 'o', 'c', 'a', 'l', 'i', 'p', 0x00,
		'1', '9', '2', '.', '1', '6', '8', '.', '1', '.', '8', '4', 0x00,
		'l', 'o', 'c', 'a', 'l', 'p', 'o', 'r', 't', 0x00,
		'6', '0', '6', '1', '7', 0x00,
		'n', 'a', 't', 'n', 'e', 'g', 0x00,
		'1', 0x00,
		's', 't', 'a', 't', 'e', 'c', 'h', 'a', 'n', 'g', 'e', 'd', 0x00,
		'1', 0x00,
		'g', 'a', 'm', 'e', 'n', 'a', 'm', 'e', 0x00,
		'm', 'a', 'r', 'i', 'o', 'k', 'a', 'r', 't', 'w', 'i', 'i', 0x00,
	};
}

void test_availability_requests() {
	constexpr std::string_view test_name = "availability requests";
	const std::vector<std::uint8_t> request = availability_request();

	check(test_name, "valid request was rejected",
		mkwii::is_mariokartwii_availability_request(request));
	check_equal(test_name, "availability response differs",
		mkwii::availability_response(),
		std::vector<std::uint8_t>{0xfe, 0xfd, 0x09, 0x00, 0x00, 0x00, 0x00});

	std::vector<std::uint8_t> wrong_command = request;
	wrong_command[0] = 0x00;
	check(test_name, "wrong command was accepted",
		!mkwii::is_mariokartwii_availability_request(wrong_command));

	std::vector<std::uint8_t> wrong_session = request;
	wrong_session[1] = 0x01;
	check(test_name, "non-zero session was accepted",
		!mkwii::is_mariokartwii_availability_request(wrong_session));

	std::vector<std::uint8_t> wrong_game = request;
	wrong_game[5] = 'M';
	check(test_name, "wrong game name was accepted",
		!mkwii::is_mariokartwii_availability_request(wrong_game));

	std::vector<std::uint8_t> truncated = request;
	truncated.pop_back();
	check(test_name, "truncated request was accepted",
		!mkwii::is_mariokartwii_availability_request(truncated));

	check(test_name, "empty request was accepted",
		!mkwii::is_mariokartwii_availability_request({}));
}

void test_heartbeat() {
	constexpr std::string_view test_name = "heartbeat";
	const std::vector<std::uint8_t> heartbeat = heartbeat_packet();

	check(test_name, "valid heartbeat was rejected",
		mkwii::is_mariokartwii_heartbeat(heartbeat));
	check(test_name, "session ID was decoded incorrectly",
		mkwii::qr_session_id(heartbeat) == 0x053795ef);
	check_equal(test_name, "statechanged field differs",
		mkwii::qr_field_value(heartbeat, "statechanged"), std::string("1"));
	check_equal(test_name, "localip field differs",
		mkwii::qr_field_value(heartbeat, "localip"), std::string("192.168.1.84"));
	check_equal(test_name, "localport field differs",
		mkwii::qr_field_value(heartbeat, "localport"), std::string("60617"));
	check_equal(test_name, "gamename field differs",
		mkwii::qr_field_value(heartbeat, "gamename"), std::string("mariokartwii"));
	check(test_name, "missing field should be empty",
		mkwii::qr_field_value(heartbeat, "missing").empty());

	std::vector<std::uint8_t> wrong_command = heartbeat;
	wrong_command[0] = 0x00;
	check(test_name, "wrong heartbeat command was accepted",
		!mkwii::is_mariokartwii_heartbeat(wrong_command));
	check(test_name, "empty heartbeat was accepted",
		!mkwii::is_mariokartwii_heartbeat({}));
	check(test_name, "short packet should have zero session ID",
		mkwii::qr_session_id({0x03}) == 0);
}

void test_challenge_response() {
	constexpr std::string_view test_name = "challenge response";
	const std::vector<std::uint8_t> challenge =
		mkwii::qr_challenge_response(0x053795ef, "192.168.1.84", 60617);

	check(test_name, "challenge length differs",
		challenge.size() == 28);
	check(test_name, "challenge header differs",
		challenge[0] == 0xfe && challenge[1] == 0xfd &&
		challenge[2] == 0x01);
	check(test_name, "challenge session ID differs",
		challenge[3] == 0xef && challenge[4] == 0x95 &&
		challenge[5] == 0x37 && challenge[6] == 0x05);

	const std::string challenge_text(
		challenge.begin() + 7,
		std::find(challenge.begin() + 7, challenge.end(), 0x00));
	check(test_name, "challenge text should be 20 bytes",
		challenge_text.size() == 20);
	check(test_name, "challenge random prefix should contain uppercase letters",
		std::all_of(challenge_text.begin(), challenge_text.begin() + 6,
			[](unsigned char character) {
				return character >= 'A' && character <= 'Z';
			}));
	check(test_name, "challenge should encode IP and port",
		challenge_text.compare(6, 14, "00C0A80154ECC9") == 0);
	check(test_name, "challenge should be NUL terminated",
		!challenge.empty() && challenge.back() == 0x00);
	check(test_name, "invalid IPv4 address should not produce a challenge",
		mkwii::qr_challenge_response(
			0x053795ef, "999.168.1.84", 60617).empty());
	check(test_name, "malformed IPv4 address should not produce a challenge",
		mkwii::qr_challenge_response(
			0x053795ef, "192.168.1", 60617).empty());

	check_equal(test_name, "registered response differs",
		mkwii::qr_registered_response(0x053795ef),
		std::vector<std::uint8_t>{0xfe, 0xfd, 0x0a, 0xef, 0x95, 0x37, 0x05});
}

void test_challenge_matching() {
	constexpr std::string_view test_name = "challenge matching";
	const std::vector<std::uint8_t> challenge =
		mkwii::qr_challenge_response(0x053795ef, "192.168.1.84", 60617);
	const std::string challenge_text(
		challenge.begin() + 7,
		std::find(challenge.begin() + 7, challenge.end(), 0x00));
	constexpr std::string_view secret_key = "9r3Rmy";

	const std::vector<std::uint8_t> client_response =
		mkwii::qr_client_challenge_response(
			0x053795ef, challenge_text, std::string(secret_key));
	check(test_name, "valid challenge did not match",
		mkwii::qr_challenge_matches(
			client_response, challenge_text, std::string(secret_key)));

	std::vector<std::uint8_t> invalid_response = client_response;
	invalid_response.back() = invalid_response.back() == 0x00 ? 0x01 : 0x00;
	check(test_name, "invalid challenge unexpectedly matched",
		!mkwii::qr_challenge_matches(
			invalid_response, challenge_text, std::string(secret_key)));

	check(test_name, "empty secret key should produce no client response",
		mkwii::qr_client_challenge_response(
			0x053795ef, challenge_text, "").empty());
	check(test_name, "empty secret key should not match",
		!mkwii::qr_challenge_matches(client_response, challenge_text, ""));
	check(test_name, "empty challenge packet should not match",
		!mkwii::qr_challenge_matches({}, challenge_text, std::string(secret_key)));
}

} // namespace

int main() {
	test_availability_requests();
	test_heartbeat();
	test_challenge_response();
	test_challenge_matching();

	if (failures != 0) {
		std::cerr << failures << " GameSpy QR test failure(s)\n";
		return 1;
	}
	return 0;
}
