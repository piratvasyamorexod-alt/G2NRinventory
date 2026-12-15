#pragma once

#include <Windows.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <intrin.h>

namespace MouseTrace {

inline std::atomic<unsigned> lines{0};
inline constexpr const char* component = G2NR_MOUSE_TRACE_COMPONENT;

inline void Log(const char* event, const char* format = "", ...) {
    const DWORD savedError = GetLastError();
    if (lines.fetch_add(1, std::memory_order_relaxed) >= 4096) {
        SetLastError(savedError);
        return;
    }
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetTempPathW(MAX_PATH, path);
    if (length && length < MAX_PATH) {
        constexpr wchar_t name[] = L"G2NRMouseTrace.log";
        if (length + sizeof(name) / sizeof(*name) <= MAX_PATH) {
            for (unsigned i = 0; i < sizeof(name) / sizeof(*name); ++i) path[length + i] = name[i];
            HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                      nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
            if (file != INVALID_HANDLE_VALUE) {
                char detail[480]{};
                va_list args;
                va_start(args, format);
                vsnprintf(detail, sizeof(detail), format, args);
                va_end(args);
                char line[640]{};
                const auto count = snprintf(line, sizeof(line), "%llu pid=%lu tid=%lu %s %s %s\r\n",
                    GetTickCount64(), GetCurrentProcessId(), GetCurrentThreadId(), component, event, detail);
                DWORD written{};
                if (count > 0 && static_cast<unsigned>(count) < sizeof(line)) WriteFile(file, line, count, &written, nullptr);
                CloseHandle(file);
            }
        }
    }
    SetLastError(savedError);
}

inline BOOL Clip(const RECT* rect) {
    const BOOL result = ClipCursor(rect);
    Log("plugin_clip", "ok=%d rect=%ld,%ld,%ld,%ld", result, rect->left, rect->top, rect->right, rect->bottom);
    return result;
}

inline BOOL Warp(int x, int y) {
    const BOOL result = SetCursorPos(x, y);
    Log("plugin_warp", "ok=%d destination=%d,%d", result, x, y);
    return result;
}

inline void Sample(HWND window, int flag, const POINT* mapped, bool software, const char* phase = "sample") {
    static ULONGLONG last{};
    const ULONGLONG now = GetTickCount64();
    if (phase[0] == 's') {
        if (now - last < 160) return;
        last = now;
    }
    POINT desktop{};
    RECT clip{};
    CURSORINFO cursor{};
    cursor.cbSize = sizeof(cursor);
    const BOOL hasDesktop = GetCursorPos(&desktop), hasClip = GetClipCursor(&clip), hasCursor = GetCursorInfo(&cursor);
    Log(phase,
        "flag=%d hwnd=%p foreground=%p desktop=%d:%ld,%ld clip=%d:%ld,%ld,%ld,%ld "
        "system=%d:%lu:%p:%ld,%ld mapped=%d:%ld,%ld software=%d",
        flag, reinterpret_cast<void*>(window), reinterpret_cast<void*>(GetForegroundWindow()),
        hasDesktop, desktop.x, desktop.y, hasClip, clip.left, clip.top, clip.right, clip.bottom,
        hasCursor, cursor.flags, reinterpret_cast<void*>(cursor.hCursor), cursor.ptScreenPos.x, cursor.ptScreenPos.y,
        mapped != nullptr, mapped ? mapped->x : 0, mapped ? mapped->y : 0, software);
}

namespace DirectInput {

// IDirectInputDevice7 methods are stdcall. Patch only the existing vtable slots,
// forward once with unchanged arguments, and observe only the Gothic mouse.
using Operation = HRESULT (STDMETHODCALLTYPE*)(void*);
using Cooperative = HRESULT (STDMETHODCALLTYPE*)(void*, HWND, DWORD);
inline void*** mouseGlobal{};
inline void** table{};
inline Operation originalAcquire{}, originalUnacquire{};
inline Cooperative originalCooperative{};
inline unsigned installed{};
inline std::atomic<unsigned> deviceLines{0};

inline void Report(void* self, void* caller, unsigned slot, const char* event, HRESULT result, HWND window = nullptr, DWORD flags = 0) {
    if (!mouseGlobal || self != *mouseGlobal) return;
    const DWORD savedError = GetLastError();
    struct LastCall { void* caller{}; HRESULT result{}; ULONGLONG time{}; };
    static thread_local LastCall last[3];
    const ULONGLONG now = GetTickCount64();
    auto& previous = last[slot];
    if (slot != 2 && caller == previous.caller && result == previous.result && now - previous.time < 500) return;
    if (deviceLines.fetch_add(1, std::memory_order_relaxed) >= 768) return;
    previous = {caller, result, now};
    HMODULE source{};
    char module[MAX_PATH]{};
    const char* basename = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<const char*>(caller), &source)) {
        const auto len = GetModuleFileNameA(source, module, MAX_PATH);
        if (len && len < MAX_PATH) {
            basename = module;
            for (unsigned i = 0; i < len; ++i) if (module[i] == '\\') basename = module + i + 1;
        }
    }
    const auto offset = source ? reinterpret_cast<ULONG_PTR>(caller) - reinterpret_cast<ULONG_PTR>(source) : 0;
    Log(event, "hr=0x%08lX caller=%s+0x%lX coop_hwnd=%p coop_flags=0x%lX",
        static_cast<unsigned long>(result), basename, static_cast<unsigned long>(offset),
        reinterpret_cast<void*>(window), flags);
    SetLastError(savedError);
}

