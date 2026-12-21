/* PSIIModern reference stream v1. Only observation and hashing live here.
 * Events keep source time and emission order (devices may run in batches).
 * All integer containers use little endian on these x86-64 builds. */
#include <stdint.h>
#include <string.h>

typedef struct {
    uint64_t tick;
    uint32_t kind, pc, a, b, c, d;
} Record;

static unsigned full, frame_id, pc68, buttons;
static uint64_t base_tick;
static void emit(Record r);

static void event_at(uint64_t t, unsigned k, unsigned pc,
                     unsigned a, unsigned b, unsigned c, unsigned d)
{
    if (full) emit((Record){t, k, pc, a, b, c, d});
}

/* The 68K work RAM arrays in both builds are host-order words. */
static unsigned byte_at(const unsigned char *ram, unsigned a)
{
    return ram[(a & 65535) ^ 1];
}

static unsigned word_at(const unsigned char *ram, unsigned a)
{
    return (byte_at(ram, a) << 8) | byte_at(ram, a + 1);
}

static unsigned long_at(const unsigned char *ram, unsigned a)
{
    return (word_at(ram, a) << 16) | word_at(ram, a + 2);
}

static void instruction(uint64_t t, unsigned pc, unsigned sp, unsigned sr,
                        unsigned d0, unsigned a0, unsigned a1,
                        const unsigned char *ram)
{
    pc68 = pc & 0xffffff;
    if (!full) return;
    switch (pc68) {
    case 0x5a90:
        event_at(t, 'H', pc68, long_at(ram, sp + 2), word_at(ram, sp),
                 byte_at(ram, 0xf62a), long_at(ram, 0xf636));
        event_at(t, 'K', pc68, sp, sr, byte_at(ram, 0xf600), word_at(ram, 0xf63a));
        break;
    case 0x200: case 0x5b06: case 0x5b0c: case 0x5b10:
    case 0x6b98: case 0x6bb8: case 0xbaa92:
    case 0x8a92: case 0xd700: case 0xd610: case 0xd712: case 0xd71e: case 0xd75c:
    case 0xd280: case 0xd288: case 0xd28c: case 0xd6d4: case 0xd6fe:
    case 0x38fc: case 0x11800: case 0xf428: case 0xf48a: case 0xf266:
    case 0x5b1a: case 0x6b8c: case 0x6bbc:
        event_at(t, 'I', pc68, d0, a0, a1, long_at(ram, sp));
        break;
    }
}

static void access68(uint64_t t, unsigned addr, unsigned data, unsigned bytes,
                     unsigned write, unsigned beam)
{
    if (!full) return;
    addr &= 0xffffff;
    data &= bytes == 1 ? 255 : bytes == 2 ? 65535 : 0xffffffff;
    if (addr >= 0xe00000) {
        unsigned off = addr & 65535;
        if (!write || off < 0xf5fd || off > 0xf63b) return;
        addr = 0xff0000 | off;
    } else if (addr < 0xc0000) {
        if (!write && (bytes == 1 || addr < 8 || addr >= 0x100)) return;
    } else if (addr >= 0xa00000 && addr < 0xa04000) {
        unsigned off = addr & 8191;
        if (off + bytes <= 6830) return;
    } else if (addr >= 0x200000 && addr < 0x204000) {
        /* Retain actual save accesses, including the cold scan. */
    } else if (addr >= 0xc00000) {
        if (addr >= 0xc00020) return;
    }
    event_at(t, write ? 'W' : 'R', pc68, addr, bytes, data, beam);
}

static void access_z(uint64_t t, unsigned pc, unsigned addr, unsigned data, unsigned write)
{
    if (!full) return;
    addr &= 65535;
    if (addr < 0x4000 && (addr & 8191) < 6830) return;
    event_at(t, write ? 'Z' : 'z', pc, addr, 1, data & 255, 0);
}

/* A fast non-cryptographic fingerprint per component for the reduced pass.
 * Use SHA-256 and direct byte comparison on the complete output files. */
static uint64_t mix(uint64_t h, const void *src, unsigned n)
{
    const unsigned char *p = src;
    h ^= n;
    while (n >= 8) {
        uint64_t x;
        memcpy(&x, p, 8);
        h = (h ^ x) * UINT64_C(0x9e3779b185ebca87);
        h = (h << 29) | (h >> 35);
        p += 8;
        n -= 8;
    }
    while (n--) h = (h ^ *p++) * UINT64_C(1099511628211);
    return h;
}

static void fingerprint(uint64_t tick, unsigned id, uint64_t h)
{
    emit((Record){tick, '#', id, (uint32_t)h, h >> 32, frame_id, 0});
}

static void state_at(uint64_t tick, int boot, const uint32_t cpu[64],
                     const void *ram, const void *zram, const void *vram,
                     const void *cram, const void *vsram, const void *regs,
                     const void *cartridge, const void *pic, unsigned pitch,
                     unsigned width, unsigned height)
{
    if (!boot && full) {
        event_at(tick,'L',frame_id,byte_at(ram,0xf600),word_at(ram,0xc640),
                 word_at(ram,0xe40a),word_at(ram,0xe40e));
        event_at(tick,'M',frame_id,word_at(ram,0xde54),word_at(ram,0xde50),
                 long_at(ram,0xcd00),word_at(ram,0xf760));
        event_at(tick,'N',frame_id,word_at(ram,0xf602),word_at(ram,0xe428),
                 word_at(ram,0xfff0),word_at(ram,0xf750));
        event_at(tick,'X',frame_id,byte_at(ram,0xcc00),word_at(ram,0xcc0c),
                 word_at(ram,0xdebc),byte_at(ram,0xc710));
        event_at(tick,'Y',frame_id,word_at(ram,0xde10),word_at(ram,0xde04),
                 word_at(ram,0xde90),word_at(ram,0xded0));
    }
    const void *parts[] = {cpu, ram, zram, vram, cram, vsram, regs, cartridge};
    const unsigned sizes[] = {256,65536,8192,65536,128,80,24,8192};
    emit((Record){tick, boot ? 'S' : 'F', frame_id, width, height, buttons, cpu[16]});
    if (boot || full) {
        for (unsigned i = 0; i < 64; i += 4)
            emit((Record){tick, 'C', i, cpu[i], cpu[i+1], cpu[i+2], cpu[i+3]});
    }
    for (unsigned i = 0; i < 8; ++i)
        fingerprint(tick, i, mix(0, parts[i], sizes[i]));
    uint64_t h = 0;
    for (unsigned y = 0; y < height; y++)
        h = mix(h, (const uint8_t *)pic + y * pitch, width * 4);
    fingerprint(tick, 8, h);
}
