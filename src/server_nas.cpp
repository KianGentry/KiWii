#include "mkwii/server_internal.h"

#include "mkwii/nas_http.h"

#include <cerrno>
#include <charconv>
#include <cctype>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <unistd.h>

namespace mkwii {

namespace {

constexpr std::size_t max_nas_request_size = 8192;
constexpr std::size_t nas_receive_chunk_size = 1024;

bool header_name_equals(std::string_view actual, std::string_view expected) {
    if (actual.size() != expected.size()) {
        return false;
    }
    for (std::size_t index = 0; index < actual.size(); ++index) {
        if (std::tolower(static_cast<unsigned char>(actual[index])) !=
            std::tolower(static_cast<unsigned char>(expected[index]))) {
            return false;
        }
    }
    return true;
}

std::size_t http_content_length(const std::string &request,
    std::size_t header_end) {
    std::size_t line_start = 0;
    while (line_start < header_end) {
        const std::size_t line_end = request.find("\r\n", line_start);
        if (line_end == std::string::npos || line_end > header_end) {
            break;
        }

        const std::size_t colon = request.find(':', line_start);
        if (colon != std::string::npos && colon < line_end) {
            const std::string_view name(
                request.data() + line_start, colon - line_start);
            if (header_name_equals(name, "Content-Length")) {
                std::size_t value_start = colon + 1;
                while (value_start < line_end &&
                    (request[value_start] == ' ' || request[value_start] == '\t')) {
                    ++value_start;
                }

                std::size_t value = 0;
                const char *first = request.data() + value_start;
                const char *last = request.data() + line_end;
                const auto parsed = std::from_chars(first, last, value);
                return parsed.ec == std::errc{} && parsed.ptr == last ? value : 0;
            }
        }

        if (line_end + 2 > header_end) {
            break;
        }
        line_start = line_end + 2;
    }
    return 0;
}

bool nas_request_complete(const std::string &request) {
    const std::size_t header_end = request.find("\r\n\r\n");
    if (header_end == std::string::npos) {
        return false;
    }

    const std::size_t content_length =
        http_content_length(request, header_end);
    return request.size() >= header_end + 4 + content_length;
}

std::string receive_nas_request(int client_socket) {
    std::string request;
    char chunk[nas_receive_chunk_size]{};
    while (request.size() <= max_nas_request_size) {
        if (nas_request_complete(request)) {
            break;
        }

        const ssize_t received = recv(
            client_socket, chunk, sizeof(chunk), 0);
        if (received > 0) {
            request.append(chunk, static_cast<std::size_t>(received));
            continue;
        }
        if (received < 0 && errno == EINTR) {
            continue;
        }
        break;
    }
    return request;
}

} // namespace

void handle_nas_connection(int nas_socket) {
    const int client_socket = accept(nas_socket, nullptr, nullptr);
    if (client_socket < 0) {
        return;
    }

    set_receive_timeout(client_socket, 2);
    const std::string request = receive_nas_request(client_socket);
    const std::string response = nas_response_for_request(request);
    send_all(client_socket, response.data(), response.size());
    close(client_socket);
}

} // namespace mkwii
