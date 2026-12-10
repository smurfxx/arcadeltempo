// FA57F00D decompressor (AOT.EXE 0x1B5B0). See FORMATS.md.
#pragma once

#include "bytes.h"

bool isPacked(const Bytes& data);
// Unpacks a FA57F00D block into out. Returns false on corrupt data.
bool unpack(const Bytes& data, Bytes& out);
