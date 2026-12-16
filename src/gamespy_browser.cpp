#include "mkwii/gamespy_browser.h"

#include <arpa/inet.h>
#include <limits>

namespace mkwii {
namespace {

constexpr std::size_t browser_header_size = 9;
constexpr std::size_t browser_challenge_size = 8;

std::string read_c_string(const std::vector<std::uint8_t> &packet,
	std::size_t &offset) {
	const std::size_t start = offset;
	while (offset < packet.size() && packet[offset] != 0) {
		++offset;
	}
	if (offset == packet.size()) {
		return {};
	}
	++offset;
	return std::string(packet.begin() + start, packet.begin() + offset - 1);
}

void append_u16_be(std::vector<std::uint8_t> &output, std::uint16_t value) {
	output.push_back(static_cast<std::uint8_t>(value >> 8));
	output.push_back(static_cast<std::uint8_t>(value & 0xff));
}

void append_address(std::vector<std::uint8_t> &output,
	const in_addr &address) {
	const auto *bytes = reinterpret_cast<const std::uint8_t *>(&address.s_addr);
	output.insert(output.end(), bytes, bytes + 4);
}

std::vector<std::string> split_fields(const std::string &field_text) {
	std::vector<std::string> fields;
	std::size_t field_start = 0;
	while (field_start < field_text.size()) {
		const std::size_t separator = field_text.find('\\', field_start);
		const std::size_t field_length =
			separator == std::string::npos
				? std::string::npos
				: separator - field_start;
		const std::string field = field_text.substr(field_start, field_length);
		if (!field.empty()) {
			fields.push_back(field);
		}
		if (separator == std::string::npos) {
			break;
		}
		field_start = separator + 1;
	}
	return fields;
}

}  // namespace

bool parse_browser_request(const std::vector<std::uint8_t> &packet,
	BrowserRequest &request) {
	request = {};
	if (packet.size() < 15 || packet[2] != 0x00) {
		return false;
	}
	const std::size_t declared_size = (static_cast<std::size_t>(packet[0]) << 8) | packet[1];
	if (declared_size != packet.size()) {
		return false;
	}
	// packet order: header, game names, challenge, filter, fields, trailer
	std::size_t offset = browser_header_size;
	const std::string query_game = read_c_string(packet, offset);
	request.game_name = read_c_string(packet, offset);
	if (query_game.empty() || request.game_name.empty() ||
		offset + browser_challenge_size > packet.size()) {
		return false;
	}
	request.challenge.assign(packet.begin() + offset, packet.begin() + offset + browser_challenge_size);
	offset += browser_challenge_size;
	request.filter = read_c_string(packet, offset);
	const std::string field_text = read_c_string(packet, offset);
	if (offset + 4 > packet.size()) {
		return false;
	}
	request.fields = split_fields(field_text);
	for (const std::string &field : request.fields) {
		if (field.size() > std::numeric_limits<std::uint16_t>::max()) {
			request = {};
			return false;
		}
	}
	return true;
}

std::vector<std::uint8_t> browser_empty_server_list(
	const BrowserRequest &request, const std::string &address,
	std::uint16_t port) {
	in_addr parsed_address{};
	if (inet_pton(AF_INET, address.c_str(), &parsed_address) != 1) {
		return {};
	}
	if (request.fields.size() >
		std::numeric_limits<std::uint16_t>::max()) {
		return {};
	}

	std::vector<std::uint8_t> response;
	append_address(response, parsed_address);
	append_u16_be(response, port);
	append_u16_be(response,
		static_cast<std::uint16_t>(request.fields.size()));
	for (const std::string &field : request.fields) {
		response.insert(response.end(), field.begin(), field.end());
		response.push_back(0x00);
		response.push_back(0x00);
	}
	response.push_back(0x00);
	response.insert(response.end(), {0xff, 0xff, 0xff, 0xff});
	return response;
}

}  // namespace mkwii