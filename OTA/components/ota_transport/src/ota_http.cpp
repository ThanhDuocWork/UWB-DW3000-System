#include "ota_http.h"
#include "pi_status_uart.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "http_parser.h"
#include "lwip/dns.h"
#include "lwip/sockets.h"
#include "lwip/tcpip.h"
#include "task_log.h"
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <new>
#include <unistd.h>

namespace ota_transport {
namespace {
constexpr char tag[] = "ota_http";
constexpr int poll_ms = 100;
constexpr int64_t second = 1000000;

struct Response {
    Transfer transfer;
    int64_t last_byte = esp_timer_get_time();
    bool warned = false;
    bool complete = false;
    uint8_t error = ok;

    bool active()
    {
        if (pi_status::cancelled()) return false;
        const int64_t elapsed = esp_timer_get_time() - last_byte;
        if (!transfer.expected) return elapsed < 30 * second;
        if (!warned && elapsed >= 15 * second) {
            TASK_LOGW(tag, "No image bytes for 15 s");
            warned = true;
        }
        return elapsed < 180 * second;
    }
};

// A DNS callback may outlive a cancelled session. It owns only its lookup,
// never a worker stack pointer or a notification for a subsequent download.
struct Lookup {
    char host[256];
    std::atomic<unsigned> owners{2};
    std::atomic<bool> done{false};
    in_addr address{};

    void release()
    {
        if (--owners == 0) delete this;
    }
};

void resolved(const char *, const ip_addr_t *ip, void *context)
{
    auto *lookup = static_cast<Lookup *>(context);
    if (ip && IP_IS_V4(ip)) lookup->address.s_addr = ip4_addr_get_u32(ip_2_ip4(ip));
    lookup->done = true;
    lookup->release();
}

void start_lookup(void *context)
{
    auto *lookup = static_cast<Lookup *>(context);
    ip_addr_t ip{};
    const err_t err = dns_gethostbyname(lookup->host, &ip, resolved, lookup);
    if (err != ERR_INPROGRESS) resolved(nullptr, err == ERR_OK ? &ip : nullptr, lookup);
}

bool resolve_host(Response &response, const char *host, size_t length, in_addr &address)
{
    if (!length || length >= sizeof(Lookup::host)) return false;
    auto *lookup = new (std::nothrow) Lookup;
    if (!lookup) return false;
    std::memcpy(lookup->host, host, length);
    lookup->host[length] = 0;
    if (inet_pton(AF_INET, lookup->host, &address) == 1) {
        delete lookup;
        return true;
    }
    if (tcpip_try_callback(start_lookup, lookup) != ERR_OK) {
        delete lookup;
        return false;
    }
    while (!lookup->done && response.active()) vTaskDelay(pdMS_TO_TICKS(poll_ms));
    if (lookup->done) address = lookup->address;
    lookup->release();
    return address.s_addr != 0;
}

bool wait_socket(Response &response, int fd, bool writing)
{
    while (response.active()) {
        fd_set ready, errors;
        FD_ZERO(&ready);
        FD_SET(fd, &ready);
        errors = ready;
        timeval timeout{0, poll_ms * 1000};
        const int n = select(fd + 1, writing ? nullptr : &ready, writing ? &ready : nullptr,
                             &errors, &timeout);
        if (n < 0 || FD_ISSET(fd, &errors)) return false;
        if (n > 0) return response.active();
    }
    return false;
}

bool send_request(Response &response, int fd, const char *url)
{
    http_parser_url fields{};
    const size_t length = std::strlen(url);
    if (length > 512 || std::strncmp(url, "http://", 7) ||
        std::strpbrk(url, "\r\n") || http_parser_parse_url(url, length, 0, &fields) ||
        !(fields.field_set & (1 << UF_HOST)) ||
        (fields.field_set & ((1 << UF_USERINFO) | (1 << UF_FRAGMENT)))) return false;

    const auto host = fields.field_data[UF_HOST];
    sockaddr_in peer{};
    peer.sin_family = AF_INET;
    peer.sin_port = htons((fields.field_set & (1 << UF_PORT)) ? fields.port : 80);
    if (!peer.sin_port || !resolve_host(response, url + host.off, host.len, peer.sin_addr) ||
        !response.active() || fcntl(fd, F_SETFL, O_NONBLOCK) < 0) return false;
    if (connect(fd, reinterpret_cast<sockaddr *>(&peer), sizeof(peer)) < 0) {
        if (errno != EINPROGRESS || !wait_socket(response, fd, true)) return false;
        int error = 0;
        socklen_t size = sizeof(error);
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size) || error) return false;
    }

