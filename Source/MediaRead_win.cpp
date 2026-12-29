// MP3, M4A and AAC through Media Foundation, the decoder that Windows brings along (no licence of our own needed). Every function is looked up at run time:
// a Windows without it (N editions, some servers) still loads the plugin and gets a plain message instead.
#include "SoundStore.h"
#if JUCE_WINDOWS
#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>

namespace
{
template <class T> struct Ref { T* p = nullptr; ~Ref() { if (p != nullptr) p->Release(); } T** operator&() { return &p; } T* operator->() const { return p; } explicit operator bool() const { return p != nullptr; } };
// written out here, so that no import library of Media Foundation has to be linked
const GUID kMajor   = { 0x48eba18e, 0xf8c9, 0x4687, { 0xbf, 0x11, 0x0a, 0x74, 0xc9, 0xf9, 0x6a, 0x8f } };
const GUID kSubtype = { 0xf7e34c9a, 0x42e8, 0x4714, { 0xb7, 0x4b, 0xcb, 0x29, 0xd7, 0x2c, 0x35, 0xe5 } };
const GUID kAudio   = { 0x73647561, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 } };
const GUID kFloat   = { 0x00000003, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 } };
const GUID kChans   = { 0x37e48bf5, 0x645e, 0x4c5b, { 0x89, 0xde, 0xad, 0xa9, 0xe2, 0x9b, 0x69, 0x6a } };
const GUID kRateId  = { 0x5faeeae7, 0x0290, 0x4c31, { 0x9e, 0x8a, 0xc5, 0x34, 0xf6, 0x8d, 0x9d, 0xba } };
}

bool wts::readWithMediaFoundation (const juce::File& f, AudioClip& clip, double maxSeconds)
{
    HMODULE plat = LoadLibraryExW (L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), rw = LoadLibraryExW (L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    struct Free { HMODULE a, b; ~Free() { if (b != nullptr) FreeLibrary (b); if (a != nullptr) FreeLibrary (a); } } freeAtEnd { plat, rw };
    if (plat == nullptr || rw == nullptr) return false;
    auto start = reinterpret_cast<HRESULT (WINAPI*) (ULONG, DWORD)> (reinterpret_cast<void*> (GetProcAddress (plat, "MFStartup")));
    auto stop = reinterpret_cast<HRESULT (WINAPI*)()> (reinterpret_cast<void*> (GetProcAddress (plat, "MFShutdown")));
    auto newType = reinterpret_cast<HRESULT (WINAPI*) (IMFMediaType**)> (reinterpret_cast<void*> (GetProcAddress (plat, "MFCreateMediaType")));
    auto open = reinterpret_cast<HRESULT (WINAPI*) (LPCWSTR, IMFAttributes*, IMFSourceReader**)> (reinterpret_cast<void*> (GetProcAddress (rw, "MFCreateSourceReaderFromURL")));
    if (start == nullptr || stop == nullptr || newType == nullptr || open == nullptr) return false;
    const HRESULT com = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
    struct Com { bool on; ~Com() { if (on) CoUninitialize(); } } comAtEnd { SUCCEEDED (com) };
    if (FAILED (start (MF_VERSION, MFSTARTUP_LITE))) return false;
    struct Stop { HRESULT (WINAPI* fn)(); ~Stop() { fn(); } } stopAtEnd { stop };

    Ref<IMFSourceReader> reader; if (FAILED (open (f.getFullPathName().toWideCharPointer(), nullptr, &reader)) || ! reader) return false;
    constexpr DWORD all = (DWORD) MF_SOURCE_READER_ALL_STREAMS, audio = (DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM;
    reader->SetStreamSelection (all, FALSE); if (FAILED (reader->SetStreamSelection (audio, TRUE))) return false;
    Ref<IMFMediaType> want; if (FAILED (newType (&want)) || ! want) return false;
    want->SetGUID (kMajor, kAudio); want->SetGUID (kSubtype, kFloat); if (FAILED (reader->SetCurrentMediaType (audio, nullptr, want.p))) return false;
    auto readType = [&] (UINT32& chansOut, UINT32& rateOut) -> bool
    {
        Ref<IMFMediaType> got; if (FAILED (reader->GetCurrentMediaType (audio, &got)) || ! got) return false;
        GUID sub {}; if (FAILED (got->GetGUID (kSubtype, &sub)) || sub != kFloat) return false;
        UINT32 ch = 0, rt = 0; got->GetUINT32 (kChans, &ch); got->GetUINT32 (kRateId, &rt);
        if (ch < 1 || ch > 64 || rt < 8000 || rt > 384000) return false;
        chansOut = ch; rateOut = rt; return true;
    };
    UINT32 chans = 0, rate = 0; if (! readType (chans, rate)) return false;
    clip.rate = (double) rate; clip.mono.clear(); clip.left.clear(); clip.right.clear();
    size_t most = (size_t) (maxSeconds * rate);
    const size_t hint = std::min (most, (size_t) rate * 10u);
    clip.mono.reserve (hint); clip.left.reserve (hint); if (chans >= 2) clip.right.reserve (hint);
    while (clip.mono.size() < most)
    {
        DWORD flags = 0; Ref<IMFSample> sample; if (FAILED (reader->ReadSample (audio, 0, nullptr, &flags, nullptr, &sample))) return false;
        if ((flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) != 0) break;
        if ((flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) != 0)
        {
            if (! clip.mono.empty() || ! readType (chans, rate)) break;
            clip.rate = (double) rate; most = (size_t) (maxSeconds * rate); continue;
        }
        if (! sample) continue;
        Ref<IMFMediaBuffer> buf; if (FAILED (sample->ConvertToContiguousBuffer (&buf)) || ! buf) return false;
        BYTE* data = nullptr; DWORD len = 0; if (FAILED (buf->Lock (&data, nullptr, &len))) return false;
        struct Unlock { IMFMediaBuffer* b; ~Unlock() { b->Unlock(); } } unlockAtEnd { buf.p };
        const auto* x = reinterpret_cast<const float*> (data); const size_t n = len / (sizeof (float) * chans);
        for (size_t i = 0; i < n && clip.mono.size() < most; ++i)
        {
            for (UINT32 c = 0; c < chans && c < 2; ++c) (c == 0 ? clip.left : clip.right).push_back (std::isfinite (x[i * chans + c]) ? x[i * chans + c] : 0.0f);
            float s = 0.0f; for (UINT32 c = 0; c < chans; ++c) s += x[i * chans + c];
            clip.mono.push_back (std::isfinite (s) ? s / (float) chans : 0.0f);
        }
    }
    return ! clip.mono.empty();
}
#endif
