// Keep stock Mactera Grabber equipment and relative transforms tied to its current grab.
#include <windows.h>
#include <psapi.h>
#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <vector>

#include <MinHook.h>

#include "GrabberGrabFixBindings.h"

namespace {
namespace g = GrabberGrabFix;

// Stock UObject name and weak reference representations in the Steam x64 build.
using Name = uint64_t;
struct WeakObject { int32_t index; int32_t serial; };

// The package disambiguates these assets from similarly named mod assets.
struct AssetName { Name object{}; Name package{}; };
AssetName grabberClass, firstPersonGrab, thirdPersonGrab;

// Native signatures. Twelve-byte transforms are passed by address in the x64 ABI.
using StateEvent = void (*)(void*);
using SetSource = void (*)(void*, void*);
using NotifyBeginEvent = void (*)(void*, void*, const void*, float);
using NotifyEndEvent = void (*)(void*, void*, const void*);
using SetFlag = void (*)(void*, bool);
using SetRelative = void (*)(void*, const void*, bool, void*, uint8_t);
using AssignWeak = void (*)(WeakObject*, const void*);
using GetWeak = void* (*)(const WeakObject*);
using ConstructName = Name* (*)(Name*, const char*, int32_t);
using DetachActor = void (*)(void*, const void*);

// Trampolines and stock entry points remain callable while the DLL is pinned.
SetSource originalSource{};
StateEvent originalEnter{}, originalExit{}, pushHidden{};
NotifyBeginEvent originalNotifyBegin{};
NotifyEndEvent originalNotifyEnd{};
SetFlag originalCanUse{}, originalServerStart{}, popHidden{};
SetRelative originalLocation{}, originalRotation{};
AssignWeak assignWeak{};
GetWeak resolveWeak{};
DetachActor detachActor{};

// Keep the active source argument visible to the two shared calls made by SetGrabSource.
struct SourceCall {
    void* state;
    void* player;
    void* source;
    bool stock;
};
thread_local const SourceCall* sourceCall{};

// The game thread owns one inventory hide contribution per active capture.
struct CaptureHide { WeakObject state; WeakObject source; };
std::vector<CaptureHide> hides;

// UE4SS Lite lifecycle and per-session diagnostics.
HINSTANCE module{};
const unsigned char* gameBase{};
// The installed profile stays valid for callbacks already in flight at teardown.
const g::Profile* binding{};
std::atomic_bool active{false};
HANDLE logFile = INVALID_HANDLE_VALUE;
SRWLOCK logLock = SRWLOCK_INIT;

// Read audited native fields without relying on C++ object layout or alignment.
template<class T>
T Read(const void* object, size_t offset) noexcept {
    T value{};
    std::memcpy(&value, static_cast<const unsigned char*>(object) + offset, sizeof(value));
    return value;
}

// Update a verified native field in place.
template<class T>
void Write(void* object, size_t offset, T value) noexcept {
    std::memcpy(static_cast<unsigned char*>(object) + offset, &value, sizeof(value));
}

// Write a line to both the session log and the debugger.
void Log(const char* format, ...) noexcept {
    char line[256]{};
    va_list args;
    va_start(args, format);
    const int count = std::vsnprintf(line, sizeof(line) - 2, format, args);
    va_end(args);
    if (count < 0 || static_cast<size_t>(count) >= sizeof(line) - 2) return;
    line[count] = '\r';
    line[count + 1] = '\n';
    AcquireSRWLockExclusive(&logLock);
    if (logFile != INVALID_HANDLE_VALUE) {
        DWORD written{};
        WriteFile(logFile, line, static_cast<DWORD>(count + 2), &written, nullptr);
    }
    ReleaseSRWLockExclusive(&logLock);
    OutputDebugStringA(line);
}

// Write diagnostics beside the user's installed main.dll.
void OpenLog() noexcept {
    wchar_t path[MAX_PATH]{};
    const DWORD count = GetModuleFileNameW(module, path, MAX_PATH);
    if (!count || count >= MAX_PATH) return;
    auto* slash = std::wcsrchr(path, L'\\');
    constexpr wchar_t filename[] = L"GrabberGrabFix.log";
    if (!slash || static_cast<size_t>(path + MAX_PATH - slash - 1) < _countof(filename)) return;
    std::memcpy(slash + 1, filename, sizeof(filename));
    logFile = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
}

// Identify a stock asset by its UObject name and package name.
bool MatchesAsset(const void* object, const AssetName& expected) noexcept {
    if (!object || Read<Name>(object, g::ObjectName) != expected.object) return false;
    const auto* package = Read<void*>(object, g::ObjectOuter);
    return package && Read<Name>(package, g::ObjectName) == expected.package;
}

// Limit input and hide ownership to the original Mactera Grabber actor.
bool IsStockGrabber(const void* source) noexcept {
    const auto* owner = source ? Read<void*>(source, g::ComponentOwner) : nullptr;
    return owner && MatchesAsset(Read<void*>(owner, g::ObjectClass), grabberClass);
}

// Return the active stock Grabbed state, when present.
void* ActiveGrabbed(const void* player) noexcept {
    auto* state = player ? Read<void*>(player, binding->Player.ActiveState) : nullptr;
    return state && Read<uint8_t>(state, g::StateId) == g::Grabbed ? state : nullptr;
}

// Resolve the source without keeping a destroyed grabber alive.
void* GrabSource(const void* state) noexcept {
    const auto* bytes = static_cast<const unsigned char*>(state);
    return state ? resolveWeak(reinterpret_cast<const WeakObject*>(bytes + g::GrabSource)) : nullptr;
}

// Require the actual player root to be on the original grab mesh and socket.
bool OnGrabSocket(const void* player, const void* source) noexcept {
    const auto* root = Read<void*>(player, g::ActorRoot);
    const auto* bytes = static_cast<const unsigned char*>(source);
    const auto* mesh = resolveWeak(reinterpret_cast<const WeakObject*>(bytes + g::GrabberMesh));
    return mesh && root && Read<void*>(root, g::AttachParent) == mesh &&
        Read<Name>(root, g::AttachSocket) == Read<Name>(source, g::GrabberSocket);
}

// Consume a pending pre-grab press and keep the stock held-button behavior.
void CancelBufferedUse(void* player) noexcept {
    if (Read<float>(player, binding->Player.UsingDelay) > 0.0f) {
        Write(player, binding->Player.ConsumedPress, Read<uint32_t>(player, binding->Player.PressSequence));
    }
    Write(player, binding->Player.UsingDelay, 0.0f);
    Write(player, binding->Player.BufferedStop, uint8_t{0});
}

// Settle this capture once through the stock inventory show path.
void EndHide(void* state, bool keepUsePermission) noexcept {
    if (!state) return;
    auto it = std::find_if(hides.begin(), hides.end(), [state](const CaptureHide& hide) {
        return resolveWeak(&hide.state) == state;
    });
    if (it == hides.end()) return;
    hides.erase(it);

    auto* player = Read<void*>(state, g::StateCharacter);
    auto* inventory = player ? Read<void*>(player, binding->Player.Inventory) : nullptr;
    if (!inventory || Read<int32_t>(inventory, g::HideDepth) <= 0) return;

    const auto* oldState = Read<void*>(player, binding->Player.ActiveState);
    const auto oldPermission = Read<uint8_t>(player, binding->Player.CanUseItem);
    popHidden(inventory, false);
    if (keepUsePermission && Read<void*>(player, binding->Player.ActiveState) == oldState) {
        Write(player, binding->Player.CanUseItem, oldPermission);
    }
    Log("capture_hide_released depth=%d", Read<int32_t>(inventory, g::HideDepth));
}

// Acquire only once when the player state and grabber target identify the same hold.
void BeginHide(void* state, void* player, void* source) {
    if (!player || !IsStockGrabber(source) || ActiveGrabbed(player) != state ||
        GrabSource(state) != source || Read<void*>(source, g::GrabberTarget) != player) return;
    auto* inventory = Read<void*>(player, binding->Player.Inventory);
    if (!inventory) return;

    hides.erase(std::remove_if(hides.begin(), hides.end(), [](const CaptureHide& hide) {
        return resolveWeak(&hide.state) == nullptr;
    }), hides.end());
    auto it = std::find_if(hides.begin(), hides.end(), [state](const CaptureHide& hide) {
        return resolveWeak(&hide.state) == state;
    });
    if (it != hides.end()) {
        if (resolveWeak(&it->source) == source) return;
        EndHide(state, true);
    }

    CaptureHide hide{};
    assignWeak(&hide.state, state);
    assignWeak(&hide.source, source);
    hides.push_back(hide);
    pushHidden(inventory);
    Log("capture_hide_acquired depth=%d", Read<int32_t>(inventory, g::HideDepth));
}

// Allow the native position writes only when the replicated grab attachment exists.
bool MayWriteGrabTransform(void* player, void* state, void* source, bool checkRelease) noexcept {
    if (source && !IsStockGrabber(source)) return true;
    if (!source || Read<void*>(source, g::GrabberTarget) != player) {
        if (checkRelease) EndHide(state, true);
        return false;
    }
    return OnGrabSocket(player, source);
}

// Reconcile the separate grabber and player replication callbacks.
void OnSource(void* state, void* source) {
    if (!active.load(std::memory_order_acquire)) {
        originalSource(state, source);
        return;
    }

    auto* player = Read<void*>(state, g::StateCharacter);
    auto* previous = GrabSource(state);
    const bool stock = IsStockGrabber(source);
    const bool previousStock = IsStockGrabber(previous);
    const bool release = player && !source && previousStock;
    if (release && Read<void*>(previous, g::GrabberTarget) == player) {
        // Stock clears CurrentlyGrabbed before sending this release. A different source still holds the pawn.
        Log("ignored_stale_release");
        return;
    }
    const bool detachIfLeftAttached = release && Read<uint8_t>(player, g::Role) == g::Authority &&
        OnGrabSocket(player, previous);
    WeakObject releasingSource{};
    if (detachIfLeftAttached) assignWeak(&releasingSource, previous);
    if (player && (!source || (previousStock && previous != source))) {
        EndHide(state, source != nullptr || ActiveGrabbed(player) != state);
    }

    const SourceCall call{state, player, source, stock};
    const auto* outer = sourceCall;
    sourceCall = &call;
    originalSource(state, source);
    sourceCall = outer;

    if (stock) BeginHide(state, player, source);
    auto* released = detachIfLeftAttached ? resolveWeak(&releasingSource) : nullptr;
    if (released && !GrabSource(state) && Read<void*>(released, g::GrabberTarget) != player &&
        OnGrabSocket(player, released)) {
        detachActor(player, gameBase + binding->Native.KeepWorld);
        Log("capture_released_leftover_attachment");
    }
}

// Cancel the buffered click before the stock state stops use and its montages.
void OnEnter(void* state) {
    auto* player = Read<void*>(state, g::StateCharacter);
    const bool installed = active.load(std::memory_order_acquire);
    auto* source = installed ? GrabSource(state) : nullptr;
    if (installed && player && (!source || IsStockGrabber(source))) {
        CancelBufferedUse(player);
    }
    originalEnter(state);
    if (active.load(std::memory_order_relaxed)) BeginHide(state, player, GrabSource(state));
}

// Complete the capture hide before the original Exit refreshes the active equipment.
void OnExit(void* state) noexcept {
    if (active.load(std::memory_order_acquire)) EndHide(state, false);
    originalExit(state);
}

// Let all other assets keep their animation-driven inventory behavior.
bool IsGrabAnimation(const void* animation) noexcept {
    return MatchesAsset(animation, firstPersonGrab) || MatchesAsset(animation, thirdPersonGrab);
}

// Stock grab animation begins are owned by the capture state instead.
void OnNotifyBegin(void* notify, void* mesh, const void* animation, float duration) noexcept {
    if (!active.load(std::memory_order_acquire) || !IsGrabAnimation(animation)) {
        originalNotifyBegin(notify, mesh, animation, duration);
    }
}

// Late stock grab animation ends cannot consume another action's hide contribution.
void OnNotifyEnd(void* notify, void* mesh, const void* animation) noexcept {
    if (!active.load(std::memory_order_acquire) || !IsGrabAnimation(animation)) {
        originalNotifyEnd(notify, mesh, animation);
    }
}

// A replicated source must not disable a client whose player state already left the grab.
void OnCanUse(void* player, bool allowed) noexcept {
    if (active.load(std::memory_order_acquire) && _ReturnAddress() == gameBase + binding->Native.SourceUseCall + g::CallLength &&
        sourceCall && sourceCall->stock && sourceCall->player == player) {
        if (Read<uint8_t>(player, g::Role) != g::Authority && ActiveGrabbed(player) != sourceCall->state) return;
        if (!allowed) CancelBufferedUse(player);
    }
    originalCanUse(player, allowed);
}

// Guard the two native grab location writes without affecting other callers.
void OnLocation(void* player, const void* value, bool sweep, void* hit, uint8_t teleport) noexcept {
    if (active.load(std::memory_order_acquire)) {
        const auto* caller = static_cast<const unsigned char*>(_ReturnAddress());
        if (caller == gameBase + binding->Native.SourceLocationCall + g::CallLength && sourceCall && sourceCall->stock &&
            !MayWriteGrabTransform(player, sourceCall->state, sourceCall->source, false)) return;
        if (caller == gameBase + binding->Native.TickLocationCall + g::CallLength) {
            auto* state = ActiveGrabbed(player);
            if (!MayWriteGrabTransform(player, state, GrabSource(state), true)) return;
        }
    }
    originalLocation(player, value, sweep, hit, teleport);
}

// Preserve stock rotation on the grab socket and regular replication elsewhere.
void OnRotation(void* player, const void* value, bool sweep, void* hit, uint8_t teleport) noexcept {
    if (active.load(std::memory_order_acquire) && _ReturnAddress() == gameBase + binding->Native.TickRotationCall + g::CallLength) {
        auto* state = ActiveGrabbed(player);
        if (!MayWriteGrabTransform(player, state, GrabSource(state), false)) return;
    }
    originalRotation(player, value, sweep, hit, teleport);
}

// Ignore an in-flight start RPC only while its owner is held and stock forbids fire.
void OnServerStart(void* item, bool usingItem) noexcept {
    if (usingItem && active.load(std::memory_order_acquire)) {
        auto* player = Read<void*>(item, g::ItemCharacter);
        auto* source = GrabSource(ActiveGrabbed(player));
        if (IsStockGrabber(source) && Read<void*>(source, g::GrabberTarget) == player &&
            !Read<uint8_t>(source, g::CanPlayerShoot)) return;
    }
    originalServerStart(item, usingItem);
}

// Create paired detours and retain their original entry pointers before enabling any.
template<class Fn>
bool QueueHook(uint32_t rva, Fn replacement, Fn& original) noexcept {
    void* const address = const_cast<unsigned char*>(gameBase) + rva;
    void* trampoline{};
    auto status = MH_CreateHook(address, reinterpret_cast<void*>(replacement), &trampoline);
    if (status == MH_OK) {
        original = reinterpret_cast<Fn>(trampoline);
        status = MH_QueueEnableHook(address);
    }
    if (status == MH_OK) return true;
    Log("hook_create_failed rva=%08X status=%d", rva, static_cast<int>(status));
    return false;
}

// Intern only the exact stock asset names needed by the runtime filters.
void BindNames() noexcept {
    const auto makeName = reinterpret_cast<ConstructName>(gameBase + binding->Native.MakeName);
    constexpr int32_t addName = 1;
    makeName(&grabberClass.object, "ENE_Grabber_C", addName);
    makeName(&grabberClass.package, "/Game/Enemies/FlyingBug/Grabber/ENE_Grabber", addName);
    makeName(&firstPersonGrab.object, "FP_Unarmed_Grabbed_A", addName);
    makeName(&firstPersonGrab.package, "/Game/CharacterStructure/Gear_Unarmed/FP/FP_Unarmed_Grabbed_A", addName);
    makeName(&thirdPersonGrab.object, "TP_Unarmed_MacteraGrabber_SYNC_A", addName);
    makeName(&thirdPersonGrab.package, "/Game/CharacterStructure/Gear_Unarmed/TP/TP_Unarmed_MacteraGrabber_SYNC_A", addName);
}

// Validate the reviewed layout and install the capture detours as one group.
void Install() noexcept {
    if (active.load(std::memory_order_acquire)) return;
    MODULEINFO info{};
    g::pe::Image image;
    if (!K32GetModuleInformation(GetCurrentProcess(), GetModuleHandleW(nullptr), &info, sizeof(info)) ||
        !g::pe::openImage(info.lpBaseOfDll, info.SizeOfImage, image)) {
        Log("binding_skipped invalid_pe");
        return;
    }
    gameBase = static_cast<const unsigned char*>(info.lpBaseOfDll);
    const auto pointerBase = reinterpret_cast<uintptr_t>(gameBase);
    const char* failed{};
    binding = g::FindProfile(image, pointerBase, failed);
    if (!binding) {
        Log("binding_skipped %s", failed);
        return;
    }
    if (MH_Initialize() != MH_OK) {
        Log("minhook_initialization_failed");
        return;
    }

    pushHidden = reinterpret_cast<StateEvent>(gameBase + binding->Native.PushHidden);
    popHidden = reinterpret_cast<SetFlag>(gameBase + binding->Native.PopHidden);
    assignWeak = reinterpret_cast<AssignWeak>(gameBase + binding->Native.MakeWeak);
    resolveWeak = reinterpret_cast<GetWeak>(gameBase + binding->Native.ResolveWeak);
    detachActor = reinterpret_cast<DetachActor>(gameBase + binding->Native.Detach);
    BindNames();

    if (!QueueHook(binding->Native.SetGrabSource, &OnSource, originalSource) ||
        !QueueHook(binding->Native.Enter, static_cast<StateEvent>(&OnEnter), originalEnter) ||
        !QueueHook(binding->Native.Exit, static_cast<StateEvent>(&OnExit), originalExit) ||
        !QueueHook(binding->Native.NotifyBegin, static_cast<NotifyBeginEvent>(&OnNotifyBegin), originalNotifyBegin) ||
        !QueueHook(binding->Native.NotifyEnd, static_cast<NotifyEndEvent>(&OnNotifyEnd), originalNotifyEnd) ||
        !QueueHook(binding->Native.SetCanUse, static_cast<SetFlag>(&OnCanUse), originalCanUse) ||
        !QueueHook(binding->Native.RelativeLocation, static_cast<SetRelative>(&OnLocation), originalLocation) ||
        !QueueHook(binding->Native.RelativeRotation, static_cast<SetRelative>(&OnRotation), originalRotation) ||
        !QueueHook(binding->Native.ServerStartUsing, static_cast<SetFlag>(&OnServerStart), originalServerStart)) {
        MH_Uninitialize();
        return;
    }
    if (const char* revalidation = g::Validate(image, pointerBase, *binding)) {
        Log("binding_skipped_preinstall %s", revalidation);
        MH_Uninitialize();
        return;
    }

    HMODULE pinned{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
        reinterpret_cast<LPCWSTR>(&module), &pinned)) {
        Log("module_pin_failed");
        MH_Uninitialize();
        return;
    }
    const auto status = MH_ApplyQueued();
    if (status != MH_OK) {
        MH_DisableHook(MH_ALL_HOOKS);
        Log("hook_enable_failed status=%d", static_cast<int>(status));
        return;
    }
    active.store(true, std::memory_order_release);
    Log("hooks_active profile=%s", binding->Build);
}
} // namespace

// Record the module handle before UE4SS Lite starts the mod.
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) module = instance;
    return TRUE;
}

// Set up the current session's diagnostics.
extern "C" __declspec(dllexport) void* ue4ssl_mod_start_v1(const void*) noexcept {
    OpenLog();
    return &module;
}

// Install after the loader initializes Unreal.
extern "C" __declspec(dllexport) void ue4ssl_mod_on_unreal_init_v1(void* instance) noexcept {
    if (instance == &module) Install();
}

// Disable the detours at unload. The pinned trampolines remain valid for in-flight calls.
extern "C" __declspec(dllexport) void ue4ssl_mod_uninstall_v1(void* instance) noexcept {
    if (instance != &module) return;
    if (active.exchange(false, std::memory_order_acq_rel)) MH_DisableHook(MH_ALL_HOOKS);
    AcquireSRWLockExclusive(&logLock);
    if (logFile != INVALID_HANDLE_VALUE) CloseHandle(logFile);
    logFile = INVALID_HANDLE_VALUE;
    ReleaseSRWLockExclusive(&logLock);
}
