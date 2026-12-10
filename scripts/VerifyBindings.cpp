// Validate the audited native windows in a Steam EXE without running it.
#include <windows.h>

#include <cstdio>

#include "GrabberGrabFixBindings.h"

// Map the game image without executing or modifying it.
int wmain(int argc, wchar_t** argv) {
    if (argc != 2) {
        std::fputs("Usage: verify-bindings.exe <FSD-Win64-Shipping.exe>\n", stderr);
        return 2;
    }
    HANDLE file = CreateFileW(argv[1], GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        std::fprintf(stderr, "file_open_failed %lu\n", GetLastError());
        return 2;
    }
    HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, nullptr);
    CloseHandle(file);
    if (!mapping) {
        std::fprintf(stderr, "image_mapping_failed %lu\n", GetLastError());
        return 2;
    }
    const auto* view = static_cast<const unsigned char*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
    CloseHandle(mapping);
    if (!view) {
        std::fprintf(stderr, "image_view_failed %lu\n", GetLastError());
        return 2;
    }

    MEMORY_BASIC_INFORMATION firstPage{};
    GrabberGrabFix::pe::Image headers, image;
    headers.base = view;
    if (VirtualQuery(view, &firstPage, sizeof(firstPage))) headers.size = firstPage.RegionSize;
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    const char* failed = "invalid PE";
    const GrabberGrabFix::Profile* profile{};
    if (GrabberGrabFix::pe::read(headers, 0, dos) && dos.e_magic == IMAGE_DOS_SIGNATURE && dos.e_lfanew >= 0 &&
        GrabberGrabFix::pe::read(headers, static_cast<size_t>(dos.e_lfanew), nt) &&
        GrabberGrabFix::pe::openImage(view, nt.OptionalHeader.SizeOfImage, image)) {
        profile = GrabberGrabFix::FindProfile(image, static_cast<uintptr_t>(nt.OptionalHeader.ImageBase), failed);
        if (!profile) {
            profile = GrabberGrabFix::FindProfile(image, reinterpret_cast<uintptr_t>(view), failed);
        }
    }

    UnmapViewOfFile(view);
    if (!profile) {
        std::fprintf(stderr, "binding_skipped %s\n", failed);
        return 1;
    }
    std::printf("hook_compatible profile=%s native_entries=pass call_relationships=pass reflected_fields=pass\n", profile->Build);
    return 0;
}
