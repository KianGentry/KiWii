#include "mkwii/server_internal.h"

#include "mkwii/gamespy_profile.h"
#include "mkwii/nas_http.h"

#include <ctime>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace mkwii {

namespace {

std::mutex buddy_mutex;
std::mutex profile_write_mutex;
std::unordered_map<std::string, int> active_profiles;
std::unordered_map<std::string, std::unordered_set<std::string>> pending_requests;

std::string buddy_message(const std::string &command, const std::string &source, const std::string &message) {
    return "\\bm\\" + command +
        "\\f\\" + source +
        "\\date\\" + std::to_string(std::time(nullptr)) +
        "\\msg\\" + message +
        "\\final\\";
}

bool send_profile_message(int socket_fd, const std::string &message) {
    std::lock_guard<std::mutex> lock(profile_write_mutex);
    return send_all(socket_fd, message.data(), message.size());
}

std::string profile_request_token(const std::string &request) {
    const std::size_t marker = request.find("\\authtoken\\");
    if (marker == std::string::npos) {
        return {};
    }

    const std::size_t value_start = marker + 11;
    const std::size_t value_end = request.find('\\', value_start);
    if (value_end == std::string::npos) {
        return request.substr(value_start);
    }
    return request.substr(value_start, value_end - value_start);
}

void register_active_profile(const std::string &profile_id, int socket_fd) {
    if (profile_id.empty()) {
        return;
    }
    std::lock_guard<std::mutex> lock(buddy_mutex);
    active_profiles[profile_id] = socket_fd;
}

void unregister_active_profile(const std::string &profile_id, int socket_fd) {
    if (profile_id.empty()) {
        return;
    }
    std::lock_guard<std::mutex> lock(buddy_mutex);
    const auto found = active_profiles.find(profile_id);
    if (found != active_profiles.end() && found->second == socket_fd) {
        active_profiles.erase(found);
    }
}

void notify_profile_added(const std::string &source_profile_id,
    const std::string &target_profile_id) {
    if (target_profile_id.empty() || target_profile_id == source_profile_id) {
        return;
    }

    std::lock_guard<std::mutex> lock(buddy_mutex);
    pending_requests[target_profile_id].insert(source_profile_id);
    const auto found = active_profiles.find(target_profile_id);
    if (found != active_profiles.end()) {
        send_profile_message(
            found->second,
            buddy_message("2", source_profile_id, "\\r\\n\\r\\n|signed|KiWii"));
    }
}

void accept_profile_request(const std::string &source_profile_id,
    const std::string &target_profile_id) {
    if (source_profile_id.empty()) {
        return;
    }

    std::lock_guard<std::mutex> lock(buddy_mutex);
    pending_requests[target_profile_id].erase(source_profile_id);
    const auto found = active_profiles.find(source_profile_id);
    if (found != active_profiles.end()) {
        send_profile_message(found->second, buddy_message("4", target_profile_id, ""));
    }
}

void remove_profile_buddy(const std::string &profile_id,
    const std::string &target_profile_id) {
    std::lock_guard<std::mutex> lock(buddy_mutex);
    pending_requests[profile_id].erase(target_profile_id);
}

}

void handle_profile_connection(int profile_socket) {
    const int client_socket = accept(profile_socket, nullptr, nullptr);
    if (client_socket < 0) {
        return;
    }
    int keepalive = 1;
    setsockopt(client_socket, SOL_SOCKET, SO_KEEPALIVE, &keepalive, sizeof(keepalive));
    const std::string login_challenge = profile_login_challenge();
    LoginCredentials credentials;
    std::string firstname;
    std::string lastname;
    const std::string server_challenge =
        profile_field_value(login_challenge, "challenge");
    send_profile_message(client_socket, login_challenge);

    std::string request_buffer;
    char request_chunk[4096];
    while (true) {
        const ssize_t packet_size = recv(client_socket, request_chunk, sizeof(request_chunk), 0);
        if (packet_size <= 0) {
            break;
        }
        request_buffer.append(request_chunk, static_cast<std::size_t>(packet_size));
        while (true) {
            const std::size_t message_end = request_buffer.find("\\final\\");
            if (message_end == std::string::npos) {
                break;
            }
            const std::size_t message_size = message_end + 7;
            const std::string request = request_buffer.substr(0, message_size);
            request_buffer.erase(0, message_size);
            if (is_profile_keepalive(request)) {
                const std::string &response = profile_keepalive_response();
                send_profile_message(client_socket, response);
            } else if (is_profile_login(request)) {
                const std::string token = profile_request_token(request);
                credentials = credentials_for_token(token);
                const std::string response =
                    profile_login_response(request, server_challenge, credentials);
                send_profile_message(client_socket, response);
            } else if (is_profile_getprofile(request)) {
                const std::string response =
                    profile_getprofile_response(request, credentials, firstname, lastname);
                send_profile_message(client_socket, response);
            } else if (is_profile_updatepro(request)) {
                const std::string updated_firstname = profile_field_value(request, "firstname");
                const std::string updated_lastname = profile_field_value(request, "lastname");
                if (!updated_firstname.empty()) firstname = updated_firstname;
                if (!updated_lastname.empty()) lastname = updated_lastname;
            } else if (is_profile_status(request)) {
                register_active_profile(credentials.profile_id, client_socket);
            } else if (is_profile_addbuddy(request)) {
                const std::string target = profile_field_value(request, "newprofileid");
                notify_profile_added(credentials.profile_id, target);
            } else if (is_profile_authadd(request)) {
                const std::string source = profile_field_value(request, "fromprofileid");
                accept_profile_request(source, credentials.profile_id);
            } else if (is_profile_delbuddy(request)) {
                const std::string target = profile_field_value(request, "delprofileid");
                remove_profile_buddy(credentials.profile_id, target);
            }
        }
    }
    unregister_active_profile(credentials.profile_id, client_socket);
    close(client_socket);
}

} // namespace mkwii
