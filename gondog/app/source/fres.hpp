#pragma once
// Modelos FRES v10 de OoT: el cuerpo de un personaje sobre el esqueleto del jugador. Portado de trasplante.py.
#include <cstdint>
#include <string>
#include <vector>

namespace fres {
using Bytes = std::vector<uint8_t>;
// Lanzan std::runtime_error si el archivo no es como se espera (otra versión del juego).
Bytes transplant(const Bytes& player, const Bytes& other); // descomprimidos los dos
Bytes hide(const Bytes& model);                            // mismo modelo, sin nada visible
std::vector<std::string> strings(const Bytes& model);      // su tabla de textos: entre ellos, las texturas que usa
} // namespace fres
