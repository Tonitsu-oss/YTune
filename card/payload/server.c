/* The local HTTP server that keeps the injected script's log. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include "server.h"

char g_key[33];

int exists(const char *p) { struct stat st; return stat(p, &st) == 0; }

/* ---- local server for the injected script ---- */

static void answer(int fd, int status) {
    char h[128];
    int n = snprintf(h, sizeof(h), "HTTP/1.1 %d X\r\nContent-Length: 0\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n", status);
    send(fd, h, (size_t)n, MSG_NOSIGNAL);
}

static void serve_one(int fd) {
    static char req[0x20000];
    struct timeval tv = {3, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    size_t n = 0, need = 0;
    char *body = NULL;
    while (n < sizeof(req) - 1) {
        ssize_t r = recv(fd, req + n, sizeof(req) - 1 - n, 0);
        if (r <= 0) break;
        n += (size_t)r;
        req[n] = 0;
        if (!body && (body = strstr(req, "\r\n\r\n"))) {
            body += 4;
            char *cl = strcasestr(req, "\r\ncontent-length:");
            long v = cl && cl < body ? strtol(cl + 17, NULL, 10) : 0;
            if (v < 0 || (size_t)v > sizeof(req)) return;
            need = (size_t)(body - req) + (size_t)v;
        }
        if (body && n >= need) break;
    }
    if (!body) return;
    /* A web page could reach this port too, so nothing is answered without the key. */
    char want[64];
    snprintf(want, sizeof(want), "\r\nx-spcard: %s\r\n", g_key);
    char *hit = strcasestr(req, want);
    if (!hit || hit + strlen(want) > body - 2) { answer(fd, 403); return; }

    if (strncmp(req, "POST /log ", 10)) { answer(fd, 404); return; }
    FILE *f = fopen(DIR "/card.txt", "a");
    if (f) {
        fwrite(body, 1, n - (size_t)(body - req), f);
        fputc('\n', f);
        fclose(f);
    }
    answer(fd, 200);
}

void *server_thread(void *arg) {
    int s = (int)(intptr_t)arg;
    for (;;) {
        int c = accept(s, NULL, NULL);
        if (c < 0) { usleep(200000); continue; }
        serve_one(c);
        close(c);
    }
    return NULL;
}

int listen_local(void) {
    int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    if (s < 0) return -1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(PORT), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    if (bind(s, (struct sockaddr *)&a, sizeof(a)) || listen(s, 16)) { close(s); return -1; }
    return s;
}
