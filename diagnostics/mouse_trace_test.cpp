#include <fstream>
#include <iterator>
#include <string>
#define G2NR_MOUSE_TRACE_COMPONENT "TEST"
#include "../src/mouse_trace.hpp"

static unsigned acquireCalls, releaseCalls, coopCalls;
static HWND observedWindow;
static DWORD observedMode;

static HRESULT STDMETHODCALLTYPE AcquireFake(void*) {
    ++acquireCalls;
    SetLastError(1234);
    return E_ACCESSDENIED;
}
static HRESULT STDMETHODCALLTYPE ReleaseFake(void*) {
    ++releaseCalls;
    return S_FALSE;
}
static HRESULT STDMETHODCALLTYPE CoopFake(void*, HWND window, DWORD mode) {
    ++coopCalls;
    observedWindow = window;
    observedMode = mode;
    return E_INVALIDARG;
}

int main() {
    static_assert(sizeof(void*) == 4);
    using namespace MouseTrace::DirectInput;
    char path[MAX_PATH]{};
    if (!GetTempPathA(MAX_PATH, path) || strcat_s(path, "G2NRMouseTrace.log")) return 1;
    DeleteFileA(path);
    void* slots[14]{};
    slots[7] = reinterpret_cast<void*>(&AcquireFake);
    slots[8] = reinterpret_cast<void*>(&ReleaseFake);
    slots[13] = reinterpret_cast<void*>(&CoopFake);
    struct Device { void** table; };
    Device mouse{slots}, keyboard{slots};
    auto* device = &mouse;
    if (!Attach(reinterpret_cast<void***>(&device))) return 2;
    const auto acq = reinterpret_cast<Operation>(mouse.table[7]);
    if (acq(&mouse) != E_ACCESSDENIED || GetLastError() != 1234 || acq(&keyboard) != E_ACCESSDENIED) return 3;
    HRESULT result{};
    if (!ReleaseCurrent(reinterpret_cast<void***>(&device), result) || result != S_FALSE) return 4;
    device = nullptr;
    if (ReleaseCurrent(reinterpret_cast<void***>(&device), result)) return 9;
    device = &mouse;
    HWND window = reinterpret_cast<HWND>(123);
    if (reinterpret_cast<Cooperative>(mouse.table[13])(&mouse, window, 5) != E_INVALIDARG) return 5;
    Detach();
    if (slots[7] != reinterpret_cast<void*>(&AcquireFake) || slots[8] != reinterpret_cast<void*>(&ReleaseFake)
        || slots[13] != reinterpret_cast<void*>(&CoopFake)) return 6;
    if (acquireCalls != 2 || releaseCalls != 1 || coopCalls != 1 || observedWindow != window || observedMode != 5) return 7;
    POINT mapped{40, 70};
    MouseTrace::Sample(nullptr, 0, &mapped, true, "before_enter");
    std::ifstream log(path);
    const std::string data((std::istreambuf_iterator<char>(log)), std::istreambuf_iterator<char>());
    const auto acquire = data.find("di_acquire hr=0x80070005");
    if (acquire == data.npos || data.find("di_acquire", acquire + 1) != data.npos
        || data.find("di_unacquire hr=0x00000001") == data.npos
        || data.find("di_cooperative hr=0x80070057") == data.npos
        || data.find("coop_flags=0x5") == data.npos
        || data.find("mapped=1:40,70 software=1") == data.npos) return 8;
    // No observer is required for the entry handoff to reach a replaced device.
    Device replacement{slots};
    device = &replacement;
    if (!ReleaseCurrent(reinterpret_cast<void***>(&device), result) || result != S_FALSE || releaseCalls != 2)
        return 10;
    return 0;
}
