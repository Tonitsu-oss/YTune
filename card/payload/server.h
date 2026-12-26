#ifndef SERVER_H
#define SERVER_H
#include <stddef.h>

#ifndef DIR
#define DIR "/data/spotify-card"
#endif
#ifndef PORT
#define PORT 8098
#endif

extern char g_key[33]; /* 32 hex digits, must be set before server_thread starts */

int exists(const char *path);
int listen_local(void);                         /* socket on 127.0.0.1, or -1 when the port is taken */
void *server_thread(void *socket);
#endif
