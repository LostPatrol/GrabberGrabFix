// Audited native bindings for the Windows Steam Grabber capture and release paths.
#pragma once

#include "GameBindingResolver.h"

namespace GrabberGrabFix {
namespace pe = ewi::bindings;

// Length of a direct relative x64 call or jump.
inline constexpr uint32_t CallLength = 5;

// UObject, Actor and SceneComponent fields used by stock casts and attachment.
inline constexpr size_t ObjectClass = 0x10;
inline constexpr size_t ObjectName = 0x18;
inline constexpr size_t ObjectOuter = 0x20;
inline constexpr size_t ComponentOwner = 0xA0;
inline constexpr size_t Role = 0xF0;
inline constexpr size_t ActorRoot = 0x130;
inline constexpr size_t AttachParent = 0xC0;
inline constexpr size_t AttachSocket = 0xC8;

// FSD fields used by the capture, notification and native input paths.
inline constexpr size_t StateId = 0xB8;
inline constexpr size_t StateCharacter = 0xC0;
inline constexpr size_t GrabSource = 0x10C;
inline constexpr size_t GrabberMesh = 0x130;
inline constexpr size_t GrabberTarget = 0x168;
inline constexpr size_t GrabberSocket = 0x170;
inline constexpr size_t CanPlayerShoot = 0x188;
inline constexpr size_t ItemCharacter = 0x2E0;
inline constexpr size_t HideDepth = 0x100;

// Reflected engine and FSD enum values.
inline constexpr uint8_t Authority = 3;
inline constexpr uint8_t Grabbed = 8;

// A bounded instruction or read-only data window in the reviewed image.
struct Window {
    const char* name;
    uint32_t at;
    const char* bytes;
    uint32_t flags = pe::Executable;
};

// A direct call or tail jump whose destination was verified in disassembly.
struct Transfer {
    const char* name;
    uint32_t at;
    uint32_t target;
    uint8_t opcode = 0xE8;
};

// Hook entries, stock helpers and allowed call sites used at runtime.
struct NativeBindings {
    uint32_t SetGrabSource, Enter, Exit, NotifyBegin, NotifyEnd, SetCanUse;
    uint32_t RelativeLocation, RelativeRotation, ServerStartUsing;
    uint32_t PushHidden, PopHidden, MakeWeak, ResolveWeak, MakeName, Detach, KeepWorld;
    uint32_t SourceUseCall, SourceLocationCall, TickLocationCall, TickRotationCall;
};

// Player layout operands that differ across the reviewed Steam builds.
struct PlayerLayout {
    uint32_t Inventory, ActiveState, PressSequence, ConsumedPress, UsingDelay, BufferedStop, CanUseItem;
};

// UHT reflection records backing the hard-coded reads and writes.
struct PropertySites {
    uint32_t ActorRoot, AttachParent, AttachSocket, GrabberMesh, GrabberTarget, GrabberSocket, ItemCharacter, UsingDelay;
};

// The remaining validation sites stay private to each executable profile.
struct Profile {
    const char* Build;
    NativeBindings Native;
    PlayerLayout Player;
    uint32_t GrabSelect, ReleaseClear, GrabberReleaseFields;
    Window LayoutWindows[5];
    PropertySites Reflected;
};

// The known source setter entry selects which profile to validate in full.
inline constexpr char SetGrabSourcePrefix[] = "4889742420574881EC90000000488B05????????";

// Complete profiles for both shipped Windows Steam images, newest first.
inline constexpr Profile Profiles[] = {
    {
        "27284476",
        {0x01596890, 0x01585370, 0x01588370, 0x019E69F0, 0x019E7AF0, 0x01553F50,
         0x0344D070, 0x0344D410, 0x018EC2E0,
         0x01541860, 0x01560160, 0x01FCFF00, 0x01FD28F0, 0x01DC3460, 0x03437370, 0x0611B288,
         0x015968EF, 0x015969AA, 0x0158DBC5, 0x0158DBF9},
        {0xB40, 0xD30, 0xC94, 0xC98, 0xD9C, 0xDA0, 0xDAB},
        0x01605739, 0x015EDCB4, 0x0160AEB0,
        {{"Player state field", 0x01545FFB, "488B81300D00004885C074170FB680B8000000"},
         {"Player inventory field", 0x019E6A25, "488B8B400B00004883C4205B"},
         {"Click buffer fields", 0x01559F2D, "89B39C0D0000488BF84088B3A00D0000"},
         {"Click sequence fields", 0x0155E445, "8B83980C00003983940C0000"},
         {"CanUseItem field", 0x01553F94, "4088B1AB0D0000"}},
        {0x05741368, 0x058B8460, 0x058B8490, 0x04FCFA68, 0x04FCFBB8, 0x04FCFBE8, 0x05006A68, 0x050B0AE0},
    },
    {
        "27111607",
        {0x01595D90, 0x01584870, 0x01587870, 0x019E5240, 0x019E6340, 0x01553720,
         0x03448CD0, 0x03449070, 0x018EAB80,
         0x01541110, 0x0155F6E0, 0x01FCBAD0, 0x01FCE4C0, 0x01DBF030, 0x03432FD0, 0x06116008,
         0x01595DEF, 0x01595EAA, 0x0158D0C5, 0x0158D0F9},
        {0xB38, 0xD18, 0xC8C, 0xC90, 0xD84, 0xD88, 0xD93},
        0x01604959, 0x015ECEB4, 0x0160A0D0,
        {{"Player state field", 0x015458AB, "488B81180D00004885C074170FB680B8000000"},
         {"Player inventory field", 0x019E5275, "488B8B380B00004883C4205B"},
         {"Click buffer fields", 0x0155962D, "89B3840D0000488BF84088B3880D0000"},
         {"Click sequence fields", 0x0155D9C5, "8B83900C000039838C0C0000"},
         {"CanUseItem field", 0x01553764, "4088B1930D0000"}},
        {0x0573CC88, 0x058B3D80, 0x058B3DB0, 0x04FCB668, 0x04FCB7B8, 0x04FCB7E8, 0x05002658, 0x050AC408},
    },
};

// Check a profile window with relocatable operands masked where appropriate.
inline bool Matches(const pe::Image& image, const Window& window) noexcept {
    pe::Bytes bytes;
    return pe::parseBytes(window.bytes, bytes, true) &&
        pe::sectionSpan(image, window.at, bytes.size, window.flags) && pe::matches(image, window.at, bytes);
}

// Follow the signed operand of a verified direct transfer.
inline bool Matches(const pe::Image& image, const Transfer& edge) noexcept {
    uint8_t opcode{};
    int32_t displacement{};
    uint32_t target{};
    return pe::sectionSpan(image, edge.at, CallLength, pe::Executable) &&
        pe::read(image, edge.at, opcode) && opcode == edge.opcode &&
        pe::read(image, edge.at + 1, displacement) && pe::relative(edge.at + CallLength, displacement, target) &&
        target == edge.target && pe::sectionSpan(image, target, 1, pe::Executable);
}

// Cross-check a reflected field against the name and offset used by the detours.
inline bool Property(const pe::Image& image, uintptr_t pointerBase, uint32_t rva,
    const char* name, uint32_t expectedOffset) noexcept {
    uint64_t nameAddress{};
    uint32_t offset{};
    return pe::read(image, rva, nameAddress) && nameAddress >= pointerBase &&
        nameAddress - pointerBase < image.size && pe::named(image, static_cast<uint32_t>(nameAddress - pointerBase), name) &&
        pe::read(image, rva + 0x24, offset) && offset == expectedOffset;
}

// Validate hook entries, layout operands, and call relationships for this release.
inline const char* Validate(const pe::Image& image, uintptr_t pointerBase, const Profile& profile) noexcept {
    const auto& n = profile.Native;
    const auto& reflected = profile.Reflected;
    // These instruction offsets within their respective functions match on both builds.
    const Window windows[] = {
        {"SetGrabSource", n.SetGrabSource, SetGrabSourcePrefix},
        {"Grabbed.Enter", n.Enter, "48895C2408574883EC20488B81C0000000488BD9"},
        {"Grabbed.Exit", n.Exit, "48895C2408574883EC50488BD933D2488B89C0000000"},
        {"HideEquippedItem.Begin", n.NotifyBegin, "40534883EC20488B9AA00000004885DB7434"},
        {"HideEquippedItem.End", n.NotifyEnd, "40534883EC20488B9AA00000004885DB7436"},
        {"SetCanUseItem", n.SetCanUse, "4889742410574883EC200FB6F2488BF984D27530"},
        {"SetActorRelativeLocation", n.RelativeLocation, "48895C2408488974241048897C241855488D6C24E04881EC20010000488BB930010000"},
        {"SetActorRelativeRotation", n.RelativeRotation, "4881ECD8000000488B89300100004885C9742F8B4208F20F1002"},
        {"Server_StartUsing", n.ServerStartUsing, "0FB6C20FB6917D03000088817D030000488B0148FFA0D8070000"},
        {"PushEquipmentHidden", n.PushHidden, "40534883EC208B8100010000488BD9488B91E0000000FFC0898100010000"},
        {"PopEquipmentHidden", n.PopHidden, "40574883EC20488BF984D2740CC7810001000000000000"},
        {"WeakObject.Assign", n.MakeWeak, "40534883EC20488BD94885D2741A8B520C8911"},
        {"WeakObject.Resolve", n.ResolveWeak, "448B41044585C0744E8B0185C078483B05????????7D40"},
        {"FName.Constructor", n.MakeName, "48895C2408574883EC30488BD9488954242033C9418BF84C8BCA"},
        {"DetachFromActor", n.Detach, "488B89300100004885C9740A488B0148FFA020040000C3"},
        {"KeepWorldTransform", n.KeepWorld, "01010101", pe::Readable},
        {"GrabSource field", n.SetGrabSource + 0x1F, "488DB10C010000488BF9488BCE"},
        {"Grab permission field", n.SetGrabSource + 0x51, "488B8FC00000000FB69088010000"},
        {"Grab mesh and socket fields", n.SetGrabSource + 0x83, "488D8830010000E8????????4C8B8B70010000"},
        {"Grabber owner, role and target fields", profile.GrabberReleaseFields, "488B81A000000080B8F000000003751B488B916801000048C7816801000000000000"},
    };
    for (const auto& window : windows) {
        if (!Matches(image, window)) return window.name;
    }
    for (const auto& window : profile.LayoutWindows) {
        if (!Matches(image, window)) return window.name;
    }

    const Transfer transfers[] = {
        {"Grab selects source", profile.GrabSelect, n.SetGrabSource},
        {"Release clears source", profile.ReleaseClear, n.SetGrabSource},
        {"Capture permission", n.SourceUseCall, n.SetCanUse},
        {"Enter permission", n.Enter + 0x114, n.SetCanUse},
        {"Exit permission", n.Exit + 0xF0, n.SetCanUse},
        {"Source position", n.SourceLocationCall, n.RelativeLocation},
        {"Tick position", n.TickLocationCall, n.RelativeLocation},
        {"Tick rotation", n.TickRotationCall, n.RelativeRotation},
        {"Exit detach", n.Exit + 0x3C, n.Detach},
        {"Notification hides equipment", n.NotifyBegin + 0x41, n.PushHidden, 0xE9},
        {"Notification shows equipment", n.NotifyEnd + 0x43, n.PopHidden, 0xE9},
    };
    for (const auto& edge : transfers) {
        if (!Matches(image, edge)) return edge.name;
    }

    if (!Property(image, pointerBase, reflected.ActorRoot, "RootComponent", ActorRoot)) return "RootComponent reflection";
    if (!Property(image, pointerBase, reflected.AttachParent, "AttachParent", AttachParent)) return "AttachParent reflection";
    if (!Property(image, pointerBase, reflected.AttachSocket, "AttachSocketName", AttachSocket)) return "AttachSocketName reflection";
    if (!Property(image, pointerBase, reflected.GrabberMesh, "OwnerMesh", GrabberMesh)) return "OwnerMesh reflection";
    if (!Property(image, pointerBase, reflected.GrabberTarget, "CurrentlyGrabbed", GrabberTarget)) return "CurrentlyGrabbed reflection";
    if (!Property(image, pointerBase, reflected.GrabberSocket, "GrabAttachName", GrabberSocket)) return "GrabAttachName reflection";
    if (!Property(image, pointerBase, reflected.ItemCharacter, "Character", ItemCharacter)) return "Item Character reflection";
    if (!Property(image, pointerBase, reflected.UsingDelay, "UsingDelay", profile.Player.UsingDelay)) return "UsingDelay reflection";
    return nullptr;
}

// Find and validate the profile for the exact image before any game code is used.
inline const Profile* FindProfile(const pe::Image& image, uintptr_t pointerBase, const char*& failed) noexcept {
    failed = "SetGrabSource";
    for (const auto& profile : Profiles) {
        if (!Matches(image, Window{"SetGrabSource", profile.Native.SetGrabSource, SetGrabSourcePrefix})) continue;
        failed = Validate(image, pointerBase, profile);
        if (!failed) return &profile;
    }
    return nullptr;
}
} // namespace GrabberGrabFix
