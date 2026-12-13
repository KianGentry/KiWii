#include "mkwii/nas_http.h"

#include <iostream>
#include <string>
#include <string_view>

namespace {

int failures = 0;

void check(std::string_view test_name, std::string_view detail, bool condition) {
	if (!condition) {
		std::cerr << "FAIL [" << test_name << "] " << detail << '\n';
		++failures;
	}
}

bool contains(std::string_view text, std::string_view expected) {
	return text.find(expected) != std::string_view::npos;
}

void check_contains(std::string_view test_name, const std::string &response,
	std::string_view expected) {
	check(test_name, std::string("missing: ") + std::string(expected),
		contains(response, expected));
}

void check_not_contains(std::string_view test_name, const std::string &response,
	std::string_view unexpected) {
	check(test_name, std::string("unexpected: ") + std::string(unexpected),
		!contains(response, unexpected));
}

void check_http(std::string_view test_name, const std::string &response,
	std::string_view content_type) {
	check(test_name, "missing HTTP 200 status", contains(response, "HTTP/1.1 200 OK\r\n"));
	check_contains(test_name, response, content_type);

	const std::size_t separator = response.find("\r\n\r\n");
	check(test_name, "missing header/body separator", separator != std::string::npos);
	if (separator == std::string::npos) {
		return;
	}

	const std::size_t body_start = separator + 4;
	const std::string body = response.substr(body_start);
	const std::string length_marker = "Content-Length: ";
	const std::size_t length_start = response.find(length_marker);
	if (length_start != std::string::npos && length_start < separator) {
		const std::size_t value_start = length_start + length_marker.size();
		const std::size_t value_end = response.find("\r\n", value_start);
		const std::string_view length_text(response.data() + value_start,
			value_end - value_start);
		const std::size_t declared_length = static_cast<std::size_t>(
			std::stoull(std::string(length_text)));
		check(test_name, "Content-Length does not match body",
			declared_length == body.size());
	}
}

std::string http_request(std::string_view path, std::string_view body,
	std::string_view extra_headers = {}) {
	std::string request = "POST ";
	request += path;
	request += " HTTP/1.1\r\nHost: naswii.nintendowifi.net\r\n";
	if (!extra_headers.empty()) {
		request += extra_headers;
		request += "\r\n";
	}
	request += "\r\n";
	request += body;
	return request;
}

std::string soap_request(std::string_view action, std::string_view body) {
	std::string header = "SOAPAction: \"http://gamespy.net/sake/";
	header += action;
	header += "\"";
	return http_request("/SakeStorageServer/StorageServer.asmx", body, header);
}

std::string base64_decode(std::string_view encoded) {
	constexpr std::string_view alphabet =
		"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string decoded;
	for (std::size_t index = 0; index + 3 < encoded.size(); index += 4) {
		const auto value = [&alphabet](char character) {
			return alphabet.find(character);
		};
		const std::size_t a = value(encoded[index]);
		const std::size_t b = value(encoded[index + 1]);
		const std::size_t c = encoded[index + 2] == '*' ? 0 : value(encoded[index + 2]);
		const std::size_t d = encoded[index + 3] == '*' ? 0 : value(encoded[index + 3]);
		if (a == std::string_view::npos || b == std::string_view::npos ||
			(encoded[index + 2] != '*' && c == std::string_view::npos) ||
			(encoded[index + 3] != '*' && d == std::string_view::npos)) {
			break;
		}
		decoded += static_cast<char>((a << 2) | (b >> 4));
		if (encoded[index + 2] != '*') {
			decoded += static_cast<char>(((b & 0xf) << 4) | (c >> 2));
		}
		if (encoded[index + 3] != '*') {
			decoded += static_cast<char>(((c & 3) << 6) | d);
		}
	}
	return decoded;
}

std::string response_parameter(const std::string &response, std::string_view name) {
	const std::string marker = std::string(name) + "=";
	const std::size_t start = response.find(marker);
	if (start == std::string::npos) {
		return {};
	}
	const std::size_t value_start = start + marker.size();
	const std::size_t value_end = response.find('&', value_start);
	const std::size_t end = value_end == std::string::npos
		? response.find('\r', value_start)
		: value_end;
	return response.substr(value_start, end - value_start);
}

void test_connectivity() {
	constexpr std::string_view test_name = "connectivity";
	mkwii::reset_nas_http_state_for_testing();

	const std::string response = mkwii::nas_connectivity_response();
	check_http(test_name, response, "Content-Type: text/html\r\n");
	check_contains(test_name, response, "Content-Length: 2\r\n");
	check_contains(test_name, response, "X-Organization: Nintendo\r\n");
	check_contains(test_name, response, "Server: BigIP\r\n");
	check(test_name, "response does not end with ok", response.ends_with("\r\n\r\nok"));

	const std::string get_response =
		mkwii::nas_response_for_request("GET / HTTP/1.1\r\n\r\n");
	check(test_name, "GET fallback differs from connectivity response",
		get_response == response);
}

void test_login() {
	constexpr std::string_view test_name = "login";
	mkwii::reset_nas_http_state_for_testing();

	const std::string request = http_request("/ac",
		"action=bG9naW4%2A&userid=test&macadr=AA&csnum=BB");
	const std::string response = mkwii::nas_response_for_request(request);

	check_http(test_name, response, "Content-Type: text/plain\r\n");
	check_contains(test_name, response, "NODE: wifiappe1\r\n");
	check_contains(test_name, response,
		"retry=MA**&returncd=MDAx&locator=Z2FtZXNweS5jb20*&");
	check_contains(test_name, response, "&challenge=");
	check_contains(test_name, response, "&token=TkRT");
	check_contains(test_name, response, "&datetime=");
	check(test_name, "login body must end with CRLF", response.ends_with("\r\n"));

	const std::string encoded_token = response_parameter(response, "token");
	const std::string raw_token = base64_decode(encoded_token);
	const mkwii::LoginCredentials credentials =
		mkwii::credentials_for_token(raw_token);
	check(test_name, "credentials must resolve from raw token",
		credentials.token == raw_token);
	check(test_name, "unknown token must not resolve",
		mkwii::credentials_for_token("NDS-unknown").token.empty());

	const std::string second = mkwii::nas_response_for_request(request);
	check(test_name, "successive logins must have random session values",
		second != response);
}

void test_account_creation() {
	constexpr std::string_view test_name = "account creation";
	mkwii::reset_nas_http_state_for_testing();

	const std::string request = http_request("/ac",
		"action=YWNjdGNyZWF0ZQ%2A%2A&userid=test&macadr=AA&csnum=BB");
	const std::string response = mkwii::nas_response_for_request(request);
	check_http(test_name, response, "Content-Type: text/plain\r\n");
	check_contains(test_name, response,
		"retry=MA**&returncd=MDAy&userid=");
	check_contains(test_name, response, "&datetime=");

	const std::string repeated = mkwii::nas_response_for_request(request);
	check(test_name, "account creation must be stable for the same console",
		response_parameter(response, "userid") ==
		response_parameter(repeated, "userid"));
}

void test_sake_records() {
	constexpr std::string_view test_name = "Sake records";
	mkwii::reset_nas_http_state_for_testing();

	const std::string get_empty = soap_request("GetMyRecords",
		"<GetMyRecords/>");
	const std::string empty_response =
		mkwii::nas_response_for_request(get_empty);
	check_http(test_name, empty_response, "Content-Type: text/xml; charset=utf-8\r\n");
	check_contains(test_name, empty_response,
		"<GetMyRecordsResult>Success</GetMyRecordsResult>");
	check_contains(test_name, empty_response, "<values></values>");

	const std::string first_request = soap_request("CreateRecord",
		"<CreateRecord><loginTicket>ticket-a</loginTicket><gameid>1687</gameid>"
		"<tableid>FriendInfo</tableid><info>friend-code-a</info></CreateRecord>");
	const std::string first_response =
		mkwii::nas_response_for_request(first_request);
	check_contains(test_name, first_response,
		"<CreateRecordResult>Success</CreateRecordResult>");
	check_contains(test_name, first_response, "<recordid>1</recordid>");

	const std::string second_request = soap_request("CreateRecord",
		"<CreateRecord><loginTicket>ticket-a</loginTicket><gameid>1687</gameid>"
		"<tableid>FriendInfo</tableid><info>friend-code-b</info></CreateRecord>");
	const std::string second_response =
		mkwii::nas_response_for_request(second_request);
	check_contains(test_name, second_response, "<recordid>2</recordid>");

	const std::string records_request = soap_request("GetMyRecords",
		"<GetMyRecords><loginTicket>ticket-a</loginTicket></GetMyRecords>");
	const std::string records_response =
		mkwii::nas_response_for_request(records_request);
	check_contains(test_name, records_response, "<recordid>1</recordid>");
	check_contains(test_name, records_response, "<gameid>1687</gameid>");
	check_contains(test_name, records_response, "<tableid>FriendInfo</tableid>");
	check_contains(test_name, records_response, "<info>friend-code-a</info>");
	check_contains(test_name, records_response, "<info>friend-code-b</info>");

	const std::string other_request = soap_request("GetMyRecords",
		"<GetMyRecords><loginTicket>ticket-b</loginTicket></GetMyRecords>");
	const std::string other_response =
		mkwii::nas_response_for_request(other_request);
	check_not_contains(test_name, other_response, "<recordid>1</recordid>");
	check_contains(test_name, other_response, "<values></values>");
}

void test_action_in_body_is_not_header_source() {
	constexpr std::string_view test_name = "SOAP header routing";
	mkwii::reset_nas_http_state_for_testing();

	const std::string request = soap_request("CreateRecord",
		"<CreateRecord><info>GetMyRecords</info></CreateRecord>");
	const std::string response = mkwii::nas_response_for_request(request);
	check_contains(test_name, response,
		"<CreateRecordResult>Success</CreateRecordResult>");
}

void test_unknown_requests() {
	constexpr std::string_view test_name = "unknown requests";
	mkwii::reset_nas_http_state_for_testing();

	const std::string response = mkwii::nas_connectivity_response();
	check(test_name, "malformed POST must use connectivity fallback",
		mkwii::nas_response_for_request("POST /unknown HTTP/1.1\r\n\r\n") ==
		response);
	check(test_name, "unknown SOAP action must use connectivity fallback",
		mkwii::nas_response_for_request(soap_request("Unknown",
			"<Unknown/>")) == response);
}

} // namespace

int main() {
	test_connectivity();
	test_login();
	test_account_creation();
	test_sake_records();
	test_action_in_body_is_not_header_source();
	test_unknown_requests();

	if (failures != 0) {
		std::cerr << failures << " NAS HTTP test failure(s)\n";
		return 1;
	}
	return 0;
}