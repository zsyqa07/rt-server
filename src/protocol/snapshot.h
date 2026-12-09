#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "core/world.h"

namespace rts {

//帧快照线格式：frame(4) | count(1) | [id(4) x(2) y(2) hp(2) cd(2)] * count
void encodeSnapshot(const core::World& w, std::string* out);
bool decodeSnapshot(const uint8_t* data, size_t len, core::World* out);

}   //namaspace rts