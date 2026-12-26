// SPDX-License-Identifier: GPL-2.0-or-later

// The menu on the console: a software framebuffer for its canvas, the pad for what was
// pressed, and the homebrew loader's "start this next" to hand over to the game loader.

#include <cstdio>
#include <algorithm>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <switch.h>

#include "app.h"
#include "gpu.h"
#include "sound.h"
#include "lfs/lfs_run.h"
#include "covers.h"
#include "nup.h"
#include "platform.h"
#include "standin.h"
#include "transfer.h"

#ifndef __SWITCH2__
// The Switch 1 has no Joy-Con 2 to slide on a table: its pointer is a USB mouse's, if one is plugged in (HID's own mouse), with
// the calls libounce gives the Switch 2's (PadPointer), so the loop below is the same for both.
namespace {
enum PadPointerSide { PadPointerSide_None = 0, PadPointerSide_Left = 1, PadPointerSide_Right = 2 };
struct PadPointer {
    bool active{};
    PadPointerSide side{PadPointerSide_None}; // (a USB mouse is no Joy-Con: it takes none of the pad's buttons)
    int x{}, y{};
    int delta_x{}, delta_y{};
    int wheel_delta_y{};
    u32 buttons_cur{}, buttons_old{};
    int w{}, h{};
};
Result padPointerInitialize(PadPointer* p, int w, int h) {
    hidInitializeMouse();
    p->w = w, p->h = h;
    return 0;
}
void padPointerUpdate(PadPointer* p, PadState*) {
    HidMouseState s{};
    p->buttons_old = p->buttons_cur;
    if (hidGetMouseStates(&s, 1) == 0 || !(s.attributes & HidMouseAttribute_IsConnected)) {
        p->active = false, p->buttons_cur = 0, p->delta_x = p->delta_y = p->wheel_delta_y = 0;
        return;
    }
    // (HID gives the mouse's place on a 1280 by 720 screen)
    p->active = true;
    p->x = std::clamp(static_cast<int>(s.x) * p->w / 1280, 0, p->w - 1);
    p->y = std::clamp(static_cast<int>(s.y) * p->h / 720, 0, p->h - 1);
    p->delta_x = s.delta_x * p->w / 1280, p->delta_y = s.delta_y * p->h / 720;
    p->wheel_delta_y = s.wheel_delta_y;
    p->buttons_cur = s.buttons;
}
u32 padPointerGetButtons(const PadPointer* p) {
    return p->buttons_cur;
}
u32 padPointerGetButtonsDown(const PadPointer* p) {
    return p->buttons_cur & ~p->buttons_old;
}
void padPointerExit(PadPointer*) {}
} // namespace
#endif

// ---------------------------------------------------------------------------------------------
// The network: only when asked (covers downloaded or received, files from a computer)

namespace Platform {
namespace {

bool g_sockets = false;

bool Sockets() {
    if (!g_sockets) {
        // Room for the buffers the file receiver may ask for (menu.cfg's transfer_rcvbuf_kb goes
        // up to 2048 KB) and for sending a file back at a good pace; the defaults if that is refused.
        SocketInitConfig config = *socketGetDefaultInitConfig();
        config.tcp_tx_buf_size = 0x40000;
        config.tcp_rx_buf_size = 0x40000;
        config.tcp_tx_buf_max_size = 0x100000;
        config.tcp_rx_buf_max_size = 0x200000;
        g_sockets = R_SUCCEEDED(socketInitialize(&config)) || R_SUCCEEDED(socketInitializeDefault());
    }
    return g_sockets;
}

/// A connection that is plain or, for https, the system's own TLS over the same socket.
struct Line {
    int sock{-1};
    bool tls{};
    SslContext context{};
    SslConnection connection{};
    bool context_open{}, connection_open{};

    bool Send(const char* data, std::size_t size) {
        while (size != 0) {
            u32 done = 0;
            if (tls) {
                if (R_FAILED(sslConnectionWrite(&connection, data, static_cast<u32>(size), &done)) || done == 0) {
                    return false;
                }
            } else {
                const ssize_t n = send(sock, data, size, 0);
                if (n <= 0) {
                    return false;
                }
                done = static_cast<u32>(n);
            }
            data += done;
            size -= done;
        }
        return true;
    }

    /// Bytes read; 0 at the end; -1 on an error.
    int Receive(char* to, std::size_t size) {
        if (tls) {
            u32 done = 0;
            return R_FAILED(sslConnectionRead(&connection, to, static_cast<u32>(size), &done)) ? -1 : static_cast<int>(done);
        }
        return static_cast<int>(recv(sock, to, size, 0));
    }

