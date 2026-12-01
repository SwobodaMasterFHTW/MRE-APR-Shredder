// Ali Shamkhani
// Ausschliesslich USB-Controller als Eingabe fuer den Manual-Worker.
// USB-Controller unter Linux (joydev), keine zusaetzliche Bibliothek.
#include "Tastatur.h"
#include <linux/joystick.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <glob.h>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <array>

namespace
{
    // Generischer USB-Controller mit den physischen Tasten 1, 2, 3, 4.
    // Linux zaehlt ab 0. Bei abweichendem Mapping per Umgebungsvariable anpassen.
    constexpr int Taste1 = 0; // Q: Programm beenden
    constexpr int Taste3 = 2; // Leertaste: Stopp
    constexpr int L1 = 4;    // ShiftLinks: Tempo x 2
    constexpr int R1 = 5;    // ShiftRechts: Tempo x 0.5
    constexpr int Totzone = 12000; // von maximal 32767

    // Linux stellt USB-Joysticks als /dev/input/js0, js1 usw. bereit.
    // Bei mehreren Geraeten muss der gewuenschte Pfad eindeutig angegeben werden.
    std::string GeraetSuchen()
    {
        const char* vorgabe = std::getenv("RC_GAMEPAD_DEVICE");
        if (vorgabe && *vorgabe) return vorgabe;
        glob_t pfade{};
        const int ergebnis = glob("/dev/input/js[0-9]*", 0, nullptr, &pfade);
        std::string pfad;
        if (ergebnis == 0 && pfade.gl_pathc == 1) pfad = pfade.gl_pathv[0];
        const bool mehrere = ergebnis == 0 && pfade.gl_pathc > 1;
        globfree(&pfade);
        if (mehrere) throw std::runtime_error("Mehrere Controller: RC_GAMEPAD_DEVICE setzen.");
        if (pfad.empty()) throw std::runtime_error("Kein Controller unter /dev/input/js*. USB/joydev pruefen.");
        return pfad;
    }

    // Liest bei Bedarf einen abweichenden Tasten- oder Achsenindex aus.
    // -1 bedeutet bei optionalen Eingaben: Diese Achse/Taste wird nicht benutzt.
    int Index(const char* name, int standard, int anzahl, bool optional = false)
    {
        const char* text = std::getenv(name);
        long wert = standard;
        if (text && *text) {
            char* ende = nullptr;
            errno = 0;
            wert = std::strtol(text, &ende, 10);
            if (errno || *ende) throw std::runtime_error(std::string("Ungueltiger Index: ") + name);
        }
        if (optional && wert == -1) return -1;
        if (wert < 0 || wert >= anzahl)
            throw std::runtime_error(std::string("Controller-Index ausserhalb des Bereichs: ") + name);
        return static_cast<int>(wert);
    }
}

struct Tastatur::Controller
{
    // Dateideskriptor: Verbindung zum Controller, nicht zum Roboter.
    int Datei{-1};
    unsigned char AchsenAnzahl{}, TastenAnzahl{};
    // Zuletzt empfangener Wert jeder Achse; bleibt bis zum naechsten Ereignis.
    std::array<int, 256> Achsen{};
    // true = Taste gedrueckt, false = losgelassen.
    std::array<bool, 256> Tasten{};
    int X{-1}, Y{-1}, KreuzX{-1}, KreuzY{-1};
    int KreuzOben{-1}, KreuzUnten{-1}, KreuzLinks{-1}, KreuzRechts{-1};
    int Ende{-1}, Stopp{-1}, Schnell{-1}, Langsam{-1};
    // Startschutz: erst nach einer neutralen Eingabe darf gefahren werden.
    bool Freigegeben{false};
    bool EndeGedrueckt{false}, StoppGedrueckt{false};

    ~Controller() { if (Datei >= 0) close(Datei); }

