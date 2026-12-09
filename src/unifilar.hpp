#pragma once
// Esquema unifilar de los cuadros (un dibujo por cuadro): alimentación (transformador, grupo electrógeno, SAI o
// cuadro aguas arriba con su protección y su línea), interruptor general, embarrado y salidas con su protección,
// diferenciales (los comunes, con sub-barra), línea y receptor.
#include <vector>

#include "dibujo.hpp"
#include "model.hpp"

// Esquema del cuadro identificado por su ruta de índices (cuadros[i].subcuadros[j]...)
Dibujo dibujarUnifilar(const Proyecto& p, const std::vector<size_t>& ruta);
// Todos los cuadros, uno junto a otro (para exportar)
Dibujo dibujarUnifilares(const Proyecto& p);