    void Close() {
        if (connection_open) {
            sslConnectionClose(&connection); // (the socket is the connection's from when it was given)
            sock = -1;
        }
        if (context_open) {
            sslContextClose(&context);
        }
        if (sock >= 0) {
            close(sock);
        }
        sock = -1;
        connection_open = context_open = false;
    }
};

bool Open(Line& line, const std::string& host, bool tls, std::string& error) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    if (getaddrinfo(host.c_str(), tls ? "443" : "80", &hints, &found) != 0 || !found) {
        error = "could not resolve host";
        return false;
    }
    line.sock = socket(found->ai_family, found->ai_socktype, found->ai_protocol);
    const bool connected = line.sock >= 0 && connect(line.sock, found->ai_addr, found->ai_addrlen) == 0;
    freeaddrinfo(found);
    if (!connected) {
        error = "connection failed";
        line.Close();
        return false;
    }
    if (!tls) {
        return true;
    }
    static bool ssl_ready = false;
    if (!ssl_ready) {
        ssl_ready = R_SUCCEEDED(sslInitialize(3));
    }
    int taken = -1;
    if (!ssl_ready || R_FAILED(sslCreateContext(&line.context, SslVersion_Auto))) {
        error = "TLS setup failed";
        line.Close();
        return false;
    }
    line.context_open = true;
    if (R_FAILED(sslContextCreateConnection(&line.context, &line.connection))) {
        error = "TLS setup failed";
        line.Close();
        return false;
    }
    line.connection_open = true;
    if (R_FAILED(sslConnectionSetSocketDescriptor(&line.connection, line.sock, &taken)) ||
        R_FAILED(sslConnectionSetHostName(&line.connection, host.c_str(), static_cast<u32>(host.size()))) ||
        R_FAILED(sslConnectionDoHandshake(&line.connection, nullptr, nullptr, nullptr, 0))) {
        error = "TLS handshake failed";
        line.Close();
        return false;
    }
    line.tls = true;
    return true;
}

/// One GET. 1: the body is in the file; 0: the site says no (404 and the like); -1: an error.
/// `moved` is where the site sends us instead, when it does.
int Get(const std::string& url, const std::string& to_file, std::string& moved, std::string& error, const std::string& headers = {}) {
    const bool tls = url.rfind("https://", 0) == 0;
    const std::size_t start = url.find("://");
    if (start == std::string::npos) {
        return -1;
    }
    const std::size_t slash = url.find('/', start + 3);
    const std::string host = url.substr(start + 3, slash == std::string::npos ? slash : slash - start - 3);
    const std::string path = slash == std::string::npos ? "/" : url.substr(slash);
    Line line;
    if (!Open(line, host, tls, error)) {
        return -1;
    }
    const std::string request =
        "GET " + path + " HTTP/1.0\r\nHost: " + host + "\r\nUser-Agent: covers/1.0\r\n" + headers + "Connection: close\r\n\r\n";
    if (!line.Send(request.data(), request.size())) {
        error = "failed to send HTTP request";
        line.Close();
        return -1;
    }
    std::string head;
    std::FILE* out = nullptr;
    std::size_t body = 0;
    int status = 0, result = -1;
    char block[0x4000];
    for (;;) {
        const int n = line.Receive(block, sizeof block);
        if (n < 0) {
            error = "connection closed unexpectedly";
            break;
        }
        if (n == 0) {
            result = out ? 1 : (status >= 300 && status < 500 ? 0 : -1);
            break;
        }
        const char* data = block;
        std::size_t size = static_cast<std::size_t>(n);
        if (!out && status == 0) {
            head.append(data, size);
            const std::size_t end = head.find("\r\n\r\n");
            if (end == std::string::npos) {
                if (head.size() > 0x4000) {
                    error = "invalid HTTP response";
                    break;
                }
                continue;
            }
            std::sscanf(head.c_str(), "HTTP/%*s %d", &status);
            if (status >= 300 && status < 400) {
                std::size_t at = head.find("\r\nLocation: ");
                if (at == std::string::npos) {
                    at = head.find("\r\nlocation: ");
                }
                if (at != std::string::npos) {
                    moved = head.substr(at + 12, head.find("\r\n", at + 12) - at - 12);
                }
            }
            if (status != 200) {
                result = status >= 300 && status < 500 ? 0 : -1;
                if (result < 0) {
                    error = "HTTP " + std::to_string(status);
                }
                break;
            }
            out = std::fopen((to_file + ".part").c_str(), "wb");
            if (!out) {
                error = "could not write to SD card";
                break;
            }
            const std::string rest = head.substr(end + 4);
            std::fwrite(rest.data(), 1, rest.size(), out);
            body += rest.size();
            continue;
        }
        if (out) {
            std::fwrite(data, 1, size, out);
            body += size;
        }
    }
    line.Close();
    if (out) {
        std::fclose(out);
        // (a picture is thousands of bytes: less is a page that says there is none; an answer to a question can be short)
        if (result == 1 && (body > 2000 || (!headers.empty() && body > 0))) {
            std::remove(to_file.c_str());
            std::rename((to_file + ".part").c_str(), to_file.c_str());
        } else {
            std::remove((to_file + ".part").c_str());
            result = result == 1 ? 0 : result;
        }
    }
    return result;
}

} // namespace

Flow::HostInfo QueryHost() {
    Flow::HostInfo info;
    info.available = true;
    u64 value = 0;
    if (R_SUCCEEDED(svcGetInfo(&value, InfoType_ProgramId, CUR_PROCESS_HANDLE, 0))) {
        info.program_id = value;
    }
    if (R_SUCCEEDED(svcGetInfo(&value, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0))) {
        info.total_memory = value;
    }
    if (R_SUCCEEDED(svcGetInfo(&value, InfoType_SystemResourceSizeTotal, CUR_PROCESS_HANDLE, 0))) {
        info.sysres_memory = value;
        info.has_sysres = true;
    }
    if (R_SUCCEEDED(svcGetInfo(&value, 31u, CUR_PROCESS_HANDLE, 0))) {
        info.remote_gpu_memory = value;
        info.has_remote_gpu = true;
    }
    const AppletType type = appletGetAppletType();
    info.is_applet = (type == AppletType_LibraryApplet || type == AppletType_SystemApplet || type == AppletType_OverlayApplet);
    return info;
}

bool HasNetwork() {
    static bool nifm_ready = false;
    if (!nifm_ready) {
        nifm_ready = R_SUCCEEDED(nifmInitialize(NifmServiceType_User));
    }
    NifmInternetConnectionType type{};
    u32 strength = 0;
    NifmInternetConnectionStatus status{};
    return nifm_ready && R_SUCCEEDED(nifmGetInternetConnectionStatus(&type, &strength, &status)) &&
           status == NifmInternetConnectionStatus_Connected && Sockets();
}

bool Download(const std::string& url, const std::string& to_file, std::string& error) {
    if (!Sockets()) {
        error = "no network";
        return false;
    }
    std::string at = url;
    for (int hop = 0; hop < 4; ++hop) {
        std::string moved;
        int result = Get(at, to_file, moved, error);
        if (result < 0 && at.rfind("https://", 0) == 0) {
            // (a console that can't make the secure connection may still be let have the picture plainly)
            error.clear();
            result = Get("http://" + at.substr(8), to_file, moved, error);
        }
        if (result == 1) {
            return true;
        }
        if (moved.empty() || moved.find("://") == std::string::npos) {
            return false;
        }
        at = moved;
    }
    return false;
}

bool Download(const std::string& url, const std::string& to_file, std::string& error, const std::string& headers) {
    if (!Sockets()) {
        error = "no network";
        return false;
    }
    std::string at = url;
    for (int hop = 0; hop < 4; ++hop) {
        std::string moved;
        if (Get(at, to_file, moved, error, headers) == 1) {
            return true;
        }
        // (sent on only to the same site, over a secure connection: what goes with it, a key, is that site's alone)
        const std::size_t end = at.find('/', 8);
        const std::string site = at.substr(0, end == std::string::npos ? at.size() : end) + "/";
        if (moved.rfind(site, 0) != 0 || site.rfind("https://", 0) != 0) {
            return false;
        }
        at = moved;
    }
    return false;
}

