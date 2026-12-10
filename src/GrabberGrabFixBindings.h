// Audited native bindings for the Windows Steam Grabber capture and release paths.
#pragma once

#include "GameBindingResolver.h"

namespace GrabberGrabFix {
namespace pe = ewi::bindings;

// Build 27111607 entry points. The profile checks code and calls before use.
inline constexpr uint32_t SetGrabSource = 0x01595D90;
inline constexpr uint32_t Enter = 0x01584870;
inline constexpr uint32_t Exit = 0x01587870;
inline constexpr uint32_t NotifyBegin = 0x019E5240;
inline constexpr uint32_t NotifyEnd = 0x019E6340;
inline constexpr uint32_t SetCanUse = 0x01553720;
inline constexpr uint32_t RelativeLocation = 0x03448CD0;
inline constexpr uint32_t RelativeRotation = 0x03449070;
inline constexpr uint32_t ServerStartUsing = 0x018EAB80;

// Existing engine and inventory operations used by the detours.
inline constexpr uint32_t PushHidden = 0x01541110;
inline constexpr uint32_t PopHidden = 0x0155F6E0;
inline constexpr uint32_t MakeWeak = 0x01FCBAD0;
inline constexpr uint32_t ResolveWeak = 0x01FCE4C0;
inline constexpr uint32_t MakeName = 0x01DBF030;
inline constexpr uint32_t Detach = 0x03432FD0;
inline constexpr uint32_t KeepWorld = 0x06116008;

// Only these original call sites can suppress a shared actor or input operation.
inline constexpr uint32_t SourceUseCall = 0x01595DEF;
inline constexpr uint32_t SourceLocationCall = 0x01595EAA;
inline constexpr uint32_t TickLocationCall = 0x0158D0C5;
inline constexpr uint32_t TickRotationCall = 0x0158D0F9;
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
inline constexpr size_t PlayerInventory = 0xB38;
inline constexpr size_t ActiveState = 0xD18;
inline constexpr size_t HideDepth = 0x100;
inline constexpr size_t PressSequence = 0xC8C;
inline constexpr size_t ConsumedPress = 0xC90;
inline constexpr size_t UsingDelay = 0xD84;
inline constexpr size_t BufferedStop = 0xD88;
inline constexpr size_t CanUseItem = 0xD93;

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
inline const char* Validate(const pe::Image& image, uintptr_t pointerBase) noexcept {
    constexpr Window windows[] = {
        {"SetGrabSource", SetGrabSource, "4889742420574881EC90000000488B05????????"},
        {"Grabbed.Enter", Enter, "48895C2408574883EC20488B81C0000000488BD9"},
        {"Grabbed.Exit", Exit, "48895C2408574883EC50488BD933D2488B89C0000000"},
        {"HideEquippedItem.Begin", NotifyBegin, "40534883EC20488B9AA00000004885DB7434"},
        {"HideEquippedItem.End", NotifyEnd, "40534883EC20488B9AA00000004885DB7436"},
        {"SetCanUseItem", SetCanUse, "4889742410574883EC200FB6F2488BF984D27530"},
        {"SetActorRelativeLocation", RelativeLocation, "48895C2408488974241048897C241855488D6C24E04881EC20010000488BB930010000"},
        {"SetActorRelativeRotation", RelativeRotation, "4881ECD8000000488B89300100004885C9742F8B4208F20F1002"},
        {"Server_StartUsing", ServerStartUsing, "0FB6C20FB6917D03000088817D030000488B0148FFA0D8070000"},
        {"PushEquipmentHidden", PushHidden, "40534883EC208B8100010000488BD9488B91E0000000FFC0898100010000"},
        {"PopEquipmentHidden", PopHidden, "40574883EC20488BF984D2740CC7810001000000000000"},
        {"WeakObject.Assign", MakeWeak, "40534883EC20488BD94885D2741A8B520C8911"},
        {"WeakObject.Resolve", ResolveWeak, "448B41044585C0744E8B0185C078483B05????????7D40"},
        {"FName.Constructor", MakeName, "48895C2408574883EC30488BD9488954242033C9418BF84C8BCA"},
        {"DetachFromActor", Detach, "488B89300100004885C9740A488B0148FFA020040000C3"},
        {"KeepWorldTransform", KeepWorld, "01010101", pe::Readable},
        {"GrabSource field", 0x01595DAF, "488DB10C010000488BF9488BCE"},
        {"Grab permission field", 0x01595DE1, "488B8FC00000000FB69088010000"},
        {"Grab mesh and socket fields", 0x01595E13, "488D8830010000E8????????4C8B8B70010000"},
        {"Grabber owner, role and target fields", 0x0160A0D0, "488B81A000000080B8F000000003751B488B916801000048C7816801000000000000"},
        {"Player state fields", 0x015458AB, "488B81180D00004885C074170FB680B8000000"},
        {"Player inventory field", 0x019E5275, "488B8B380B00004883C4205B"},
        {"Click buffer fields", 0x0155962D, "89B3840D0000488BF84088B3880D0000"},
        {"Click sequence fields", 0x0155D9C5, "8B83900C000039838C0C0000"},
        {"CanUseItem field", 0x01553764, "4088B1930D0000"},
    };
    for (const auto& window : windows) {
        if (!Matches(image, window)) return window.name;
    }

    constexpr Transfer transfers[] = {
        {"Grab selects source", 0x01604959, SetGrabSource},
        {"Release clears source", 0x015ECEB4, SetGrabSource},
        {"Capture permission", SourceUseCall, SetCanUse},
        {"Enter permission", 0x01584984, SetCanUse},
        {"Exit permission", 0x01587960, SetCanUse},
        {"Source position", SourceLocationCall, RelativeLocation},
        {"Tick position", TickLocationCall, RelativeLocation},
        {"Tick rotation", TickRotationCall, RelativeRotation},
        {"Exit detach", 0x015878AC, Detach},
        {"Notification hides equipment", 0x019E5281, PushHidden, 0xE9},
        {"Notification shows equipment", 0x019E6383, PopHidden, 0xE9},
    };
    for (const auto& edge : transfers) {
        if (!Matches(image, edge)) return edge.name;
    }

    if (!Property(image, pointerBase, 0x0573CC88, "RootComponent", ActorRoot)) return "RootComponent reflection";
    if (!Property(image, pointerBase, 0x058B3D80, "AttachParent", AttachParent)) return "AttachParent reflection";
    if (!Property(image, pointerBase, 0x058B3DB0, "AttachSocketName", AttachSocket)) return "AttachSocketName reflection";
    if (!Property(image, pointerBase, 0x04FCB668, "OwnerMesh", GrabberMesh)) return "OwnerMesh reflection";
    if (!Property(image, pointerBase, 0x04FCB7B8, "CurrentlyGrabbed", GrabberTarget)) return "CurrentlyGrabbed reflection";
    if (!Property(image, pointerBase, 0x04FCB7E8, "GrabAttachName", GrabberSocket)) return "GrabAttachName reflection";
    if (!Property(image, pointerBase, 0x05002658, "Character", ItemCharacter)) return "Item Character reflection";
    if (!Property(image, pointerBase, 0x050AC408, "UsingDelay", UsingDelay)) return "UsingDelay reflection";
    return nullptr;
}
} // namespace GrabberGrabFix
