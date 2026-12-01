// Ali Shamkhani
// Eingabeschnittstelle fuer den USB-Controller.
// Der Klassenname bleibt fuer manual-control.cpp unveraendert.
#ifndef TASTATUR_H
#define TASTATUR_H

#include "Tastenstatus.h"
#include <memory>

class Tastatur
{
public:
    Tastatur(); // Controller beim Programmstart oeffnen.
    ~Tastatur(); // Verbindung beim Beenden schliessen.
    void Aktualisieren(); // Neue Eingaben lesen (wie bisher alle 10 ms).
    Tastenstatus GetStatus(); // Unveraenderte Schnittstelle zur Steuerung.

private:
    // Linux-Controller: interne Geraetedaten bleiben in Tastatur.cpp.
    struct Controller;
    std::unique_ptr<Controller> Gamepad;
    Tastenstatus Status{}; // Bisherige bool-Werte fuer Steuerung.cpp.
};

#endif // TASTATUR_H