bool StartNetwork() {
    return Sockets();
}

void StopNetwork() {
    if (g_sockets) {
        socketExit();
        g_sockets = false;
    }
}

std::string Address() {
    if (!Sockets()) {
        return {};
    }
    in_addr address{};
    address.s_addr = gethostid();
    if (address.s_addr == 0 || address.s_addr == htonl(INADDR_LOOPBACK)) {
        return {};
    }
    return inet_ntoa(address);
}

void KeepAwake(bool on) {
    appletSetAutoSleepDisabled(on);
}

LayeredSupport LayeredFs() {
    LfsSupport s;
    lfs_support(&s);
    LayeredSupport out;
    out.answered = s.answered != 0;
    out.usable = s.usable != 0;
    out.protocol = s.protocol;
    out.why = s.why;
    return out;
}

// ---- What a put back or a start is doing, on screen while it works (lfs_hooks): its title, the last line its log said, the files
// moved or copied so far, at most 30 frames a second. Off in the settings, or before the renderer is up: nothing drawn.
static Flow::App* g_progress_app;
static SwitchFrontend::Ui::Canvas* g_progress_canvas;
static Framebuffer* g_progress_fb;
static std::string g_progress_title, g_progress_line;
static int g_progress_files;
static u64 g_progress_start, g_progress_last;
static bool g_progress_on;
static void ProgressDraw(bool force);
static void ProgressSaid(const char* line) {
    g_progress_line = line;
    while (!g_progress_line.empty() && (g_progress_line.back() == '\n' || g_progress_line.back() == '\r')) {
        g_progress_line.pop_back();
    }
    ProgressDraw(false);
}
static void ProgressCopied(const char*) {
    ++g_progress_files;
    ProgressDraw(false);
}
static void ProgressBegin(const char* title) {
    if (!g_progress_app || !g_progress_canvas || !g_progress_app->ProgressScreens()) {
        return;
    }
    g_progress_on = true;
    g_progress_title = title;
    g_progress_line.clear();
    g_progress_files = 0;
    g_progress_start = armTicksToNs(armGetSystemTick()) / 1000000;
    g_progress_last = 0;
    lfs_hooks(ProgressSaid, ProgressCopied);
    ProgressDraw(true);
}
static void ProgressEnd() {
    lfs_hooks(nullptr, nullptr);
    g_progress_on = false;
}

bool PutBackLayered(std::string& message) {
    char msg[600];
    ProgressBegin("Restoring previous session...");
    const bool ok = lfs_put_back(msg, sizeof msg) == 0;
    ProgressEnd();
    message = msg;
    return ok;
}
bool LayeredStuck(std::string& where, std::string& list, int& only) {
    LfsStuck st;
    if (!lfs_stuck(&st)) {
        return false;
    }
    where = st.at;
    list = st.list;
    only = st.only;
    return true;
}
bool ClearLayeredStuck(std::string& message) {
    char msg[600];
    ProgressBegin("Deleting leftover files...");
    const bool ok = lfs_stuck_clear(msg, sizeof msg) == 0;
    ProgressEnd();
    message = msg;
    return ok;
}

static LfsGame GameOf(const LayeredStart& start) {
    LfsGame g{};
    g.home = start.home.c_str();
    g.data = start.data.c_str();
    g.saves = start.saves.c_str();
    g.mods = start.mods.empty() ? nullptr : start.mods.c_str();
    g.name = start.name.c_str();
    g.title = start.title;
    g.kind = start.kind;
    g.aspace = start.aspace;
    g.save = start.save;
    g.journal = start.journal;
    g.mode = start.mode;
    g.chosen = start.chosen;
    g.self = start.self ? 1 : 0;
    g.warned = start.warned ? 1 : 0;
    g.bits_ok = start.bits_ok ? 1 : 0;
    g.whole = start.whole ? 1 : 0;
    g.self_saves = start.self_saves.empty() ? nullptr : start.self_saves.c_str();
    g.card_save = start.card_save;
    g.ngc = start.ngc ? 1 : 0;
    g.standin = start.standin ? 1 : 0;
    g.sdsaves = start.sdsaves ? 1 : 0;
    g.noaoc = start.noaoc ? 1 : 0;
    g.svc_ok = start.svc_ok ? 1 : 0;
    g.gpu_mb = start.gpu_mb;
    g.installed = start.installed ? 1 : 0;
    g.overlay = start.overlay ? 1 : 0;
    g.ovl_counter = start.ovl_counter ? 1 : 0;
    g.ovl_limit = start.ovl_limit;
    g.ovl_boost = start.ovl_boost ? 1 : 0;
    g.ovl_keys = start.ovl_keys.empty() ? nullptr : start.ovl_keys.c_str();
    g.console_mode = start.console_mode;
    return g;
}

