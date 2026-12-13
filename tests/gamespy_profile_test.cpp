#include "mkwii/gamespy_profile.h"

#include <algorithm>
#include <cctype>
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

void check_equal(std::string_view test_name, std::string_view detail,
	const std::string &actual, const std::string &expected) {
	check(test_name, detail, actual == expected);
}

void check_contains(std::string_view test_name, const std::string &response,
	std::string_view expected) {
	check(test_name, std::string("missing: ") + std::string(expected),
		response.find(expected) != std::string::npos);
}

void test_keepalive() {
	constexpr std::string_view test_name = "keepalive";
	constexpr std::string_view keepalive = "\\ka\\\\final\\";

	check(test_name, "valid keepalive was rejected",
		mkwii::is_profile_keepalive(std::string(keepalive)));
	check_equal(test_name, "keepalive response differs",
		mkwii::profile_keepalive_response(), std::string(keepalive));
	check(test_name, "missing NUL terminator was accepted",
		!mkwii::is_profile_keepalive("\\ka\\\\final"));
	check(test_name, "login packet was accepted as keepalive",
		!mkwii::is_profile_keepalive("\\login\\final\\"));
}

void test_login_challenge() {
	constexpr std::string_view test_name = "login challenge";
	const std::string challenge = mkwii::profile_login_challenge();

	check(test_name, "challenge prefix differs",
		challenge.compare(0, 16, "\\lc\\1\\challenge\\") == 0);
	check(test_name, "challenge suffix differs",
		challenge.compare(challenge.size() - 12, 12, "\\id\\1\\final\\") == 0);
	check(test_name, "challenge length differs", challenge.size() == 38);

	const std::string random_part = challenge.substr(16, 10);
	check(test_name, "challenge random part should contain uppercase letters",
		!random_part.empty() &&
		std::all_of(random_part.begin(), random_part.end(),
			[](unsigned char character) {
				return character >= 'A' && character <= 'Z';
			}));
}

void test_request_types() {
	constexpr std::string_view test_name = "request types";
	const std::string login =
		"\\login\\\\challenge\\client\\authtoken\\NDStoken\\id\\1\\final\\";
	const std::string getprofile =
		"\\getprofile\\\\sesskey\\12345678\\profileid\\1\\id\\2\\final\\";
	const std::string updatepro =
		"\\updatepro\\\\sesskey\\12345678\\firstname\\Wii:RMCP"
		"\\partnerid\\11\\final\\";
	const std::string status =
		"\\status\\1\\sesskey\\12345678\\statstring\\/SCM/1/SCN/0/VER/90"
		"\\locstring\\\\final\\";
	const std::string addbuddy =
		"\\addbuddy\\sesskey\\12345678\\newprofileid\\2\\reason\\\\final\\";
	const std::string authadd =
		"\\authadd\\sesskey\\12345678\\fromprofileid\\1\\sig\\abc\\final\\";
	const std::string delbuddy =
		"\\delbuddy\\sesskey\\12345678\\delprofileid\\2\\final\\";

	check(test_name, "login request was rejected",
		mkwii::is_profile_login(login));
	check(test_name, "get-profile request was rejected",
		mkwii::is_profile_getprofile(getprofile));
	check(test_name, "update-profile request was rejected",
		mkwii::is_profile_updatepro(updatepro));
	check(test_name, "status request was rejected",
		mkwii::is_profile_status(status));
	check(test_name, "add-buddy request was rejected",
		mkwii::is_profile_addbuddy(addbuddy));
	check(test_name, "auth-add request was rejected",
		mkwii::is_profile_authadd(authadd));
	check(test_name, "delete-buddy request was rejected",
		mkwii::is_profile_delbuddy(delbuddy));

	check(test_name, "login rejected wrong suffix",
		!mkwii::is_profile_login("\\login\\\\challenge\\client"));
	check(test_name, "get-profile accepted wrong prefix",
		!mkwii::is_profile_getprofile("\\status\\\\final\\"));
	check(test_name, "update-profile accepted wrong suffix",
		!mkwii::is_profile_updatepro("\\updatepro\\\\sesskey\\123"));

	check_equal(test_name, "status field differs",
		mkwii::profile_field_value(status, "status"), "1");
	check_equal(test_name, "statstring field differs",
		mkwii::profile_field_value(status, "statstring"),
		"/SCM/1/SCN/0/VER/90");
	check(test_name, "empty locstring field should remain empty",
		mkwii::profile_field_value(status, "locstring").empty());
	check(test_name, "missing field should remain empty",
		mkwii::profile_field_value(status, "missing").empty());
	check(test_name, "empty field key should remain empty",
		mkwii::profile_field_value(status, "").empty());
	check(test_name, "key with no trailing separator should not throw",
		mkwii::profile_field_value("\\status\\1", "status") == "1");
}

void test_getprofile_response() {
	constexpr std::string_view test_name = "get-profile response";
	const std::string getprofile =
		"\\getprofile\\\\sesskey\\12345678\\profileid\\1\\id\\2\\final\\";
	const mkwii::LoginCredentials credentials{
		"", "", "MTQyMDIzMjMyMDc0Ng%2A%2A", "1"};

	const std::string response = mkwii::profile_getprofile_response(
		getprofile, credentials, "Wii:first@RMCP", "last-value");

	check(test_name, "profile response prefix differs",
		response.compare(0, 5, "\\pi\\\\") == 0);
	check(test_name, "profile response suffix differs",
		response.compare(response.size() - 12, 12, "\\id\\2\\final\\") == 0);
	check_contains(test_name, response, "\\profileid\\1\\");
	check_contains(test_name, response,
		"\\nick\\KiWiiMTQyMDIzMjMyMDc0Ng%2A%2A\\");
	check_contains(test_name, response,
		"\\email\\KiWiiMTQyMDIzMjMyMDc0Ng%2A%2A@nds\\");
	check_contains(test_name, response,
		"\\uniquenick\\KiWiiMTQyMDIzMjMyMDc0Ng%2A%2A\\");
	check_contains(test_name, response,
		"\\firstname\\Wii:first@RMCP\\lastname\\last-value\\");
}

void test_login_response() {
	constexpr std::string_view test_name = "login response";
	const std::string login =
		"\\login\\\\challenge\\client\\authtoken\\NDStoken\\id\\1\\final\\";
	const mkwii::LoginCredentials credentials{
		"nas-challenge", "NDS-test-token", "0000000000002", "7"};

	const std::string response =
		mkwii::profile_login_response(login, "SERVERCHALL", credentials);

	check(test_name, "login response prefix differs",
		response.compare(0, 14, "\\lc\\2\\sesskey\\") == 0);
	check_contains(test_name, response, "\\proof\\");
	check_contains(test_name, response, "\\userid\\0000000000002\\");
	check_contains(test_name, response, "\\profileid\\7\\");
	check_contains(test_name, response, "\\uniquenick\\KiWii0000000000002\\");
	check(test_name, "login response suffix differs",
		response.compare(response.size() - 12, 12, "\\id\\1\\final\\") == 0);

	mkwii::LoginCredentials default_credentials{
		"nas-challenge", "NDS-test-token", "", "1"};
	const std::string default_response =
		mkwii::profile_login_response(login, "SERVERCHALL", default_credentials);
	check_contains(test_name, default_response,
		"\\userid\\0000000000002\\");
}

} // namespace

int main() {
	test_keepalive();
	test_login_challenge();
	test_request_types();
	test_getprofile_response();
	test_login_response();

	if (failures != 0) {
		std::cerr << failures << " GameSpy profile test failure(s)\n";
		return 1;
	}
	return 0;
}
