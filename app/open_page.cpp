// Opens the YTune page on the console's browser.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

extern "C" int sceKernelSendNotificationRequest(int, void *, size_t, int);
extern "C" int sceUserServiceInitialize(void *);
extern "C" int sceSystemServiceLaunchWebBrowser(const char *, void *);

static void say(const char *text)
{
    struct { char pad[45]; char msg[3075]; } n;
    memset(&n, 0, sizeof n);
    snprintf(n.msg, sizeof n.msg, "%s", text);
    sceKernelSendNotificationRequest(0, &n, sizeof n, 0);
}

int main()
{
    int s = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(5757);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    const bool up = s >= 0 && !connect(s, (sockaddr *)&a, sizeof a);
    if (s >= 0) close(s);
    if (!up) { say("YTune is not running: load ytune-menu first"); return 1; }

    // As in the SDK's browser sample: the user service first, or the launch is refused.
    sceUserServiceInitialize(nullptr);
    const int rc = sceSystemServiceLaunchWebBrowser("http://127.0.0.1:5757/tv", nullptr);
    if (rc) {
        char text[128];
        snprintf(text, sizeof text, "YTune: could not open the browser (%08x). Open http://127.0.0.1:5757", (unsigned)rc);
        say(text);
        return 1;
    }
    return 0;
}