// (a game on a USB drive or a PC: its code copied from there into its folder on the card when it isn't there yet, and the
// drive or the PC let go before the start, as HEN opens it itself for the game's RomFS. -1 with `message` when that can't be
// done)
static int UsbReady(const LayeredStart& start, std::string& message) {
    const bool pc = !start.net_host.empty();
    const std::string where = pc ? "the PC" : "the USB drive";
    if (pc ? !HenReadsNet() : !HenReadsUsb()) {
        message = pc ? "This game is on a PC, and the kaiHEN on the card can't read a game's files from one: that needs the "
                       "nx2 fork's kaiHEN files, both of them (kaihen/bin/hen/main and kaihen/bin/ro/main, in the zip with "
                       "this release), and a restart of the console. Nothing was moved."
                     : "This game is on a USB drive, and the kaiHEN on the card can't read a game's files from one: that needs the "
                       "nx2 fork's kaiHEN files, both of them (kaihen/bin/hen/main and kaihen/bin/ro/main, in the zip with "
                       "this release), and a restart of the console. Nothing was moved.";
        return -1;
    }
    std::string home = start.home;
    if (home.rfind("sdmc:", 0) == 0) {
        home.erase(0, 5);  // (a path of the card)
    }
    if (!Flow::Exists(home + "/exefs/main") && start.usb_code.empty()) {
        message = "The game's code isn't on " + where + " (exefs/ beside its romfs.bin) or in " + home + "/exefs. Nothing was moved.";
        return -1;
    }
    if (!Flow::Exists(home + "/exefs/main")) {
        std::string why;
        if (pc ? !PcOpen(start.net_host, why) : !UsbOpen(why)) {
            message = "The game's code is on " + where + ", which can't be read now: " + why + ". Nothing was moved.";
            return -1;
        }
        ProgressBegin(pc ? "Copying the game's code from the PC" : "Copying the game's code from the USB drive");
        Flow::MakeFolders(home + "/exefs.usb");
        bool ok = true;
        for (const UsbEntry& e : pc ? PcList(start.usb_code) : UsbList(start.usb_code)) {
            if (!e.folder && ok) {
                ok = pc ? PcCopy(start.usb_code + "/" + e.name, home + "/exefs.usb/" + e.name, why)
                        : UsbCopy(start.usb_code + "/" + e.name, home + "/exefs.usb/" + e.name, why);
            }
        }
        ProgressEnd();
        Flow::RemoveFolder(home + "/exefs");  // (what a scan copied: main.npdm alone)
        if (!ok || !Flow::Exists(home + "/exefs.usb/main") ||
            std::rename(Flow::OnCard(home + "/exefs.usb").c_str(), Flow::OnCard(home + "/exefs").c_str()) != 0) {
            message = "The game's code couldn't be copied from " + where + ": " + (why.empty() ? "its exefs/ has no main" : why) +
                      ". Nothing was moved.";
            return -1;
        }
    }
    if (pc) {
        PcClose();
    } else {
        UsbClose();
    }
    return 0;
}

int StartLayered(const LayeredStart& start, std::string& message) {
    if (!start.usb_image.empty() && UsbReady(start, message) != 0) {
        return -1;
    }
    const LfsGame g = GameOf(start);
    static char msg[1400];
    lfs_usb_image = start.usb_image.empty() ? nullptr : start.usb_image.c_str();
    lfs_net_host = start.usb_image.empty() || start.net_host.empty() ? nullptr : start.net_host.c_str();
    lfs_usb_urb = 0x1000, lfs_usb_urbs = 4;
    Platform::UsbReadForm(lfs_usb_urb, lfs_usb_urbs);
    ProgressBegin("Starting game...");
    const int rc = lfs_launch(&g, msg, sizeof msg);
    ProgressEnd();
    lfs_usb_image = nullptr;
    lfs_net_host = nullptr;
    message = msg;
    return rc;
}

LayeredPreview PreviewLayered(const LayeredStart& start) {
    const LfsGame g = GameOf(start);
    static LfsPreview p;
    LayeredPreview out;
    out.ok = lfs_preview(&g, &p) == 0;
    out.donor = p.donor;
    out.name = p.name;
    out.self = p.self != 0;
    out.random = p.random != 0;
    out.card_out = p.card_out != 0;
    out.bits_unknown = p.bits_unknown != 0;
    out.bits = p.bits;
    out.services = p.services;
    out.standin_old = p.standin_old;
    out.small = p.small;
    out.note = p.note;
    out.save = p.save, out.journal = p.journal, out.need = p.need, out.need_journal = p.need_journal;
    out.why = p.why;
    return out;
}

LeftGame LeftInPlace() {
    LfsLeft left;
    LeftGame out;
    out.found = lfs_left(&left) != 0;
    out.folder = left.folder, out.title = left.title;
    out.home = left.home;
    if (out.home.rfind("sdmc:", 0) == 0) {
        out.home.erase(0, 5);  // (a path of the card)
    }
    return out;
}
bool LeftFits(const std::string& card_path) {
    return lfs_left_fits(("sdmc:" + card_path).c_str()) != 0;
}
bool PutLeftBack(const std::string& card_path, std::string& message) {
    static char msg[900];
    ProgressBegin("Restoring game files...");
    const bool ok = lfs_left_back(("sdmc:" + card_path).c_str(), msg, sizeof msg) == 0;
    ProgressEnd();
    message = msg;
    return ok;
}
int LastFault(std::int64_t from, std::int64_t to, std::string& said) {
    said.clear();
#if defined(__SWITCH2__) && !defined(NX2FLOW_SWITCH1)
    // (as the game loader's erpt.c asks it, at a game's next start: the reports' list, newest first, and of those written in
    // the time asked, the first one's error code, the first thing in a report. Nothing else of a report is read)
    Service r, mgr;
    if (R_FAILED(smGetService(&r, "erpt:r"))) {
        return -1;
    }
    if (R_FAILED(serviceDispatch(&r, 1, .out_num_objects = 1, .out_objects = &mgr))) {
        serviceClose(&r);
        return -1;
    }
    static u8 list[0x15E8];
    int found = -1;
    const u32 type = 2;
    if (R_SUCCEEDED(serviceDispatchIn(&mgr, 0, type, .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out},
                                      .buffers = {{list, sizeof list}}))) {
        found = 0;
        u32 count = 0;
        std::memcpy(&count, list, 4);
        for (u32 k = 0; k < count && k < 12 && said.empty(); k++) {
            s64 when = 0;
            std::memcpy(&when, list + 8 + k * 0x70 + 0x40, 8);
            if (from && when < from - 5) {
                break;
            }
            if (to && when > to + 90) {
                continue;
            }
            Service rep;
            if (R_FAILED(serviceDispatch(&r, 0, .out_num_objects = 1, .out_objects = &rep))) {
                break;
            }
            struct {
                u8 id[20];
            } in;
            std::memcpy(in.id, list + 8 + k * 0x70 + 4, 20);
            static u8 head[0x400];
            u32 got = 0;
            if (R_SUCCEEDED(serviceDispatchIn(&rep, 0, in)) &&
                R_SUCCEEDED(serviceDispatchOut(&rep, 1, got, .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out},
                                               .buffers = {{head, sizeof head}}))) {
                for (u32 at = 0; at + 24 < got && at + 24 < sizeof head; at++) {
                    if (std::memcmp(head + at, "ErrorCode", 9) || (head[at + 9] & 0xE0) != 0xA0) {
                        continue;
                    }
                    const u32 len = head[at + 9] & 31;
                    const std::string code(reinterpret_cast<const char*>(head + at + 10), std::min<u32>(len, 31));
                    if (code.rfind("2168-", 0) != 0) {
                        break;
                    }
                    const char* what = code == "2168-0000"   ? "an instruction the processor doesn't know"
                                       : code == "2168-0001" ? "a jump to a place with no code (instruction abort)"
                                       : code == "2168-0002" ? "memory read or written where there is none (data abort)"
                                       : code == "2168-0003" ? "a misaligned access"
                                       : code == "2168-0006" ? "the program ended itself (a break)"
                                       : code == "2168-0008" ? "a system call the kernel didn't allow"
                                                             : "a fault";
                    said = "error " + code + ": " + what;
                    found = 1;
                    break;
                }
            }
            serviceDispatch(&rep, 4);  // (the report closed, as erpt.c does)
            serviceClose(&rep);
        }
    }
    serviceClose(&mgr);
    serviceClose(&r);
    return found;
