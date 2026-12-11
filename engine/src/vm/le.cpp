#include "le.h"

bool loadLE(const Bytes& d, Memory& mem, LeImage& img, std::string& err, uint32_t shift) {
    img = LeImage();
    if (d.size() < 0x40 || d[0] != 'M' || d[1] != 'Z') {
        err = "non e' un eseguibile MZ";
        return false;
    }
    const uint32_t h = rd32(&d[0x3C]);
    if (h + 0xB0 > d.size() || d[h] != 'L' || d[h + 1] != 'E') {
        err = "intestazione LE non trovata";
        return false;
    }
    auto u32 = [&](uint32_t o) { return rd32(&d[h + o]); };
    const uint32_t pageSize = u32(0x28), lastPage = u32(0x2C), npages = u32(0x14);
    const uint32_t objTab = h + u32(0x40), nobj = u32(0x44), objPageTab = h + u32(0x48);
    const uint32_t fixPageTab = h + u32(0x68), fixRecTab = h + u32(0x6C), dataPages = u32(0x80);

    std::vector<uint32_t> pageObj(npages + 1, 0), pageVa(npages + 1, 0);
    for (uint32_t n = 0; n < nobj; n++) {
        const uint8_t* o = &d[objTab + n * 24];
        const LeObject obj{rd32(o + 4) + shift, rd32(o), rd32(o + 4)};
        const uint32_t firstPage = rd32(o + 12), count = rd32(o + 16);
        if (!mem.ptr(obj.base, obj.size)) {
            err = "oggetto LE fuori dalla memoria";
            return false;
        }
        for (uint32_t i = 0; i < count; i++) {
            const uint32_t gi = firstPage + i;  // 1-based page index
            const uint8_t* e = &d[objPageTab + (gi - 1) * 4];
            const uint32_t num = (uint32_t(e[0]) << 16) | (uint32_t(e[1]) << 8) | e[2];
            const uint32_t len = num == npages ? lastPage : pageSize;
            const uint64_t src = dataPages + uint64_t(num - 1) * pageSize;
            if (src + len > d.size()) {
                err = "pagina LE fuori dal file";
                return false;
            }
            mem.write(obj.base + i * pageSize, &d[size_t(src)], len);
            pageObj[gi] = n;
            pageVa[gi] = obj.base + i * pageSize;
        }
        img.objects.push_back(obj);
    }

    for (uint32_t p = 1; p <= npages; p++) {
        uint32_t o = fixRecTab + rd32(&d[fixPageTab + (p - 1) * 4]);
        const uint32_t end = fixRecTab + rd32(&d[fixPageTab + p * 4]);
        while (o < end) {
            const uint8_t src = d[o], flags = d[o + 1];
            o += 2;
            int count = 1;
            int16_t srcOff = 0;
            if (src & 0x20) {
                count = d[o++];
            } else {
                srcOff = rds16(&d[o]);
                o += 2;
            }
            if ((flags & 3) != 0) {
                err = "rilocazione LE di tipo non supportato";
                return false;
            }
            uint32_t objNum;
            if (flags & 0x40) {
                objNum = rd16(&d[o]);
                o += 2;
            } else {
                objNum = d[o++];
            }
            uint32_t target = 0;
            if ((src & 0xF) != 2) {
                if (flags & 0x10) {
                    target = rd32(&d[o]);
                    o += 4;
                } else {
                    target = rd16(&d[o]);
                    o += 2;
                }
            }
            if (flags & 4) o += (flags & 0x20) ? 4 : 2;  // additive: not used by AOT.EX_
            if (objNum < 1 || objNum > img.objects.size()) {
                err = "rilocazione verso un oggetto inesistente";
                return false;
            }
            const uint32_t va = img.objects[objNum - 1].base + target;
            for (int k = 0; k < count; k++) {
                if (src & 0x20) {
                    srcOff = rds16(&d[o]);
                    o += 2;
                }
                const uint32_t at = pageVa[p] + int32_t(srcOff);
                switch (src & 0xF) {
                    case 7: mem.w32(at, va); break;
                    case 8: mem.w32(at, va - (at + 4)); break;
                    case 5: mem.w16(at, uint16_t(va)); break;
                    default: err = "rilocazione LE di formato non supportato"; return false;
                }
                img.fixups++;
            }
        }
    }
    img.eip = img.objects[u32(0x18) - 1].base + u32(0x1C);
    img.esp = img.objects[u32(0x20) - 1].base + u32(0x24);
    if (mem.fault()) {
        err = "rilocazione fuori dalla memoria";
        return false;
    }
    return true;
}
