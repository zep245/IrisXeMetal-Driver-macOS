// One built-in eDP panel. The sysctl is registered only for the exact EDID.
// Publishing it does not access AUX. Stop unregisters it before unmapping MMIO.
static IrisXeFB *oledOwner;

class IrisXeOledBus {
    IrisXeFB *fb;
public:
    explicit IrisXeOledBus(IrisXeFB *f) : fb(f) {}
    bool read(UInt32 addr, UInt8 *bytes, int n) {
        return fb->auxNativeRead(addr, bytes, n) == n;
    }
    bool write(UInt32 addr, const UInt8 *bytes, int n) {
        return fb->auxNativeWrite(addr, bytes, n) == n;
    }

    static int control SYSCTL_HANDLER_ARGS {
        auto f = __atomic_load_n(&oledOwner, __ATOMIC_ACQUIRE);
        if (!f) return ENXIO;
        IOLockLock(f->oledLock);
        int v = f->oledPanel.state();
        IOLockUnlock(f->oledLock);
        int err = sysctl_handle_int(oidp, &v, 0, req);
        if (err || !req->newptr) return err;
        if (v != 0 && v != 1) return EINVAL;
        IOLockLock(f->oledLock);
        if (!f->oledAwake || !f->mmio || f->powerState != 2)
            err = EBUSY;
        else if (v != f->oledPanel.state()) {
            if (v && f->oledPanel.state() == 2) err = EIO;
            else if (!f->oledSet(v ? f->backlightLevel(1024) : 0, v ? 1024 : 0)) err = EIO;
        }
        IOLockUnlock(f->oledLock);
        return err;
    }
};

SYSCTL_PROC(_debug, OID_AUTO, irisxe_oledbl, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED,
            nullptr, 0, IrisXeOledBus::control, "I",
            "ATNA56XG04-0 SDR AUX trial: 1 slider, 0 restore, 2 restore required (read only)");

// Called from the sysctl, display parameter handler and power transitions
// under oledLock. Never transmit from a timer or interrupt.
bool IrisXeFB::oledSet(UInt32 level, UInt32 maximum) {
    IrisXeOledBus bus(this);
    bool ok = maximum ? oledPanel.apply(bus, level, maximum) : oledPanel.restore(bus);
    const unsigned verified = ok ? (maximum ? oledPanel.value() : oledPanel.baseline()) : 0;
    char status[160];
    snprintf(status, sizeof(status), "%s state=%d savedCtrl=0x%02x saved=%u target=%u verified=%u",
             ok ? "ok" : "failed", oledPanel.state(), oledPanel.mode(), oledPanel.baseline(),
             IrisXeOledBrightness::target(level, maximum), verified);
    setProperty("IrisXe-OLEDBrightness", status);
    if (!ok) LOG("OLED brightness: %s", status);
    return ok;
}

void IrisXeFB::oledPower(bool awake) {
    if (!oledLock) return;
    IOLockLock(oledLock);
    // End the experiment before handing the link to the existing power path.
    if (!awake && oledAwake && oledPanel.state()) oledSet(0, 0);
    oledAwake = awake;
    IOLockUnlock(oledLock);
}