#else
    (void)from, (void)to;
    return -1;
#endif
}
bool EnlargeSave(std::string& message) {
    static char msg[700];
    const bool ok = lfs_enlarge(msg, sizeof msg) == 0;
    message = msg;
    return ok;
}

std::vector<std::pair<std::string, std::string>> Users() {
    std::vector<std::pair<std::string, std::string>> out;
    if (R_FAILED(accountInitialize(AccountServiceType_Application))) {
        return out;
    }
    AccountUid uids[ACC_USER_LIST_SIZE];
    s32 n = 0;
    if (R_SUCCEEDED(accountListAllUsers(uids, ACC_USER_LIST_SIZE, &n))) {
        for (s32 k = 0; k < n; ++k) {
            char id[40];
            std::snprintf(id, sizeof id, "%016llx%016llx", static_cast<unsigned long long>(uids[k].uid[1]),
                          static_cast<unsigned long long>(uids[k].uid[0]));
            std::string name = id;
            AccountProfile profile;
            if (R_SUCCEEDED(accountGetProfile(&profile, uids[k]))) {
                AccountProfileBase base{};
                if (R_SUCCEEDED(accountProfileGet(&profile, nullptr, &base))) {
                    name = base.nickname;
                }
                accountProfileClose(&profile);
            }
            out.emplace_back(id, name);
        }
    }
    accountExit();
    return out;
}

namespace {
std::string IconCachePath(std::uint64_t id) {
    char name[24];
    std::snprintf(name, sizeof name, "%016llx", static_cast<unsigned long long>(id));
    return std::string{Flow::kCache} + "/" + name + ".jpg";
}
int WantsIcon(void*, uint64_t id) {
    return Flow::Exists(IconCachePath(id)) ? 0 : 1;
}
void EachInstalled(void* ctx, uint64_t id, int kind, int where, const uint8_t* nacp, const uint8_t* icon, size_t icon_size) {
    InstalledTitle t;
    t.id = id, t.kind = kind, t.where = where;
    if (nacp) {
        Nup::FromNacp(std::vector<std::uint8_t>(nacp, nacp + 0x4000), t.title, t.publisher, t.version);
    }
    // (a JPEG: kept where a game folder's icon is kept, so the shelf draws it the same way)
    if (icon && icon_size > 3 && icon[0] == 0xFF && icon[1] == 0xD8) {
        Flow::MakeFolders(Flow::kCache);
        const std::string path = Flow::OnCard(IconCachePath(id));
        if (FILE* f = std::fopen(path.c_str(), "wb")) {
            const bool ok = std::fwrite(icon, 1, icon_size, f) == icon_size;
            if (std::fclose(f) != 0 || !ok) {
                std::remove(path.c_str());
            }
        }
    }
    static_cast<std::vector<InstalledTitle>*>(ctx)->push_back(std::move(t));
}
} // namespace

std::vector<InstalledTitle> InstalledTitles() {
    std::vector<InstalledTitle> out;
    lfs_installed(EachInstalled, WantsIcon, &out);
    return out;
}

int ConsoleSaves(std::uint64_t title) {
    return lfs_console_saves(title);
}

int CopyConsoleSaves(std::uint64_t title, const std::string& card_folder, std::string& message) {
    char msg[400] = {0};
    const int n = lfs_copy_saves(title, Flow::OnCard(card_folder).c_str(), msg, sizeof msg);
    message = msg;
    return n;
}

std::vector<std::pair<std::uint64_t, std::string>> DonorTitles(int kind, int aspace, std::uint64_t game, bool self) {
    static uint64_t ids[256];
    static char names[256][80];
    std::vector<std::pair<std::uint64_t, std::string>> out;
    const int n = lfs_titles(kind, aspace, game, self ? 1 : 0, ids, names, 256);
    for (int k = 0; k < n; ++k) {
        out.emplace_back(ids[k], names[k]);
    }
    return out;
}

int Battery() {
    static bool started = R_SUCCEEDED(psmInitialize());
    u32 pct = 0;
    if (!started || R_FAILED(psmGetBatteryChargePercentage(&pct))) {
        return -1;
    }
    return static_cast<int>(pct);
}

bool AskText(const std::string& what_for, const std::string& initial, std::string& out) {
    SwkbdConfig keyboard;
    if (R_FAILED(swkbdCreate(&keyboard, 0))) {
        return false;
    }
    swkbdConfigMakePresetDefault(&keyboard);
    swkbdConfigSetHeaderText(&keyboard, what_for.c_str());
    swkbdConfigSetGuideText(&keyboard, what_for.c_str());
    swkbdConfigSetInitialText(&keyboard, initial.c_str());
    swkbdConfigSetStringLenMax(&keyboard, 32);
    char text[200] = {};
    const Result result = swkbdShow(&keyboard, text, sizeof text);
    swkbdClose(&keyboard);
    if (R_FAILED(result) || text[0] == 0) {
        return false;
    }
    out = text;
    return true;
}

} // namespace Platform

// ---------------------------------------------------------------------------------------------

namespace {

using namespace SwitchFrontend::Ui;

/// A direction held repeats: after a pause, then steadily.
struct Repeat {
    float held{};
    float next{};

