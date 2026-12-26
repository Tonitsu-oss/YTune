// SPDX-License-Identifier: GPL-3.0-or-later
// Opens the browser, and the TV page with the QR code (method taken from Miami YTRadio's homeapp.cpp).
#include "tv.h"
#include "yt/log.hpp"
#include "vendor/qrcodegen/qrcodegen.h"
#include <cstdint>
#include <unistd.h>
#include <ps5/kernel.h>

extern "C" {
int sceKernelDlsym(int handle, const char *symbol, void **address);
}

// Opens the console's own browser. Looked up once running, so a firmware without it still starts us.
bool browser_open(const std::string &url)
{
    void *launch = nullptr;
    uint32_t h = 0;
    if (!kernel_dynlib_handle(getpid(), "libSceSystemService.sprx", &h)) {
        launch = (void *)kernel_dynlib_dlsym(getpid(), h, "sceSystemServiceLaunchWebBrowser");
        if (!launch) sceKernelDlsym((int)h, "sceSystemServiceLaunchWebBrowser", &launch);
    }
    if (!launch) { yt::log::line("browser: no launch function"); return false; }
    int rc = ((int (*)(const char *, void *))launch)(url.c_str(), nullptr);
    yt::log::line("browser: rc=%08x", (unsigned)rc);
    return rc >= 0;
}

static std::string qr_svg(const std::string &text)
{
    uint8_t qr[qrcodegen_BUFFER_LEN_MAX], tmp[qrcodegen_BUFFER_LEN_MAX];
    if (!qrcodegen_encodeText(text.c_str(), tmp, qr, qrcodegen_Ecc_MEDIUM, qrcodegen_VERSION_MIN,
                              qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO, true))
        return "";
    const int n = qrcodegen_getSize(qr), quiet = 4, w = n + 2 * quiet;
    std::string p;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            if (qrcodegen_getModule(qr, x, y))
                p += "M" + std::to_string(x + quiet) + "," + std::to_string(y + quiet) + "h1v1h-1z";
    return "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 " + std::to_string(w) + " " + std::to_string(w) +
           "\" shape-rendering=\"crispEdges\"><rect width=\"100%\" height=\"100%\" fill=\"#fff\"/><path fill=\"#000\" d=\"" + p + "\"/></svg>";
}

std::string tv_page(const std::string &url)
{
    return "<!doctype html><html lang=\"en\"><meta charset=\"utf-8\"><title>YTune</title><style>"
           "body{margin:0;min-height:100vh;display:flex;flex-direction:column;align-items:center;justify-content:center;"
           "background:#0f0f0f;color:#eee;font:22px system-ui,sans-serif;text-align:center}h1,p{margin:8px 0}"
           ".qr{width:220px;height:220px;border-radius:16px;overflow:hidden}.qr svg{width:100%;height:100%}"
           "b{color:#ff5252;font-size:28px}a{margin-top:20px;background:#ff3d52;color:#fff;text-decoration:none;font-weight:700;font-size:36px;padding:22px 60px;border-radius:999px}a:focus,a:hover{outline:5px solid #fff}</style>"
           "<h1>YTune</h1><div class=\"qr\">" + qr_svg(url + "/") + "</div>"
           "<p>Scan the code with your phone<br><b>" + url + "</b></p>"
           "<p>Your phone must be on the same network as the PS5.<br>You can close this: the music keeps playing.</p>"
           "<a href=\"/\">Control here on the PS5</a></html>";
}
