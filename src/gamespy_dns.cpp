#include "mkwii/gamespy_dns.h"

#include <sstream>

namespace mkwii {
namespace {

std::uint16_t read_u16_be(const std::vector<std::uint8_t> &packet,
	std::size_t offset) {
	return static_cast<std::uint16_t>(
		(static_cast<std::uint16_t>(packet[offset]) << 8) |
		packet[offset + 1]);
}

bool valid_query_header(const std::vector<std::uint8_t> &request) {
	// accept standard requests with one question
	return (request[2] & 0x80) == 0 &&
		(request[2] & 0x78) == 0 &&
		read_u16_be(request, 4) == 1;
}

bool read_question_end(const std::vector<std::uint8_t> &request,
	std::size_t &question_end) {
	// walk uncompressed labels to the root terminator
	std::size_t offset = 12;
	std::size_t name_length = 0;
	while (offset < request.size()) {
		const std::size_t label_length = request[offset++];
		if (label_length == 0) {
			question_end = offset;
			return question_end + 4 <= request.size();
		}
		if (label_length > 63 || label_length > request.size() - offset) {
			return false;
		}
		name_length += label_length + 1;
		if (name_length > 255) {
			return false;
		}
		offset += label_length;
	}
	return false;
}

} // namespace

std::vector<std::uint8_t> dns_a_response(
	const std::vector<std::uint8_t> &request, const std::string &address) {
	if (request.size() < 12 || !valid_query_header(request)) {
		return {};
	}

	std::size_t question_end = 0;
	if (!read_question_end(request, question_end)) {
		return {};
	}
	if (read_u16_be(request, question_end) != 1 ||
		read_u16_be(request, question_end + 2) != 1) {
		return {};
	}
	question_end += 4;

	std::istringstream address_stream(address);
	unsigned int octets[4]{};
	char separator = 0;
	if (!(address_stream >> octets[0] >> separator >> octets[1] >> separator >> octets[2] >> separator >> octets[3]) ||
		separator != '.' || octets[0] > 255 || octets[1] > 255 ||
		octets[2] > 255 || octets[3] > 255) {
		return {};
	}
	address_stream >> std::ws;
	if (!address_stream.eof()) {
		return {};
	}

	std::vector<std::uint8_t> response(request.begin(), request.begin() + question_end);
	response[2] = 0x81;
	response[3] = 0x80;
	response[4] = 0x00;
	response[5] = 0x01;
	response[6] = 0x00;
	response[7] = 0x01;
	response[8] = response[9] = response[10] = response[11] = 0x00;
	// point the answer name back to the question name at offset 12
	response.insert(response.end(), {0xc0, 0x0c, 0x00, 0x01, 0x00, 0x01,
		0x00, 0x00, 0x00, 0x3c, 0x00, 0x04,
		static_cast<std::uint8_t>(octets[0]), static_cast<std::uint8_t>(octets[1]),
		static_cast<std::uint8_t>(octets[2]), static_cast<std::uint8_t>(octets[3])});
	return response;
}

}  // namespace mkwii