    bool Step(bool down, bool is_held, float dt) {
        if (down) {
            held = 0.0f;
            next = 0.38f;
            return true;
        }
        if (!is_held) {
            held = 0.0f;
            return false;
        }
        held += dt;
        if (held >= next) {
            next += 0.09f;
            return true;
        }
        return false;
    }
};

/// A Joy-Con 2 slid on a table as a mouse, read through libounce's PadPointer (hid's Nmouse).
/// PadPointer tells which Joy-Con the pointer follows, where it is and what moved, but not whether the Joy-Con lies on a
/// table: its `engaged` is in the header only. padPointerUpdate never writes it (read in libounce.a's code, 2026-12-15:
/// it sets active, side, x, y, the movement, the wheel and the buttons), so it stays false, and the menu, which waited for
/// it, never had a pointer. Here a Joy-Con is on a table once its sensor has moved the pointer a little, until it has
/// rested as long as the menu shows a pointer that rests (8 s, app.cpp), or the pointer leaves it for the other Joy-Con.
struct Mouse {
    static constexpr int kWake = 6;          // (pixels moved, in a quarter of a second, that wake it: not the sensor's twitch)
    static constexpr float kRest = 8.0f;     // (seconds still, no button held, after which it is a controller again)
    bool ready{};
    Result rc{};
    PadPointer p{};
    bool on_table{};
    int travel{};
    float quiet{}, still{};
    // (where it points: the service's own place, once it is seen to move; till then the movement summed here)
    bool service_moves{};
    int last_x{-1}, last_y{-1};
    int x{kPanelW / 2}, y{kPanelH / 2};
    // (the wheel, the Joy-Con's stick: a step, then steps while it is held, as the pad's directions repeat)
    bool wheel_held{};
    float wheel_wait{};
    char note[64] = "mouse: -";

    void Start() {
        rc = padPointerInitialize(&p, kPanelW, kPanelH);
        ready = R_SUCCEEDED(rc);
        if (!ready) {
            std::snprintf(note, sizeof note, "mouse: unavailable (%x)", rc);
        }
    }
    void Stop() {
        if (ready) {
            padPointerExit(&p);
        }
        ready = false;
    }

    /// After padUpdate. On a table: the pointer in `in`, its clicks and wheel; the shoulder buttons of that Joy-Con are its
    /// clicks and its stick the wheel, so they are taken out of the pad's (`drop`: the buttons the pad is to lose).
    void Update(PadState& pad, float dt, Flow::Input& in, u64& drop) {
        if (!ready) {
            return;
        }
        padPointerUpdate(&p, &pad);
        if (!p.active) {
            on_table = false;
            travel = 0;
            std::snprintf(note, sizeof note, "mouse: no Joy-Con 2");
            return;
        }
        if (p.x != last_x || p.y != last_y) {
            service_moves = service_moves || last_x >= 0;
            last_x = p.x, last_y = p.y;
        }
        const int moved = std::abs(p.delta_x) + std::abs(p.delta_y);
        if (moved > 0) {
            travel += moved;
            quiet = 0.0f;
            still = 0.0f;
        } else {
            quiet += dt;
            still += dt;
            if (quiet > 0.25f) {
                travel = 0;
            }
        }
        if (service_moves) {
            x = p.x, y = p.y;
        } else {
            x = std::clamp(x + p.delta_x, 0, kPanelW - 1);
            y = std::clamp(y + p.delta_y, 0, kPanelH - 1);
        }
        const u32 held = padPointerGetButtons(&p), down = padPointerGetButtonsDown(&p);
        if (!on_table && travel >= kWake) {
            on_table = true;
        }
        if (on_table && held) {
            still = 0.0f; // (a button held down: not resting)
        }
        if (on_table && still > kRest) {
            on_table = false;
        }
        const char* side = p.side == PadPointerSide_Left ? "L" : p.side == PadPointerSide_Right ? "R" : "?";
        std::snprintf(note, sizeof note, "mouse: %s %s %d,%d%s", side, on_table ? "on table" : "in hand", x, y,
                      service_moves ? "" : " (own)");
        if (!on_table) {
            wheel_held = false;
            return;
        }
        in.pointer = true;
        in.px = x, in.py = y;
        in.click = down & HidMouseButton_Left;
        in.right_click = down & HidMouseButton_Right;
        if (p.wheel_delta_y != 0) {
            wheel_wait -= dt;
            if (!wheel_held || wheel_wait <= 0.0f) {
                in.wheel = p.wheel_delta_y > 0 ? 1 : -1;
                wheel_wait = wheel_held ? 0.12f : 0.38f;
            }
            wheel_held = true;
        } else {
            wheel_held = false;
        }
#ifndef __SWITCH2__
        if (p.side == PadPointerSide_None) {
            // (a mouse of its own, as a Switch 1's USB one: the pad keeps all its buttons)
        } else
#endif
        if (p.side == PadPointerSide_Left) {
            in.l = in.zl = false;
            drop |= HidNpadButton_StickLUp | HidNpadButton_StickLDown | HidNpadButton_StickLLeft | HidNpadButton_StickLRight;
        } else {
            in.r = in.zr = false;
            drop |= HidNpadButton_StickRUp | HidNpadButton_StickRDown | HidNpadButton_StickRLeft | HidNpadButton_StickRRight;
        }
    }
};

// The GPU draws the menu when it started (gpu.h); else the canvas is copied to a framebuffer, as it always was.
bool g_use_gpu;

void PresentSoftware(Framebuffer& fb, Canvas& canvas) {
    u32 pitch = 0;
    auto* base = static_cast<u8*>(framebufferBegin(&fb, &pitch));
    const int stride = static_cast<int>(pitch / sizeof(u32));
    auto* dst = reinterpret_cast<u32*>(base);
    const u32* src = canvas.Data();
    for (int y = 0; y < canvas.Height(); ++y) {
        std::memcpy(dst + y * stride, src + y * canvas.Width(), static_cast<std::size_t>(canvas.Width()) * 4);
    }
    framebufferEnd(&fb);
}

/// A frame begins: with the GPU, the screen is cleared and the canvas is a see-through layer over it.
void BeginFrame(Canvas& canvas) {
    if (g_use_gpu) {
        Gpu::BeginFrame();
        canvas.Clear(0);
    }
}

void Present(Framebuffer& fb, Canvas& canvas) {
    if (g_use_gpu) {
        Gpu::EndFrame(canvas);
    } else {
        PresentSoftware(fb, canvas);
    }
}


/// A sentence on an otherwise empty screen, until a button: for what can't go on.
void Say(Framebuffer& fb, Canvas& canvas, PadState& pad, const std::string& text) {
    Font font;
    font.InitLibrary();
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) != 0) {
            break;
        }
        BeginFrame(canvas);
        canvas.Clear(kColBg);
        int y = canvas.Height() / 2 - 20;
        for (const std::string& line : WrapLines(font, text, 22, canvas.Width() - 200)) {
            font.Draw(canvas, (canvas.Width() - font.Measure(line, 22)) / 2, y, line, 22, kColText);
            y += 30;
        }
        const char* hint = "Press any button";
        font.Draw(canvas, (canvas.Width() - font.Measure(hint, 17)) / 2, y + 24, hint, 17, kColTextDim);
        Present(fb, canvas);
    }
}

} // namespace

