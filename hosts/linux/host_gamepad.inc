// host_gamepad.inc: gamepads, from the kernel's event devices (/dev/input/event*), which the
// session may read when they are a joystick (udev's uaccess). Part of host.cpp, which #includes
// it (one translation unit).

#ifdef __linux__
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <glib-unix.h>
#include <linux/input.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>

// A pad: its device, its kind (src/elements/gamepad.esk's PadKind), the buttons sent last, and
// each axis with its range. `right` is the right stick's axes and `trigger` the triggers', left
// first (0: none, their buttons then).
struct Pad {
    int fd = -1, kind = 1;
    guint watch = 0;
    unsigned down = 0;
    bool swapped = false;
    int right[2] = {}, trigger[2] = {};
    std::map<int, input_absinfo> axes;
    std::set<int> held;
};
// By number, event7 as 8: 0 is no pad.
static std::map<int, Pad> pads;
static bool padsAwake;

template <size_t N>
static bool hasBit(const unsigned char (&bits)[N], int bit) { return bits[bit / 8] >> (bit % 8) & 1; }

// An axis from -1 to 1, or from 0 to 1 for a trigger.
static float padAxis(const Pad &pad, int code, bool trigger) {
    auto found = pad.axes.find(code);
    if (found == pad.axes.end() || found->second.maximum <= found->second.minimum) return 0;
    const input_absinfo &a = found->second;
    double at = (double)(a.value - a.minimum) / ((double)a.maximum - a.minimum);
    return (float)std::min(1.0, std::max(trigger ? 0.0 : -1.0, trigger ? at : at * 2 - 1));
}

// In PadButton's order, without the triggers (6 and 7), which are axes. The kernel names the
// buttons by position, but the drivers of Xbox pads give X and Y the names of each other's.
static unsigned padButtons(const Pad &pad) {
    const int codes[16] = {BTN_SOUTH, BTN_EAST, pad.swapped ? BTN_NORTH : BTN_WEST, pad.swapped ? BTN_WEST : BTN_NORTH, BTN_TL, BTN_TR, 0, 0,
        BTN_THUMBL, BTN_THUMBR, BTN_DPAD_UP, BTN_DPAD_DOWN, BTN_DPAD_LEFT, BTN_DPAD_RIGHT, BTN_START, BTN_SELECT};
    unsigned down = 0;
    for (int i = 0; i < 16; i++) if (codes[i] && pad.held.count(codes[i])) down |= 1u << i;
    float x = padAxis(pad, ABS_HAT0X, false), y = padAxis(pad, ABS_HAT0Y, false);
    if (y < -0.5f) down |= 1u << 10;
    if (y > 0.5f) down |= 1u << 11;
    if (x < -0.5f) down |= 1u << 12;
    if (x > 0.5f) down |= 1u << 13;
    return down;
}

// Everything the device says it holds now (just opened, in front again, or events were lost).
static bool readPad(Pad &pad) {
    unsigned char keys[KEY_MAX / 8 + 1] = {};
    if (ioctl(pad.fd, EVIOCGKEY(sizeof keys), keys) < 0) return false;
    pad.held.clear();
    for (int code = BTN_MISC; code <= KEY_MAX; code++) if (hasBit(keys, code)) pad.held.insert(code);
    for (auto &axis : pad.axes) ioctl(pad.fd, EVIOCGABS(axis.first), &axis.second);
    return true;
}

// `quiet`: what is held already is no press.
static void tellPad(int id, Pad &pad, bool quiet) {
    unsigned down = padButtons(pad), changed = down ^ pad.down;
    pad.down = down;
    if (quiet) return;
    for (int b = 0; b < 16; b++) if (changed >> b & 1) ui_dispatch_gamepad_button(id, b, down >> b & 1);
    float left = pad.trigger[0] ? padAxis(pad, pad.trigger[0], true) : pad.held.count(BTN_TL2) ? 1 : 0;
    float right = pad.trigger[1] ? padAxis(pad, pad.trigger[1], true) : pad.held.count(BTN_TR2) ? 1 : 0;
    ui_dispatch_gamepad_axes(id, padAxis(pad, ABS_X, false), padAxis(pad, ABS_Y, false), padAxis(pad, pad.right[0], false),
                             padAxis(pad, pad.right[1], false), left, right);
}

static void closePad(int id) {
    auto found = pads.find(id);
    if (found == pads.end()) return;
    if (found->second.watch) g_source_remove(found->second.watch);
    close(found->second.fd);
    pads.erase(found);
    ui_dispatch_gamepad(id, 0, 0);
}

