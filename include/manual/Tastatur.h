// Ali Shamkhani
#ifndef TASTATUR_H
#define TASTATUR_H

#include "Tastenstatus.h"
#include <memory>

class Tastatur
{
public:
    Tastatur();
    ~Tastatur();
    void Aktualisieren();
    Tastenstatus GetStatus();

private:
    struct DesktopTastatur;
    std::unique_ptr<DesktopTastatur> Desktop;
    Tastenstatus Status{};
    int Datei{-1};
};

#endif // TASTATUR_H