namespace Platform {
static void ProgressDraw(bool force) {
    if (!g_progress_on) {
        return;
    }
    const u64 now = armTicksToNs(armGetSystemTick()) / 1000000;
    if (!force && now - g_progress_last < 33) {
        return;
    }
    g_progress_last = now;
    appletMainLoop(); // (the system's messages answered; the work goes on either way)
    BeginFrame(*g_progress_canvas);
    g_progress_app->DrawProgress(*g_progress_canvas, g_progress_title, g_progress_line, g_progress_files,
                                 static_cast<float>(now - g_progress_start) / 1000.0f);
    Present(*g_progress_fb, *g_progress_canvas);
}
} // namespace Platform

namespace {
Framebuffer* g_fb;
} // namespace

// (as nx2-layered's programs end once the system is asked to start the title: at once, not back to the homebrew loader, which
// would start its menu again under a title that is about to be closed)
void Platform::EndNow() {
    Sound::Stop();
    Transfer::Stop();
    if (g_use_gpu) {
        Gpu::Stop();
    } else if (g_fb) {
        framebufferClose(g_fb);
    }
    svcExitProcess();
    __builtin_unreachable();
}

namespace {
// (written before the GPU is started, and deleted once it has shown a second of frames: still there at the next start, the
// GPU stopped the menu (a hang, a crash) and the file is renamed to the second, after which "Automatic" draws in software)
constexpr const char* kGpuStarting = "sdmc:/nx2-flow/.gpu-starting";
constexpr const char* kGpuFailed = "sdmc:/nx2-flow/.gpu-failed";

bool FileThere(const char* path) {
    if (FILE* f = std::fopen(path, "rb")) {
        std::fclose(f);
        return true;
    }
    return false;
}
} // namespace