inline HRESULT STDMETHODCALLTYPE Acquire(void* self) {
    const HRESULT result = originalAcquire(self);
    Report(self, _ReturnAddress(), 0, "di_acquire", result);
    return result;
}

inline HRESULT STDMETHODCALLTYPE Unacquire(void* self) {
    const HRESULT result = originalUnacquire(self);
    Report(self, _ReturnAddress(), 1, "di_unacquire", result);
    return result;
}

inline HRESULT STDMETHODCALLTYPE SetCooperative(void* self, HWND window, DWORD flags) {
    const HRESULT result = originalCooperative(self, window, flags);
    Report(self, _ReturnAddress(), 2, "di_cooperative", result, window, flags);
    return result;
}

// Call the currently installed COM slot. This targets the same mouse object
// that Gothic and GD3D11 use even if the observing vtable is absent or stale.
inline bool ReleaseCurrent(void*** global, HRESULT& result) {
    auto* device = global ? *global : nullptr;
    if (!device) return false;
    auto** slots = *reinterpret_cast<void***>(device);
    if (!slots || !slots[8]) return false;
    result = reinterpret_cast<Operation>(slots[8])(device);
    return true;
}

inline bool Replace(void** address, void* expected, void* replacement) {
    DWORD old{};
    if (!VirtualProtect(address, sizeof(*address), PAGE_READWRITE, &old)) return false;
    const bool exchanged = InterlockedCompareExchangePointer(address, replacement, expected) == expected;
    DWORD ignored{};
    VirtualProtect(address, sizeof(*address), old, &ignored);
    return exchanged;
}

inline bool Attach(void*** global) {
    if (table || !global || !*global) return installed == 7;
    auto** current = *reinterpret_cast<void***>(*global);
    if (!current || !current[7] || !current[8] || !current[13]) return false;
    mouseGlobal = global;
    table = current;
    originalAcquire = reinterpret_cast<Operation>(table[7]);
    originalUnacquire = reinterpret_cast<Operation>(table[8]);
    originalCooperative = reinterpret_cast<Cooperative>(table[13]);
    installed = (Replace(table + 7, reinterpret_cast<void*>(originalAcquire), reinterpret_cast<void*>(&Acquire)) ? 1 : 0)
              | (Replace(table + 8, reinterpret_cast<void*>(originalUnacquire), reinterpret_cast<void*>(&Unacquire)) ? 2 : 0)
              | (Replace(table + 13, reinterpret_cast<void*>(originalCooperative), reinterpret_cast<void*>(&SetCooperative)) ? 4 : 0);
    Log("di_hook", "mask=0x%X (1=Acquire 2=Unacquire 4=SetCooperativeLevel)", installed);
    return installed == 7;
}

inline void Detach() {
    if (!table) return;
    unsigned restored{};
    if (installed & 1 && Replace(table + 7, reinterpret_cast<void*>(&Acquire), reinterpret_cast<void*>(originalAcquire))) restored |= 1;
    if (installed & 2 && Replace(table + 8, reinterpret_cast<void*>(&Unacquire), reinterpret_cast<void*>(originalUnacquire))) restored |= 2;
    if (installed & 4 && Replace(table + 13, reinterpret_cast<void*>(&SetCooperative), reinterpret_cast<void*>(originalCooperative))) restored |= 4;
    Log("di_unhook", "installed=0x%X restored=0x%X", installed, restored);
    if (restored == installed) {
        table = nullptr;
        installed = 0;
    }
}

} // namespace DirectInput
} // namespace MouseTrace
