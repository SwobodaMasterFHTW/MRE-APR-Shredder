// Ali Shamkhani
// Tastatur des Ubuntu-Laptops fuer den bestehenden Manual-Worker.
#include "Tastatur.h"
#include <linux/input.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <glob.h>
#include <dlfcn.h>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>

namespace
{
    // Eine Zuordnung fuer beide Eingabewege. Die X11-Namen folgen dem aktiven Layout.
    struct Taste
    {
        int LinuxCode;
        const char* X11Name;
        bool Tastenstatus::*Zustand;
    };
    constexpr Taste Tasten[] = {
        {KEY_W, "w", &Tastenstatus::w}, {KEY_S, "s", &Tastenstatus::s},
        {KEY_A, "a", &Tastenstatus::a}, {KEY_D, "d", &Tastenstatus::d},
        {KEY_E, "e", &Tastenstatus::e}, {KEY_Q, "q", &Tastenstatus::q},
        {KEY_SPACE, "space", &Tastenstatus::Leertaste},
        {KEY_LEFTSHIFT, "Shift_L", &Tastenstatus::ShiftLinks},
        {KEY_RIGHTSHIFT, "Shift_R", &Tastenstatus::ShiftRechts}
    };

    bool BitGesetzt(const unsigned char* bits, unsigned code)
    {
        return (bits[code / 8] & (1u << (code % 8))) != 0;
    }

    int EingabegeraetSuchen()
    {
        const char* vorgabe = std::getenv("RC_KEYBOARD_DEVICE");
        if (vorgabe && *vorgabe) {
            int fd = open(vorgabe, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0)
                throw std::runtime_error(std::string(vorgabe) + ": " + std::strerror(errno));
            return fd;
        }

        glob_t pfade{};
        int tastatur = -1;
        if (glob("/dev/input/event[0-9]*", 0, nullptr, &pfade) == 0) {
            for (size_t i = 0; i < pfade.gl_pathc; ++i) {
                int fd = open(pfade.gl_pathv[i], O_RDONLY | O_NONBLOCK | O_CLOEXEC);
                if (fd < 0) continue;
                unsigned char tasten[(KEY_MAX + 8) / 8]{};
                if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(tasten)), tasten) >= 0 &&
                    BitGesetzt(tasten, KEY_W) && BitGesetzt(tasten, KEY_A) &&
                    BitGesetzt(tasten, KEY_S) && BitGesetzt(tasten, KEY_D)) {
                    tastatur = fd;
                    break;
                }
                close(fd);
            }
        }
        globfree(&pfade);
        return tastatur;
    }

    bool X11Sitzung()
    {
        const char* art = std::getenv("XDG_SESSION_TYPE");
        const char* wayland = std::getenv("WAYLAND_DISPLAY");
        const char* display = std::getenv("DISPLAY");
        return display && *display && !(wayland && *wayland) &&
               !(art && std::strcmp(art, "wayland") == 0);
    }

    template<class Funktion>
    Funktion Lade(void* bibliothek, const char* name)
    {
        return reinterpret_cast<Funktion>(dlsym(bibliothek, name));
    }
}

// X11 ist ein Ersatz, falls der Desktop die Tastatur nur ueber die Sitzung anbietet.
// Die Laufzeitbibliothek wird nur dann geladen. Das Gruppen-Makefile bleibt nutzbar.
struct _XDisplay;
struct Tastatur::DesktopTastatur
{
    using Display = _XDisplay;
    using FehlerHandler = int (*)(Display*);
    using EndeHandler = void (*)(Display*, void*);
    void* Bibliothek{};
    Display* Anzeige{};
    int (*Schliessen)(Display*){};
    int (*Abfragen)(Display*, char*){};
    FehlerHandler (*SetzeFehlerHandler)(FehlerHandler){};
    FehlerHandler VorherigerHandler{};
    unsigned char Codes[sizeof(Tasten) / sizeof(Tasten[0])]{};
    bool Getrennt{false};

