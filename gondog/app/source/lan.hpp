#pragma once
// Las texturas enteras desde el navegador de una PC de la misma red: la persona suelta su carpeta original en una
// página y la app le va pidiendo solo los trozos que necesita. Nada sale a internet.
#include <memory>
#include <string>

#include "core.hpp"

namespace lan {
struct Source : diet::Opened {
    virtual bool ready() = 0;                        // ya soltó una carpeta que sirve
    virtual void finish(const std::string& msg) = 0; // lo que dirá la página al terminar
};
std::shared_ptr<Source> open(const std::atomic<bool>& stop, std::string& url, std::string& err); // nullptr y err si no se pudo
} // namespace lan