    void Oeffnen()
    {
        // Nicht blockierend oeffnen, damit der Worker nicht auf Eingaben wartet.
        const std::string pfad = GeraetSuchen();
        Datei = open(pfad.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (Datei < 0) throw std::runtime_error(pfad + ": " + std::strerror(errno));
        if (ioctl(Datei, JSIOCGAXES, &AchsenAnzahl) < 0 ||
            ioctl(Datei, JSIOCGBUTTONS, &TastenAnzahl) < 0)
            throw std::runtime_error("Controller kann nicht abgefragt werden.");

        // Achsen und Steuerkreuz anhand der Linux-Codes erkennen.
        unsigned char achsenMap[ABS_CNT]{};
        unsigned short tastenMap[KEY_MAX - BTN_MISC + 1]{};
        if (ioctl(Datei, JSIOCGAXMAP, achsenMap) >= 0) {
            for (int i = 0; i < AchsenAnzahl && i < ABS_CNT; ++i) {
                if (achsenMap[i] == ABS_X) X = i;
                if (achsenMap[i] == ABS_Y) Y = i;
                if (achsenMap[i] == ABS_HAT0X) KreuzX = i;
                if (achsenMap[i] == ABS_HAT0Y) KreuzY = i;
            }
        }
        if (ioctl(Datei, JSIOCGBTNMAP, tastenMap) >= 0) {
            for (int i = 0; i < TastenAnzahl; ++i) {
                if (tastenMap[i] == BTN_DPAD_UP) KreuzOben = i;
                if (tastenMap[i] == BTN_DPAD_DOWN) KreuzUnten = i;
                if (tastenMap[i] == BTN_DPAD_LEFT) KreuzLinks = i;
                if (tastenMap[i] == BTN_DPAD_RIGHT) KreuzRechts = i;
            }
        }
        // Erkannte Achsen koennen bei einem anderen USB-Controller angepasst werden.
        X = Index("RC_GAMEPAD_X", X, AchsenAnzahl, true);
        Y = Index("RC_GAMEPAD_Y", Y, AchsenAnzahl, true);
        KreuzX = Index("RC_GAMEPAD_HAT_X", KreuzX, AchsenAnzahl, true);
        KreuzY = Index("RC_GAMEPAD_HAT_Y", KreuzY, AchsenAnzahl, true);
        KreuzOben = Index("RC_GAMEPAD_UP", KreuzOben, TastenAnzahl, true);
        KreuzUnten = Index("RC_GAMEPAD_DOWN", KreuzUnten, TastenAnzahl, true);
        KreuzLinks = Index("RC_GAMEPAD_LEFT", KreuzLinks, TastenAnzahl, true);
        KreuzRechts = Index("RC_GAMEPAD_RIGHT", KreuzRechts, TastenAnzahl, true);
        // Physische Tasten 1, 3, L1 und R1: Standardwerte ggf. korrigieren.
        Ende = Index("RC_GAMEPAD_EXIT", Taste1, TastenAnzahl);
        Stopp = Index("RC_GAMEPAD_STOP", Taste3, TastenAnzahl);
        Schnell = Index("RC_GAMEPAD_FAST", L1, TastenAnzahl);
        Langsam = Index("RC_GAMEPAD_SLOW", R1, TastenAnzahl);
        if (Ende == Stopp || Ende == Schnell || Ende == Langsam ||
            Stopp == Schnell || Stopp == Langsam || Schnell == Langsam)
            throw std::runtime_error("Controller: Funktionstasten muessen verschieden sein.");
        if (X < 0 && KreuzX < 0 && (KreuzLinks < 0 || KreuzRechts < 0))
            throw std::runtime_error("Controller: Keine horizontale Steuerachse erkannt.");
        if (Y < 0 && KreuzY < 0 && (KreuzOben < 0 || KreuzUnten < 0))
            throw std::runtime_error("Controller: Keine vertikale Steuerachse erkannt.");

        char name[128]{};
        if (ioctl(Datei, JSIOCGNAME(sizeof(name)-1), name) < 0) name[0] = '\0';
        std::cout << "[Controller] " << pfad << " " << name
                  << " | X/Y=" << X << '/' << Y << " | Hat=" << KreuzX << '/' << KreuzY
                  << " | Ende/Stopp/L1/R1=" << Ende << '/' << Stopp << '/' << Schnell << '/' << Langsam
                  << " | Zum Start alle Fahr- und Funktionstasten loslassen.\n";
    }

    bool Lesen()
    {
        // Auch kurze Tastendruecke innerhalb eines 10-ms-Zyklus erfassen.
        EndeGedrueckt = false;
        StoppGedrueckt = false;
        pollfd p{Datei, POLLIN, 0};
        int bereit;
        do { bereit = poll(&p, 1, 0); } while (bereit < 0 && errno == EINTR);
        if (bereit < 0 || (p.revents & (POLLERR | POLLHUP | POLLNVAL))) return false;
        // Alle wartenden Ereignisse einlesen, auch die Initialwerte beim Oeffnen.
        // Kein blockierender Aufruf, damit die bisherige 100-Hz-Schleife erhalten bleibt.
        for (int i = 0; i < 1024; ++i) {
            js_event ereignis{};
            const ssize_t n = read(Datei, &ereignis, sizeof(ereignis));
            if (n < 0 && errno == EINTR) continue;
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return true;
            if (n != static_cast<ssize_t>(sizeof(ereignis))) return false;
            // Initialereignisse liefern beim Start die aktuellen Geraetewerte.
            const int art = ereignis.type & ~JS_EVENT_INIT;
            if (art == JS_EVENT_AXIS && ereignis.number < AchsenAnzahl)
                Achsen[ereignis.number] = ereignis.value;
            if (art == JS_EVENT_BUTTON && ereignis.number < TastenAnzahl) {
                Tasten[ereignis.number] = ereignis.value != 0;
                if (ereignis.value && ereignis.number == Ende) EndeGedrueckt = true;
                if (ereignis.value && ereignis.number == Stopp) StoppGedrueckt = true;
            }
        }
        return false; // Ueberlastete Eingabe: nicht mit alten Werten weiterfahren.
    }

    int Achse(int i) const { return i < 0 ? 0 : Achsen[i]; }
    bool Taste(int i) const { return i >= 0 && Tasten[i]; }

    // Uebersetzung Controller -> alter Tastenstatus. Steuerung.cpp bleibt gleich.
    Tastenstatus Zustand()
    {
        Tastenstatus s{};
        // Analogstick wird absichtlich in die bisherigen bool-Werte umgewandelt.
        s.w = Achse(Y) < -Totzone || Achse(KreuzY) < -Totzone || Taste(KreuzOben);
        s.s = Achse(Y) >  Totzone || Achse(KreuzY) >  Totzone || Taste(KreuzUnten);
        s.a = Achse(X) < -Totzone || Achse(KreuzX) < -Totzone || Taste(KreuzLinks);
        s.d = Achse(X) >  Totzone || Achse(KreuzX) >  Totzone || Taste(KreuzRechts);
        // Geschwindigkeitsstufen werden weiterhin in Steuerung.cpp berechnet.
        s.ShiftLinks = Taste(Schnell);
        s.ShiftRechts = Taste(Langsam);
        s.Leertaste = Taste(Stopp) || StoppGedrueckt;
        // Taste 1 ersetzt Q. Die main-Schleife beendet sich mit Nullwerten.
        s.q = Taste(Ende) || EndeGedrueckt;
        if (s.q) { Tastenstatus ende{}; ende.q = true; return ende; }
        // Kein Anfahren, wenn beim Einschalten der Stick bereits ausgelenkt ist.
        if (!Freigegeben) {
            Freigegeben = !(s.w || s.s || s.a || s.d || s.ShiftLinks || s.ShiftRechts || s.Leertaste);
            return Tastenstatus{};
        }
        return s;
    }
};

// Konstruktor: Controller einmalig beim Start des Manual-Workers oeffnen.
Tastatur::Tastatur() : Gamepad(std::make_unique<Controller>())
{
    Gamepad->Oeffnen();
}

Tastatur::~Tastatur() = default;

Tastenstatus Tastatur::GetStatus()
{
    return Status;
}

void Tastatur::Aktualisieren()
{
    if (Gamepad && Gamepad->Lesen()) {
        Status = Gamepad->Zustand();
        return;
    }
    // Wie Q: vorhandene main-Schleife schreibt beide Fahrwerte auf null.
    // Verbindung schliessen und alle Bewegungsanforderungen verwerfen.
    Gamepad.reset();
    Status = Tastenstatus{};
    Status.q = true;
    std::cerr << "[Controller] Verbindung verloren. Stopp.\n";
}