static gboolean onPad(gint fd, GIOCondition, gpointer data) {
    int id = GPOINTER_TO_INT(data);
    auto found = pads.find(id);
    if (found == pads.end()) return G_SOURCE_REMOVE;
    Pad &pad = found->second;
    input_event events[64];
    ssize_t size;
    while ((size = read(fd, events, sizeof events)) > 0) {
        for (size_t i = 0; i < (size_t)size / sizeof events[0]; i++) {
            const input_event &e = events[i];
            if (e.type == EV_KEY) { if (e.value) pad.held.insert(e.code); else pad.held.erase(e.code); }
            else if (e.type == EV_ABS) { auto axis = pad.axes.find(e.code); if (axis != pad.axes.end()) axis->second.value = e.value; }
            else if (e.type == EV_SYN && e.code == SYN_DROPPED) readPad(pad);
            else if (e.type == EV_SYN && e.code == SYN_REPORT) tellPad(id, pad, !padsAwake);
        }
    }
    if (size < 0 && (errno == EAGAIN || errno == EINTR)) return G_SOURCE_CONTINUE;
    // Unplugged.
    pad.watch = 0;
    closePad(id);
    return G_SOURCE_REMOVE;
}

// Opens /dev/input/`name` if it is a gamepad the session may read, and is not open.
static void openPad(const char *name) {
    int number = 0;
    if (sscanf(name, "event%d", &number) != 1 || pads.count(number + 1)) return;
    int fd = open((std::string("/dev/input/") + name).c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return;
    unsigned char keys[KEY_MAX / 8 + 1] = {}, axes[ABS_MAX / 8 + 1] = {};
    input_id about = {};
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) < 0 || ioctl(fd, EVIOCGBIT(EV_ABS, sizeof axes), axes) < 0 ||
        ioctl(fd, EVIOCGID, &about) < 0 || !hasBit(keys, BTN_GAMEPAD)) { close(fd); return; }
    Pad &pad = pads[number + 1];
    pad.fd = fd;
    pad.kind = about.vendor == 0x045e ? 2 : about.vendor == 0x054c ? 3 : about.vendor == 0x057e ? 4 : 1;
    pad.swapped = pad.kind < 3;
    for (int code = 0; code <= ABS_MAX; code++) if (hasBit(axes, code)) pad.axes[code] = {};
    bool rx = hasBit(axes, ABS_RX);
    pad.right[0] = rx ? ABS_RX : ABS_Z;
    pad.right[1] = rx ? ABS_RY : ABS_RZ;
    pad.trigger[0] = rx && hasBit(axes, ABS_Z) ? ABS_Z : hasBit(axes, ABS_BRAKE) ? ABS_BRAKE : 0;
    pad.trigger[1] = rx && hasBit(axes, ABS_RZ) ? ABS_RZ : hasBit(axes, ABS_GAS) ? ABS_GAS : 0;
    readPad(pad);
    pad.watch = g_unix_fd_add(fd, (GIOCondition)(G_IO_IN | G_IO_HUP | G_IO_ERR), onPad, GINT_TO_POINTER(number + 1));
    ui_dispatch_gamepad(number + 1, pad.kind, 1);
    tellPad(number + 1, pad, true);
}

// In front or not: what a pad does behind other windows is not the app's.
static void wakePads(bool awake) {
    if (awake && !padsAwake) for (auto &entry : pads) { readPad(entry.second); tellPad(entry.first, entry.second, true); }
    padsAwake = awake;
}

// The connected pads, to a core that just started; the first time, those to come too: one
// appears, and then udev lets the session read it.
static void reportPads(void) {
    static int watch = -2;
    for (auto &entry : pads) ui_dispatch_gamepad(entry.first, entry.second.kind, 1);
    if (watch != -2) return;
    watch = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (watch >= 0 && inotify_add_watch(watch, "/dev/input", IN_CREATE | IN_ATTRIB) >= 0)
        g_unix_fd_add(watch, G_IO_IN, [](gint fd, GIOCondition, gpointer) -> gboolean {
            alignas(inotify_event) char buffer[4096];
            ssize_t size;
            while ((size = read(fd, buffer, sizeof buffer)) > 0)
                for (char *at = buffer; at < buffer + size; at += sizeof(inotify_event) + ((inotify_event *)at)->len)
                    if (((inotify_event *)at)->len) openPad(((inotify_event *)at)->name);
            return G_SOURCE_CONTINUE;
        }, nullptr);
    DIR *dir = opendir("/dev/input");
    if (!dir) return;
    while (dirent *entry = readdir(dir)) openPad(entry->d_name);
    closedir(dir);
}
#else
static void wakePads(bool) {}
static void reportPads(void) {}
#endif