int main(int argc, char** argv) {
    Flow::StandIn::ClearMark(); // (the way back here from a plugin's program is for one return only: standin.h)
    // (this menu's own path, as the homebrew loader gave it: the one to come back to)
    std::string self = argc > 0 && argv[0] ? argv[0] : "";
    if (self.rfind("sdmc:/", 0) != 0 || self.size() < 4 || self.compare(self.size() - 4, 4, ".nro") != 0) {
        self = Flow::OnCard(Flow::kMenuNro);
    }
    padConfigureInput(8, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeAny(&pad); // (any controller, as hbmenu: one that the console counts as player 2 or later too)

    Flow::SetCardRoot("sdmc:");
    auto canvas = std::make_unique<Canvas>();
    auto app = std::make_unique<Flow::App>();
    app->SetSelf(self);
    app->PreStart(); // (the settings: the renderer is one of them. Start, which may put back a start's work, once it can be shown)

    // The GPU, unless the settings say software, or "Automatic" and it failed before. Anything wrong: software, as before.
    const std::string choice = app->RendererSetting(); // "auto", "gpu" or "software"
    std::string not_gpu;
    if (FileThere(kGpuStarting)) {
        std::remove(kGpuFailed);
        std::rename(kGpuStarting, kGpuFailed);
    }
    if (choice == "software") {
        not_gpu.clear();
    } else if (choice != "gpu" && FileThere(kGpuFailed)) {
        not_gpu = "GPU failed on previous launch; select GPU to retry";
    } else {
        if (FILE* f = std::fopen(kGpuStarting, "wb")) {
            std::fclose(f);
        }
        std::string why;
        g_use_gpu = Gpu::Start(why);
        if (!g_use_gpu) {
            std::remove(kGpuStarting);
            not_gpu = why;
        }
    }
    Framebuffer fb;
    if (g_use_gpu) {
        canvas->layer = true;
        g_gpu_canvas = canvas.get();
    } else {
        framebufferCreate(&fb, nwindowGetDefault(), kPanelW, kPanelH, PIXEL_FORMAT_RGBA_8888, 2);
        framebufferMakeLinear(&fb);
        g_fb = &fb;
    }
    app->SetRenderer(g_use_gpu, not_gpu);
    Platform::g_progress_app = app.get();
    Platform::g_progress_canvas = canvas.get();
    Platform::g_progress_fb = &fb;
    app->Start();
    int gpu_frames = 0;
    float fps = 60.0f;

    // (the touch screen, when the system lets this program have it: libnx's own call ends the program when it doesn't)
    const bool touch_ready = [] {
        const u64 aruid = appletGetAppletResourceUserId();
        return R_SUCCEEDED(serviceDispatchIn(hidGetServiceSession(), 11, aruid, .in_send_pid = true)); // (ActivateTouchScreen)
    }();
    // (a Joy-Con 2 slid on a table: the menu's pointer)
    Mouse mouse;
    mouse.Start();

    Repeat up, down, left, right;
    u64 last = armGetSystemTick();
    while (appletMainLoop()) {
        const u64 now = armGetSystemTick();
        const float raw_dt = static_cast<float>(armTicksToNs(now - last)) / 1e9f;
        const float dt = std::min(0.1f, raw_dt);
        last = now;
        if (raw_dt > 0.0f) {
            fps += (1.0f / raw_dt - fps) * 0.05f;
        }
        app->SetFrameRate(fps);

        padUpdate(&pad);
        const u64 pressed = padGetButtonsDown(&pad), held = padGetButtons(&pad);
        Flow::Input in;
        in.a = pressed & HidNpadButton_A;
        in.b = pressed & HidNpadButton_B;
        in.x = pressed & HidNpadButton_X;
        in.y = pressed & HidNpadButton_Y;
        in.l = pressed & HidNpadButton_L;
        in.r = pressed & HidNpadButton_R;
        in.zl = pressed & HidNpadButton_ZL;
        in.zr = pressed & HidNpadButton_ZR;
        in.plus = pressed & HidNpadButton_Plus;
        in.minus = pressed & HidNpadButton_Minus;
        in.hold_a = held & HidNpadButton_A;
        in.lstick = pressed & HidNpadButton_StickL;
        in.rstick = pressed & HidNpadButton_StickR;
        HidTouchScreenState touch{};
        if (touch_ready && hidGetTouchScreenStates(&touch, 1) && touch.count > 0) {
            in.touch = true;
            in.tx = static_cast<int>(touch.touches[0].x);
            in.ty = static_cast<int>(touch.touches[0].y);
        }
        // (on a table, the Joy-Con's L/ZL or R/ZR are its clicks and its stick the wheel: not the pad's)
        u64 drop = 0;
        mouse.Update(pad, dt, in, drop);
        app->SetPointerNote(mouse.note);
        constexpr u64 kStickR = HidNpadButton_StickRUp | HidNpadButton_StickRDown | HidNpadButton_StickRLeft | HidNpadButton_StickRRight;
        if (!(drop & kStickR)) {
            // (the right stick's position: a game brought forward turns with it, and back as it is let go)
            const HidAnalogStickState rs = padGetStickPos(&pad, 1);
            const auto axis = [](s32 v) {
                const float f = std::clamp(static_cast<float>(v) / 32767.0f, -1.0f, 1.0f);
                return std::abs(f) < 0.12f ? 0.0f : (f - std::copysign(0.12f, f)) / 0.88f;
            };
            in.rsx = axis(rs.x);
            in.rsy = axis(rs.y);
        }
        if (app->TurnsByStick()) {
            drop |= kStickR; // (it turns the case there: it doesn't move the cursor)
        }
        const u64 dir_pressed = pressed & ~drop, dir_held = held & ~drop;
        in.up = up.Step(dir_pressed & HidNpadButton_AnyUp, dir_held & HidNpadButton_AnyUp, dt);
        in.down = down.Step(dir_pressed & HidNpadButton_AnyDown, dir_held & HidNpadButton_AnyDown, dt);
        in.left = left.Step(dir_pressed & HidNpadButton_AnyLeft, dir_held & HidNpadButton_AnyLeft, dt);
        in.right = right.Step(dir_pressed & HidNpadButton_AnyRight, dir_held & HidNpadButton_AnyRight, dt);

        const Flow::Request request = app->Update(in, dt);
        if (request.kind == Flow::Request::Kind::Exit) {
            break;
        }
        if (request.kind == Flow::Request::Kind::Homebrew) {
            // a homebrew program, as the homebrew menu starts one: its own path its first argument (a plugin's program: then
            // its game, in the arguments its plugin gives it, request.args)
            const std::string nro = Flow::OnCard(request.nup);
            const std::string args = "\"" + nro + "\"" + request.args;
            if (!envHasNextLoad() || R_FAILED(envSetNextLoad(nro.c_str(), args.c_str()))) {
                Say(fb, *canvas, pad, "This homebrew loader cannot chain-load another NRO (envSetNextLoad unavailable).");
                continue;
            }
            if (request.plugin) { // (a plugin's program: back here after it)
                Flow::StandIn::LeaveMark(self);
            }
            break;
        }
        if (request.kind == Flow::Request::Kind::Launch) {
            // The game loader, started next by the homebrew loader with the container to run,
            // this menu to come back to and, when the game's settings have one, the room the
            // loader is to keep (docs/layout.md). Each argument in quotes: a file's name has spaces.
            // A container cut in parts is named by its first part, or by the folder of parts that
            // have no name of their own: the loader finds the rest by the rules the menu listed
            // it by (loader/runtime/nupparts.h).
            const std::string loader = Flow::OnCard(Flow::kGameNro);
            // (a game on a USB drive or a PC: "usb:/..." or "net:/...", as it is; its other arguments in request.args)
            const bool remote = request.nup.rfind("usb:", 0) == 0 || request.nup.rfind("net:", 0) == 0;
            std::string args = "\"" + loader + "\" \"" + (remote ? request.nup : Flow::OnCard(request.nup)) + "\" \"menu=" +
                               Flow::OnCard(Flow::kMenuNro) + "\" \"by=" + Flow::kName + " " + Flow::kVersion + "\"" + request.args;
            if (!request.room.empty()) {
                args += " \"room=" + request.room + "\"";
            }
            if (!envHasNextLoad() || R_FAILED(envSetNextLoad(loader.c_str(), args.c_str()))) {
                Say(fb, *canvas, pad, "This homebrew loader cannot chain-load the game loader (envSetNextLoad unavailable).");
                continue;
            }
            break;
        }
        BeginFrame(*canvas);
        app->Draw(*canvas);
        Present(fb, *canvas);
        if (g_use_gpu && ++gpu_frames == 60) {
            std::remove(kGpuStarting); // (a second of frames: the GPU works here)
        }
        // While a file is moving the screen is redrawn a few times a second: this thread comes
        // before the ones that move it, so what it doesn't take is theirs.
        if (const float pause = app->FramePause(); pause > 0.0f) {
            svcSleepThread(static_cast<s64>(pause * 1e9f));
        }
    }
    app->Finish();
    Sound::Stop();
    Transfer::Stop();
    // The drive, the PC's connection and the sockets let go: the homebrew loader runs the next program in this same process, so
    // what is left open here stays taken. usb:hs gives one session only: the game loader couldn't open the drive (2026-12-14).
    Platform::UsbClose();
    Platform::PcClose();
    Covers::Stop(); // (its thread waited for: one still running when this program ends would run into its code taken away)
    Platform::StopNetwork();
    mouse.Stop();
    if (g_use_gpu) {
        std::remove(kGpuStarting); // (left before a second of frames: not the GPU's doing)
        Gpu::Stop();
    } else {
        framebufferClose(&fb);
    }
    return 0;
}
