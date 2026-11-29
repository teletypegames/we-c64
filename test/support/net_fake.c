#include <stdio.h>
#include <string.h>
#include "net_fake.h"

#define REQUEST_MAX 1024
#define ANSWER_MAX 16384
#define PIECE 300

static char root[256] = ".";
static char request[REQUEST_MAX + 1];
static unsigned int request_length;
static unsigned char answer[ANSWER_MAX];
static unsigned int answer_length, answer_at;
static int answered, waited, connected;
static char error_text[64];

void net_fake_serve(const char *folder)
{
    snprintf(root, sizeof root, "%s", folder);
}

static void put(const char *text, unsigned int length)
{
    if (answer_length + length > ANSWER_MAX) length = ANSWER_MAX - answer_length;
    memcpy(answer + answer_length, text, length);
    answer_length += length;
}

static void put_text(const char *text)
{
    put(text, (unsigned int)strlen(text));
}

static void put_error(int status, const char *reason)
{
    char head[160], body[96];
    snprintf(body, sizeof body, "<html><body>%d %s</body></html>\n", status, reason);
    snprintf(head, sizeof head, "HTTP/1.0 %d %s\r\nContent-Type: text/html\r\nContent-Length: %u\r\n\r\n", status,
             reason, (unsigned int)strlen(body));
    put_text(head);
    put_text(body);
}

static int ends_with(const char *text, const char *end)
{
    size_t n = strlen(text), m = strlen(end);
    return n >= m && strcmp(text + n - m, end) == 0;
}

static void put_file(const char *path)
{
    static char body[ANSWER_MAX];
    char file[REQUEST_MAX + 256 + 1], head[128];
    FILE *f;
    size_t n;
    snprintf(file, sizeof file, "%s%s", root, path);
    f = fopen(file, "rb");
    if (!f) {
        put_error(404, "File not found");
        return;
    }
    n = fread(body, 1, sizeof body - 256, f);
    fclose(f);
    snprintf(head, sizeof head, "HTTP/1.0 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: %u\r\n\r\n",
             (unsigned int)n);
    put_text(head);
    put(body, (unsigned int)n);
}

static void serve(void)
{
    char path[REQUEST_MAX + 1];
    char *end;
    answer_length = answer_at = 0;
    answered = 1;
    if (strncmp(request, "GET ", 4) != 0) {
        put_error(400, "Bad request");
        return;
    }
    snprintf(path, sizeof path, "%s", request + 4);
    end = strchr(path, ' ');
    if (end) *end = 0;
    if (ends_with(path, "/NOLENGTH.PRG")) {
        put_text("HTTP/1.0 200 OK\r\nContent-Type: application/octet-stream\r\n\r\n");
        put("\x01\x08nolength", 10);
    } else if (ends_with(path, "/TRAILING.PRG")) {
        put_text("HTTP/1.0 200 OK\r\nContent-Length: 4\r\n\r\ntail\r\nNO CARRIER\r\n");
    } else if (ends_with(path, "/LEADING.PRG")) {
        put_text("\r\nHTTP/1.0 200 OK\r\nContent-Length: 4\r\n\r\nlead");
    } else if (!strstr(request, "\r\nHost: ")) {
        put_error(400, "no Host header");
    } else {
        put_file(path);
    }
}

static int start(void) { return 0; }

static int connect_to(const char *host, unsigned int port)
{
    (void)host;
    if (port == 1) {
        snprintf(error_text, sizeof error_text, "refused");
        return -1;
    }
    request_length = 0;
    request[0] = 0;
    answer_length = answer_at = 0;
    answered = waited = 0;
    connected = 1;
    return 0;
}

static int send_data(const unsigned char *data, unsigned int length)
{
    if (!connected || request_length + length > REQUEST_MAX) return -1;
    memcpy(request + request_length, data, length);
    request_length += length;
    request[request_length] = 0;
    if (!answered && strstr(request, "\r\n\r\n")) serve();
    return 0;
}

static int receive(unsigned char *buffer, unsigned int max)
{
    unsigned int n;
    if (!connected) return NET_ERROR;
    if (!answered) return NET_WAIT;
    if (!waited) {
        waited = 1;
        return NET_WAIT;
    }
    n = answer_length - answer_at;
    if (n > max) n = max;
    if (n > PIECE) n = PIECE;
    memcpy(buffer, answer + answer_at, n);
    answer_at += n;
    return (int)n;
}

static void close_connection(void) { connected = 0; }

static const char *error(void) { return error_text; }

const NetDriver net_fake = { "fake", start, connect_to, send_data, receive, close_connection, error };
