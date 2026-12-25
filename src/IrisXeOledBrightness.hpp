#ifndef IRISXE_OLED_BRIGHTNESS_HPP
#define IRISXE_OLED_BRIGHTNESS_HPP

// Intel TCON SDR brightness over AUX. Only the verified ATNA56XG04-0
// range is exposed during this trial. No HDR or gamut controls are changed.
class IrisXeOledBrightness {
    unsigned char initialControl = 0;
    unsigned original = 0;
    unsigned applied = 0;
    bool dirty = false;

    template<class Bus> static bool readLevel(Bus &bus, unsigned &level) {
        unsigned char b[4] = {};
        if (!bus.read(0x354, b, 4) || b[2] || b[3]) return false;
        level = b[0] | (unsigned(b[1]) << 8);
        return true;
    }
    template<class Bus> static bool writeLevel(Bus &bus, unsigned level) {
        const unsigned char b[4] = { (unsigned char)level, (unsigned char)(level >> 8), 0, 0 };
        unsigned check;
        return bus.write(0x354, b, 4) && readLevel(bus, check) && check == level;
    }
    template<class Bus> static bool writeControl(Bus &bus, unsigned char control) {
        unsigned char check;
        return bus.write(0x344, &control, 1) && bus.read(0x344, &check, 1) && check == control;
    }
public:
    static bool matches(const unsigned char *edid, unsigned length) {
        if (!edid || length < 128 || edid[8] != 0x4c || edid[9] != 0x83 ||
            edid[10] != 0x50 || edid[11] != 0x41) return false;
        const char model[] = "ATNA56XG04-0";
        for (unsigned i = 0; i < sizeof(model)-1; ++i)
            if (edid[113+i] != model[i]) return false;
        unsigned char sum = 0;
        for (unsigned i = 0; i < 128; ++i) sum += edid[i];
        return !sum;
    }
    static unsigned target(unsigned level, unsigned maximum) {
        if (!maximum) return 0;
        if (level >= maximum) return 400;
        return 128 + (unsigned)((272ULL * level + maximum/2) / maximum);
    }
    int state() const { return dirty ? 2 : (applied ? 1 : 0); }
    unsigned value() const { return applied; }
    unsigned baseline() const { return original; }
    unsigned mode() const { return initialControl; }

    template<class Bus> bool restore(Bus &bus) {
        if (!state()) return true;
        dirty = true;
        applied = 0;
        unsigned char ctrl;
        if (!bus.read(0x344, &ctrl, 1)) return false;
        // Never undo a third party's change to an unrelated control bit.
        if ((ctrl ^ initialControl) & ~0x10) return false;
        if (ctrl != initialControl && !writeControl(bus, initialControl)) return false;
        unsigned level;
        if (!readLevel(bus, level)) return false;
        if (level != original && !writeLevel(bus, original)) return false;
        if (!bus.read(0x344, &ctrl, 1) || ctrl != initialControl) return false;
        dirty = false;
        return true;
    }
    template<class Bus> bool apply(Bus &bus, unsigned level, unsigned maximum) {
        const unsigned next = target(level, maximum);
        if (!next || dirty) return false;
        if (!applied) {
            unsigned char oui[3], cap[5], power;
            if (!bus.read(0x600, &power, 1) || (power & 7) != 1 ||
                !bus.read(0x300, oui, 3) || oui[0] || oui[1] != 0xaa || oui[2] != 1 ||
                !bus.read(0x340, cap, 5) || cap[0] != 1 || !(cap[1] & 0x10) ||
                !(cap[2] & 1) || (cap[4] & ~0x90) ||
                !readLevel(bus, original) || original < 128 || original > 400)
                return false;
            initialControl = cap[4];
        }
        const unsigned char enabled = initialControl | 0x10;
        unsigned char ctrl;
        unsigned check;
        // As in i915, prepare the four-byte target before selecting AUX.
        // Verify both values again after the mode transition.
        if (!bus.read(0x344, &ctrl, 1) || ctrl != (applied ? enabled : initialControl) ||
            !readLevel(bus, check) || check != (applied ? applied : original)) {
            if (applied) restore(bus);
            return false;
        }
        if (next == applied) return true;
        dirty = true;
        if (writeLevel(bus, next) &&
            bus.read(0x344, &ctrl, 1) && ctrl == (applied ? enabled : initialControl) &&
            (ctrl == enabled || writeControl(bus, enabled)) &&
            bus.read(0x344, &ctrl, 1) && ctrl == enabled &&
            readLevel(bus, check) && check == next) {
            applied = next;
            dirty = false;
            return true;
        }
        restore(bus);
        return false;
    }
};
#endif
