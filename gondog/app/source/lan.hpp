#pragma once
// Las texturas enteras desde el navegador de una PC de la misma red: la persona suelta en una página solo los archivos
// que cambian al comprimir (3 y 4), y la app le va pidiendo los trozos que necesita. El resto lo lee de la SD.
#include <memory>
#include <string>

#include "core.hpp"

namespace lan {
struct Source : diet::Opened {
    std::string names;                               // los que hay que soltar: "3 y 4"
    virtual bool ready() = 0;                        // ya soltó los que hacen falta
    virtual void finish(const std::string& msg) = 0; // lo que dirá la página al terminar
};
std::shared_ptr<Source> open(const std::string& game, const std::atomic<bool>& stop, std::string& url, std::string& err); // nullptr y err si no se pudo
} // namespace lan