    bool Oeffnen()
    {
        Bibliothek = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
        if (!Bibliothek) return false;

        auto oeffnen = Lade<Display* (*)(const char*)>(Bibliothek, "XOpenDisplay");
        auto symbol = Lade<unsigned long (*)(const char*)>(Bibliothek, "XStringToKeysym");
        auto code = Lade<unsigned char (*)(Display*, unsigned long)>(Bibliothek, "XKeysymToKeycode");
        Schliessen = Lade<decltype(Schliessen)>(Bibliothek, "XCloseDisplay");
        Abfragen = Lade<decltype(Abfragen)>(Bibliothek, "XQueryKeymap");
        SetzeFehlerHandler = Lade<decltype(SetzeFehlerHandler)>(Bibliothek, "XSetIOErrorHandler");
        auto beimVerlust = Lade<void (*)(Display*, EndeHandler, void*)>(
            Bibliothek, "XSetIOErrorExitHandler");
        if (!oeffnen || !symbol || !code || !Schliessen || !Abfragen ||
            !SetzeFehlerHandler || !beimVerlust) return false;

        Anzeige = oeffnen(nullptr);
        if (!Anzeige) return false;
        VorherigerHandler = SetzeFehlerHandler([](Display*) { return 0; });
        beimVerlust(Anzeige, [](Display*, void* daten) {
            static_cast<DesktopTastatur*>(daten)->Getrennt = true;
        }, this);
        for (size_t i = 0; i < sizeof(Codes); ++i)
            Codes[i] = code(Anzeige, symbol(Tasten[i].X11Name));
        return !Getrennt;
    }

    bool Lesen(Tastenstatus& status)
    {
        char bits[32]{};
        if (Getrennt || !Abfragen(Anzeige, bits) || Getrennt) return false;
        for (size_t i = 0; i < sizeof(Codes); ++i) {
            unsigned code = Codes[i];
            status.*(Tasten[i].Zustand) = code &&
                BitGesetzt(reinterpret_cast<const unsigned char*>(bits), code);
        }
        return true;
    }

    ~DesktopTastatur()
    {
        if (Anzeige) {
            Schliessen(Anzeige);
            SetzeFehlerHandler(VorherigerHandler);
        }
        if (Bibliothek) dlclose(Bibliothek);
    }
};

Tastatur::Tastatur() : Datei(EingabegeraetSuchen())
{
    if (Datei >= 0) return;
    if (X11Sitzung()) {
        Desktop = std::make_unique<DesktopTastatur>();
        if (Desktop->Oeffnen()) return;
    }
    throw std::runtime_error("Keine erreichbare Laptop-Tastatur. Der Manual-Worker braucht "
        "ein lesbares Tastaturgeraet unter /dev/input oder eine erreichbare Xorg-Sitzung.");
}

Tastatur::~Tastatur()
{
    if (Datei >= 0) close(Datei);
}

Tastenstatus Tastatur::GetStatus()
{
    return Status;
}

void Tastatur::Aktualisieren()
{
    if (Desktop) {
        if (Desktop->Lesen(Status)) return;
    } else {
        // Momentanen Zustand abfragen: Halten, Loslassen und Kombinationen.
        unsigned char bits[(KEY_MAX + 8) / 8]{};
        int ergebnis;
        do {
            ergebnis = ioctl(Datei, EVIOCGKEY(sizeof(bits)), bits);
        } while (ergebnis < 0 && errno == EINTR);
        if (ergebnis >= 0) {
            for (const Taste& taste : Tasten)
                Status.*(taste.Zustand) = BitGesetzt(bits, taste.LinuxCode);
            return;
        }
    }
    // Derselbe Ausgang wie Q: main schreibt beide Fahrwerte auf null.
    Status = Tastenstatus{};
    Status.q = true;
}
