#include "mkwii/gamespy_profile.h"

#include <iomanip>
#include <mutex>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string_view>

#include <openssl/evp.h>

namespace mkwii {
namespace {

constexpr char keepalive_message[] = "\\ka\\\\final\\";
constexpr std::string_view text_alphabet = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
constexpr std::string_view default_user_id = "0000000000002";

std::mutex random_text_mutex;

std::string random_text(std::size_t length, std::string_view alphabet) {
    static std::mt19937 generator(std::random_device{}());
    std::lock_guard<std::mutex> lock(random_text_mutex);
    std::uniform_int_distribution<std::size_t> distribution(0, alphabet.size() - 1);

    std::string value;
    value.reserve(length);
    for (std::size_t index = 0; index < length; ++index) {
        value += alphabet[distribution(generator)];
    }
    return value;
}

std::string random_hex(std::size_t length) {
    return random_text(length, "0123456789abcdef");
}

std::string request_value(const std::string& request, std::string_view key) {
    if (key.empty()) {
        return {};
    }
    const std::string search = "\\" + std::string(key) + "\\";
    const std::size_t value_start = request.find(search);
    if (value_start == std::string::npos) {
        return {};
    }

    const std::size_t first = value_start + search.size();
    const std::size_t last = request.find('\\', first);
    if (last == std::string::npos) {
        return request.substr(first);
    }
    return request.substr(first, last - first);
}

std::string md5_hex(std::string_view value) {
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int digest_size = 0;
    EVP_MD_CTX* context = EVP_MD_CTX_new();
    if (context == nullptr ||
        EVP_DigestInit_ex(context, EVP_md5(), nullptr) != 1 ||
        EVP_DigestUpdate(context, value.data(), value.size()) != 1 ||
        EVP_DigestFinal_ex(context, digest, &digest_size) != 1) {
        EVP_MD_CTX_free(context);
        throw std::runtime_error("could not calculate MD5 digest");
    }
    EVP_MD_CTX_free(context);

    std::ostringstream result;
    result << std::hex << std::setfill('0');
    for (unsigned int index = 0; index < digest_size; ++index) {
        const unsigned char byte = digest[index];
        result << std::setw(2) << static_cast<unsigned int>(byte);
    }
    return result.str();
}

bool is_profile_request(const std::string& request,
    std::string_view prefix) {
    constexpr std::string_view suffix = "\\final\\";
    return request.compare(0, prefix.size(), prefix) == 0 &&
        request.size() >= suffix.size() &&
        request.compare(request.size() - suffix.size(),
            suffix.size(), suffix) == 0;
}

std::string profile_user_id(const LoginCredentials& credentials) {
    return credentials.user_id.empty()
        ? std::string(default_user_id)
        : credentials.user_id;
}

void append_profile_field(std::ostringstream& response,
    std::string_view name, std::string_view value) {
    response << '\\' << name << '\\' << value;
}

}  // namespace

bool is_profile_keepalive(const std::string& request) {
    return request == keepalive_message;
}

bool is_profile_login(const std::string& request) {
    return is_profile_request(request, "\\login\\");
}

bool is_profile_getprofile(const std::string& request) {
    return is_profile_request(request, "\\getprofile\\");
}

bool is_profile_updatepro(const std::string& request) {
    return is_profile_request(request, "\\updatepro\\");
}

bool is_profile_status(const std::string& request) {
    return is_profile_request(request, "\\status\\");
}

bool is_profile_addbuddy(const std::string& request) {
    return is_profile_request(request, "\\addbuddy\\");
}

bool is_profile_authadd(const std::string& request) {
    return is_profile_request(request, "\\authadd\\");
}

bool is_profile_delbuddy(const std::string& request) {
    return is_profile_request(request, "\\delbuddy\\");
}

std::string profile_field_value(const std::string& request, const std::string& key) {
    return request_value(request, key);
}

const std::string& profile_keepalive_response() {
    static const std::string response = keepalive_message;
    return response;
}

std::string profile_login_challenge() {
    return "\\lc\\1\\challenge\\" + random_text(10, "ABCDEFGHIJKLMNOPQRSTUVWXYZ") + "\\id\\1\\final\\";
}

std::string profile_login_response(const std::string& request,
    const std::string& server_challenge,
    const LoginCredentials& credentials) {
    const std::string session_key = random_text(8, "0123456789");
    const std::string login_ticket = random_text(16, text_alphabet);
    const std::string user_id = profile_user_id(credentials);
    const std::string request_id = request_value(request, "id");
    const std::string client_challenge = request_value(request, "challenge");
    const std::string digest = md5_hex(credentials.challenge);
    // proof input: digest, 48 spaces, token, both challenges, digest
    const std::string proof_input = digest + std::string(0x30, ' ') +
        credentials.token + server_challenge + client_challenge + digest;
    const std::string proof = md5_hex(proof_input);

    std::ostringstream response;
    response << "\\lc\\2";
    append_profile_field(response, "sesskey", session_key);
    append_profile_field(response, "proof", proof);
    append_profile_field(response, "userid", user_id);
    append_profile_field(response, "profileid", credentials.profile_id);
    append_profile_field(response, "uniquenick", "KiWii" + user_id);
    append_profile_field(response, "lt", login_ticket);
    append_profile_field(response, "id", request_id);
    response << "\\final\\";
    return response.str();
}

std::string profile_getprofile_response(const std::string& request,
    const LoginCredentials& credentials,
    const std::string& firstname,
    const std::string& lastname) {
    const std::string user_id = profile_user_id(credentials);
    const std::string unique_nick = "KiWii" + user_id;
    const std::string email = unique_nick + "@nds";

    std::ostringstream response;
    response << "\\pi\\\\"
            << "profileid\\" << credentials.profile_id
            << "\\nick\\" << unique_nick
            << "\\userid\\" << user_id
            << "\\email\\" << email
            << "\\sig\\" << random_hex(32)
            << "\\uniquenick\\" << unique_nick
            << "\\pid\\11"
            ;
    if (!firstname.empty()) {
        response << "\\firstname\\" << firstname;
    }
    if (!lastname.empty()) {
        response << "\\lastname\\" << lastname;
    }
    response << "\\lon\\0.000000"
            << "\\lat\\0.000000"
            << "\\loc\\\\"
            << "\\id\\" << request_value(request, "id")
            << "\\final\\";
    return response.str();
}

}  // namespace mkwii