    const char *authority = url + 7;
    const size_t authority_size = std::strcspn(authority, "/?");
    const char *path = authority + authority_size;
    char request[640];
    const int count = std::snprintf(request, sizeof(request),
        "GET %s%s HTTP/1.1\r\nHost: %.*s\r\nConnection: close\r\n\r\n",
        *path == '/' ? "" : "/", path, int(authority_size), authority);
    if (count <= 0 || size_t(count) >= sizeof(request)) return false;
    for (int sent = 0; sent < count;) {
        if (!wait_socket(response, fd, true)) return false;
        const int n = send(fd, request + sent, count - sent, 0);
        if (n < 0 && errno == EAGAIN) continue;
        if (n <= 0) return false;
        sent += n;
    }
    return true;
}

int headers_complete(http_parser *parser)
{
    auto &response = *static_cast<Response *>(parser->data);
    if (parser->status_code != 200 || parser->upgrade) {
        TASK_LOGE(tag, "GET rejected: status=%u", unsigned(parser->status_code));
        return -1;
    }
    const size_t expected = response.transfer.expected;
    if (expected && parser->content_length != UINT64_MAX && parser->content_length != expected) {
        response.error = wrong_size;
        return -1;
    }
    return 0;
}

int receive_body(http_parser *parser, const char *data, size_t length)
{
    auto &response = *static_cast<Response *>(parser->data);
    if (!response.active()) return -1;
    if (response.transfer.expected && length) {
        response.last_byte = esp_timer_get_time();
        response.warned = false;
    }
    response.error = response.transfer.consume(response.transfer.context, data, length);
    return response.error ? -1 : 0;
}

int message_complete(http_parser *parser)
{
    static_cast<Response *>(parser->data)->complete = true;
    http_parser_pause(parser, 1);
    return 0;
}

bool read_response(Response &response, int fd)
{
    http_parser parser{};
    http_parser_init(&parser, HTTP_RESPONSE);
    parser.data = &response;
    http_parser_settings callbacks{};
    callbacks.on_headers_complete = headers_complete;
    callbacks.on_body = receive_body;
    callbacks.on_message_complete = message_complete;
    // One worker only; keep network buffers off its FreeRTOS stack.
    static char bytes[1024];
    while (wait_socket(response, fd, false)) {
        const int count = recv(fd, bytes, sizeof(bytes), 0);
        if (count < 0 && errno == EAGAIN) continue;
        if (count < 0) return false;
        const size_t used = http_parser_execute(&parser, &callbacks, bytes, count);
        if (response.complete) {
            if (used < size_t(count) && response.transfer.expected) response.error = wrong_size;
            return used == size_t(count) && response.active();
        }
        if (!count || used != size_t(count) || HTTP_PARSER_ERRNO(&parser) != HPE_OK) return false;
    }
    return false;
}
} // namespace

uint8_t http_get(const char *url, Transfer transfer)
{
    Response response{transfer};
    const uint8_t failure = transfer.expected ? http_image : http_manifest;
    if (!response.active()) return aborted;
    const int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) return failure;
    const bool success = send_request(response, fd, url) && read_response(response, fd);
    close(fd);
    if (pi_status::cancelled()) return aborted;
    if (response.error) return response.error;
    if (!success) return failure;
    return ok;
}
} // namespace ota_transport
